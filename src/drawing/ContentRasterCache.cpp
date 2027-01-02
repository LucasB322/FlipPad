#include "drawing/ContentRasterCache.h"

#include <QPainter>
#include <chrono>

#include "drawing/LineBoil.h"
#include "drawing/StrokeRenderer.h"
#include "drawing/ThreadPriority.h"

namespace flippad {

ContentRasterCache::ContentRasterCache(QSize canvasSize, qint64 budgetBytes)
    : canvasSize_(canvasSize)
    , workspace_(QPoint(0, 0), canvasSize)
    , lru_(budgetBytes)
{
    lru_.setStaleBudgetBytes(qMax<qint64>(8LL * 1024 * 1024, budgetBytes / 16)); // versões superadas: pouca memória
}

ContentRasterCache::~ContentRasterCache()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
        queue_.clear();
        inflight_.clear();
    }
    queueCv_.notify_all();
    if (worker_.joinable())
        worker_.join(); // termina a tarefa em curso (se houver) antes de qualquer membro ser destruído
}

QRect ContentRasterCache::workspaceRect() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return workspace_;
}

void ContentRasterCache::setWorkspaceRect(const QRect& workspace)
{
    cancelPrefetch(); // as tarefas da fila foram pedidas para a área antiga
    std::lock_guard<std::mutex> lock(mutex_);
    const QRect next = workspace.united(stageRect()); // o Stage sempre pertence à área de trabalho
    if (next == workspace_)
        return;
    workspace_ = next;
    lru_.clear();
}

void ContentRasterCache::setBudgetBytes(qint64 bytes)
{
    std::lock_guard<std::mutex> lock(mutex_);
    lru_.setBudgetBytes(bytes);
    lru_.setStaleBudgetBytes(qMax<qint64>(8LL * 1024 * 1024, bytes / 16));
}

void ContentRasterCache::prefetch(const CelPtr& content)
{
    if (!content || content->bounds().intersected(workspaceRect()).isEmpty())
        return;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopping_ || lru_.contains(content->id()) || inflight_.contains(content->id()))
            return;
        if (lru_.bytesUsed() > lru_.budgetBytes() / 10 * 9)
            return; // cache quase cheio: pré-carregar expulsaria rasters em uso
        inflight_.insert(content->id());
        queue_.push_back(PrefetchTask{content, generation_.load()});
        if (!worker_.joinable()) // a thread só nasce no primeiro pedido
            worker_ = std::thread([this] { workerLoop(); });
    }
    queueCv_.notify_one();
}

void ContentRasterCache::cancelPrefetch()
{
    ++generation_; // a tarefa em curso (se houver) termina; as da fila somem
    std::lock_guard<std::mutex> lock(mutex_);
    queue_.clear();
    inflight_.clear();
    if (activeTasks_ == 0)
        idleCv_.notify_all();
}

bool ContentRasterCache::waitForPrefetch(int msecs)
{
    std::unique_lock<std::mutex> lock(mutex_);
    const auto idle = [this] { return queue_.empty() && activeTasks_ == 0; };
    if (msecs < 0) {
        idleCv_.wait(lock, idle);
        return true;
    }
    return idleCv_.wait_for(lock, std::chrono::milliseconds(msecs), idle);
}

void ContentRasterCache::workerLoop()
{
    lowerCurrentThreadPriority(); // trabalho de fundo: nunca disputa a CPU de igual para igual com a interface
    std::unique_lock<std::mutex> lock(mutex_);
    for (;;) {
        queueCv_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
        if (stopping_)
            return;
        PrefetchTask task = std::move(queue_.front());
        queue_.pop_front();
        ++activeTasks_;
        lock.unlock();
        if (task.generation == generation_.load()) {
            raster(*task.content); // fora do bloqueio: é o trabalho pesado
            ++prefetched_;
        }
        lock.lock();
        inflight_.remove(task.content->id());
        --activeTasks_;
        if (queue_.empty() && activeTasks_ == 0)
            idleCv_.notify_all();
    }
}

QImage ContentRasterCache::blankImage() const
{
    QImage img(canvasSize_, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    return img;
}

QImage ContentRasterCache::fullImage(const CelRaster& raster) const
{
    QImage img = blankImage();
    if (!raster.isNull()) {
        QPainter painter(&img);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.drawImage(raster.origin, raster.image);
    }
    return img;
}

CelRaster ContentRasterCache::derive(const QRect& rect, const QImage& parentImage, QPoint parentOrigin,
                                     const Stroke& last) const
{
    QImage img(rect.size(), QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter painter(&img);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.drawImage(parentOrigin - rect.topLeft(), parentImage); // a área do pai está dentro da do filho
    painter.end();
    StrokeRenderer::apply(img, rect.topLeft(), last); // o último traço, de qualquer tipo
    return CelRaster{img, rect.topLeft()};
}

CelRaster ContentRasterCache::raster(const CelContent& content)
{
    const QRect rect = content.bounds().intersected(workspaceRect());
    if (rect.isEmpty())
        return {};
    const ContentId id = content.id();
    {
        std::unique_lock<std::mutex> lock(mutex_);
        for (;;) {
            QImage img;
            QPoint origin;
            if (lru_.lookup(id, &img, &origin))
                return CelRaster{img, origin};
            if (!building_.contains(id))
                break;
            cv_.wait(lock); // outra thread (ex.: a pré-carga) já está montando este raster: espera em vez de duplicar o trabalho
        }
        building_.insert(id);
    }

    CelRaster built;
    if (content.hasLast() && content.parentId() != kInvalidContentId) {
        QImage parentImage;
        QPoint parentOrigin;
        bool have = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            have = lru_.lookup(content.parentId(), &parentImage, &parentOrigin);
        }
        if (have) {
            built = derive(rect, parentImage, parentOrigin, content.lastStroke());
            ++derives_;
        }
    }
    if (built.isNull()) { // refaz tudo a partir dos traços
        QImage img(rect.size(), QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        StrokeRenderer::replayAt(img, rect.topLeft(), content.strokes());
        built = CelRaster{img, rect.topLeft()};
        ++renders_;
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        lru_.insert(id, built.image, built.origin);
        building_.remove(id);
    }
    cv_.notify_all();
    return built;
}

CelRaster ContentRasterCache::raster(const CelContent& content, int frameIndex)
{
    if (!content.isAnimated() || frameIndex < 0)
        return raster(content);
    const QRect rect = content.bounds().intersected(workspaceRect());
    if (rect.isEmpty())
        return {};
    // chave própria (bit alto ligado: nunca coincide com um id de conteúdo) = conteúdo + variação no quadro
    quint64 key = content.id() * 0x9e3779b97f4a7c15ull ^ boil::variantKey(content.animations(), frameIndex);
    key |= 1ull << 63;
    {
        std::unique_lock<std::mutex> lock(mutex_);
        for (;;) {
            QImage img;
            QPoint origin;
            if (lru_.lookup(key, &img, &origin))
                return CelRaster{img, origin};
            if (!building_.contains(key))
                break;
            cv_.wait(lock);
        }
        building_.insert(key);
    }
    QImage img(rect.size(), QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    StrokeRenderer::replayAt(img, rect.topLeft(), boil::animate(content.strokes(), frameIndex));
    const CelRaster built{img, rect.topLeft()};
    ++variantRenders_;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        lru_.insert(key, built.image, built.origin);
        building_.remove(key);
    }
    cv_.notify_all();
    return built;
}

bool ContentRasterCache::has(ContentId id) const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return lru_.contains(id);
}

bool ContentRasterCache::hasRoom() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return lru_.bytesUsed() < lru_.budgetBytes() / 10 * 6;
}

void ContentRasterCache::insert(ContentId id, const CelRaster& raster)
{
    if (raster.isNull())
        return;
    std::lock_guard<std::mutex> lock(mutex_);
    lru_.insert(id, raster.image, raster.origin);
}

void ContentRasterCache::demote(ContentId id)
{
    std::lock_guard<std::mutex> lock(mutex_);
    lru_.demote(id);
}

void ContentRasterCache::clear()
{
    std::lock_guard<std::mutex> lock(mutex_);
    lru_.clear();
}

qint64 ContentRasterCache::bytesUsed() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return lru_.bytesUsed();
}

qint64 ContentRasterCache::staleBytes() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return lru_.staleBytes();
}

int ContentRasterCache::entryCount() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return lru_.count();
}

quint64 ContentRasterCache::hitCount() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return lru_.hits();
}

} // namespace flippad
