#include "DioramaItem.h"

#include <QLoggingCategory>
#include <QPainter>
#include <QQuickWindow>
#include <QSGGeometryNode>
#include <QSGRendererInterface>
#include <QSGSimpleTextureNode>
#include <QSGTexture>
#include <QSGTextureMaterial>

#include <algorithm>
#include <cmath>
#include <utility>

#include "brand/SplashScenes.h"

namespace flippad::papercraft {

Q_LOGGING_CATEGORY(lcOpening, "flippad.abertura", QtInfoMsg)

using diorama::Element;
using diorama::Skin;

namespace {

constexpr double kLongTick = 0.066;       // s: mais que isso é engasgo, não quadro
constexpr double kSoftwareRate = 12;      // quadros por segundo sem placa de vídeo
constexpr double kSoftwareDensity = 0.55; // e o tamanho deles

// Um lugar na pilha de peças do quadro: a matriz, a opacidade e um retângulo (ou pedaço) com a textura da peça.
struct Slot {
    QSGTransformNode* transform = nullptr;
    QSGOpacityNode* opacity = nullptr;
    QSGGeometryNode* shape = nullptr;
    QSGGeometry* geometry = nullptr;
    QSGTextureMaterial* material = nullptr;
    int image = -1;
    QPolygonF clip;
    QSGTexture* texture = nullptr;
};

class SceneRoot : public QSGNode {
public:
    ~SceneRoot() override
    {
        for (const Loaded& l : std::as_const(loaded))
            delete l.texture;
        delete pageTexture;
        delete blank;
    }
    // a peça vai ser trocada: ninguém pode continuar apontando para a textura antiga
    void forget(QSGTexture* texture)
    {
        for (Slot& s : slots_) {
            if (s.texture != texture)
                continue;
            s.texture = nullptr;
            s.image = -1;
            s.material->setTexture(blank);
            s.shape->markDirty(QSGNode::DirtyMaterial);
        }
    }
    struct Loaded {
        QSGTexture* texture = nullptr;
        QRectF rect;
        double density = 0;
    };
    QHash<int, Loaded> loaded;
    std::vector<Slot> slots_;
    QSGTexture* blank = nullptr; // 1 x 1 transparente
    // desenho por software: o quadro inteiro
    QSGSimpleTextureNode* page = nullptr;
    QSGTexture* pageTexture = nullptr;
    std::vector<double> pageKey;
};

Slot makeSlot()
{
    Slot s;
    s.transform = new QSGTransformNode;
    s.opacity = new QSGOpacityNode;
    s.shape = new QSGGeometryNode;
    s.geometry = new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 4);
    s.geometry->setDrawingMode(QSGGeometry::DrawTriangleStrip);
    s.material = new QSGTextureMaterial;
    s.material->setFiltering(QSGTexture::Linear);
    s.shape->setGeometry(s.geometry);
    s.shape->setMaterial(s.material);
    s.shape->setFlag(QSGNode::OwnsGeometry);
    s.shape->setFlag(QSGNode::OwnsMaterial);
    s.opacity->appendChildNode(s.shape);
    s.transform->appendChildNode(s.opacity);
    return s;
}

// O polígono convexo como tira de triângulos: 0, 1, n-1, 2, n-2...
void shapeSlot(Slot& slot, const QPolygonF& polygon, const QRectF& rect)
{
    const int n = int(polygon.size());
    if (slot.geometry->vertexCount() != n)
        slot.geometry->allocate(n);
    auto* v = slot.geometry->vertexDataAsTexturedPoint2D();
    const QRectF sub = slot.texture->normalizedTextureSubRect();
    for (int k = 0; k < n; ++k) {
        const int from = k == 0 ? 0 : k % 2 ? (k + 1) / 2 : n - k / 2;
        const QPointF p = polygon[from];
        const double u = (p.x() - rect.x()) / rect.width(), w = (p.y() - rect.y()) / rect.height();
        v[k].set(float(p.x()), float(p.y()), float(sub.x() + u * sub.width()), float(sub.y() + w * sub.height()));
    }
}

QPolygonF corners(const QRectF& r)
{
    return QPolygonF({r.topLeft(), r.bottomLeft(), r.bottomRight(), r.topRight()});
}

} // namespace

DioramaItem::DioramaItem(QQuickItem* parent) : QQuickItem(parent), ticker_(this)
{
    setFlag(ItemHasContents, true);
    watch_.setInterval(30);
    connect(&watch_, &QTimer::timeout, this, [this] {
        std::erase_if(retired_, [](const auto& s) { return s->done(); });
        const bool painting = studio_ && !studio_->done();
        if (studio_ && ticker_.state() != QAbstractAnimation::Running)
            update();
        if (!painting && retired_.empty())
            watch_.stop();
    });
}

DioramaItem::~DioramaItem()
{
    ticker_.stop();
}

QString DioramaItem::caption() const
{
    return brand::splashCaption(progress_ >= 1 && !isAssembled() ? -1 : progress_); // "Tudo pronto!" só com a maquete pronta
}
qreal DioramaItem::captionOpacity() const { return diorama::captionOpacity(time_); }

void DioramaItem::setRunning(bool on)
{
    if (on == running_)
        return;
    running_ = on;
    refreshTicker();
    emit runningChanged();
}

void DioramaItem::setReady(bool on)
{
    if (on == ready_)
        return;
    ready_ = on;
    emit readyChanged();
}

void DioramaItem::put(qreal time, qreal finale)
{
    time = std::max<qreal>(0, time);
    finale = std::clamp<qreal>(finale, 0, 1);
    if (time == time_ && finale == finale_)
        return;
    const bool wasLeaving = isLeaving(), wasAssembled = isAssembled();
    time_ = time;
    finale_ = finale;
    emit timeChanged();
    if (wasAssembled != isAssembled())
        emit captionChanged();
    if (wasLeaving != isLeaving())
        emit leavingChanged();
    update();
}

void DioramaItem::setTime(qreal t) { put(t, finale_); }
void DioramaItem::setFinale(qreal f) { put(time_, f); }

void DioramaItem::setProgress(qreal p)
{
    if (p == progress_)
        return;
    progress_ = p;
    emit progressChanged();
    emit captionChanged();
    update();
}

void DioramaItem::setLogo(const QRectF& r)
{
    if (r == logo_)
        return;
    logo_ = r;
    land();
}

void DioramaItem::setLogoNamed(bool on)
{
    if (on == logoNamed_)
        return;
    logoNamed_ = on;
    land();
}

void DioramaItem::land()
{
    landing_ = logo_.isEmpty() ? diorama::Landing{} : diorama::Landing::onLogo(logo_, logoNamed_);
    emit landingChanged();
    update();
}

void DioramaItem::restart()
{
    done_ = false;
    waited_ = 0;
    lastTick_ = -1;
    sinceStart_.invalidate();
    put(0, 0);
    refreshTicker();
}

void DioramaItem::refreshTicker()
{
    const bool on = running_ && isVisible() && !done_;
    if (on && ticker_.state() != QAbstractAnimation::Running) {
        lastTick_ = -1;
        ticker_.start();
    } else if (!on && ticker_.state() == QAbstractAnimation::Running) {
        ticker_.stop();
    }
}

void DioramaItem::advance(int ms)
{
    const int last = std::exchange(lastTick_, ms);
    if (sinceFrame_.isValid())
        longestGap_ = std::max(longestGap_, sinceFrame_.elapsed());
    sinceFrame_.start();
    if (last < 0) { // o primeiro aviso só acerta o relógio
        if (!sinceStart_.isValid()) {
            sinceStart_.start();
            longestGap_ = 0;
            frames_ = 0;
        }
        prepareStudio();
        update();
        return;
    }
    const double real = std::max(0, ms - last) / 1000.0;
    double dt = real;
    if (dt > kLongTick && waited_ < kPatience) { // a linha principal engasgou: continua de onde estava
        waited_ += dt - kLongTick;
        dt = kLongTick;
    }
    if (time_ < diorama::kIntro) {
        if (waited_ < kPatience && studio_ && studio_->paintedUpTo() <= time_ + dt * diorama::kPace) {
            waited_ += real; // a próxima peça ainda está sendo pintada
            return;
        }
        put(time_ + dt * diorama::kPace, 0);
        return;
    }
    if (!ready_ && finale_ <= 0) { // montada, esperando o aplicativo: respira
        put(time_ + dt * diorama::kPace, 0);
        return;
    }
    if (finale_ >= 1) {
        if (!done_) {
            done_ = true;
            qCInfo(lcOpening, "[abertura 3D] %d quadros em %d ms, maior intervalo %d ms, esperas %d ms, %d peças pintadas em %d ms",
                   int(frames_), int(sinceStart_.elapsed()), int(longestGap_), int(waited_ * 1000), textures_.load(),
                   studio_ ? studio_->tookMs() : 0);
            emit finished();
            // (a parada do relógio não pode acontecer dentro do aviso dele)
            QMetaObject::invokeMethod(this, &DioramaItem::refreshTicker, Qt::QueuedConnection);
        }
        return;
    }
    put(time_ + dt * diorama::kPace, finale_ + dt / diorama::kFinale);
}

void DioramaItem::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() == oldGeometry.size())
        return;
    layout_ = diorama::layoutFor(size());
    emit layoutChanged();
    prepareStudio();
    update();
}

void DioramaItem::itemChange(ItemChange change, const ItemChangeData& data)
{
    QQuickItem::itemChange(change, data);
    if (change == ItemVisibleHasChanged) {
        if (data.boolValue)
            prepareStudio();
        else
            retireStudio(); // a abertura acabou: a memória das peças volta (as texturas, no próximo quadro)
        refreshTicker();
        update();
    } else if (change == ItemSceneChange || change == ItemDevicePixelRatioHasChanged) {
        prepareStudio();
        update();
    }
}

void DioramaItem::retireStudio()
{
    if (!studio_)
        return;
    studio_->cancel();
    if (!studio_->done()) { // termina a peça que está na mão sem segurar ninguém
        retired_.push_back(std::move(studio_));
        watch_.start();
    }
    studio_.reset();
}

void DioramaItem::prepareStudio()
{
    if (!isVisible() || !window() || width() < 8 || height() < 8)
        return;
    const double density = diorama::densityFor(layout_, window()->effectiveDevicePixelRatio());
    if (studio_ && qFuzzyCompare(studio_->density(), density))
        return;
    retireStudio(); // outra tela ou outro tamanho: as texturas antigas servem até as novas ficarem prontas
    studio_ = std::make_unique<diorama::Studio>(density);
    watch_.start();
}

QSGNode* DioramaItem::updatePaintNode(QSGNode* old, UpdatePaintNodeData*)
{
    auto* root = static_cast<SceneRoot*>(old);
    if (!isVisible() || !window() || width() < 8 || height() < 8 || !studio_) {
        delete root;
        held_ = 0;
        return nullptr;
    }
    ++frames_;
    if (!root) {
        root = new SceneRoot;
        QImage none(1, 1, QImage::Format_ARGB32_Premultiplied);
        none.fill(Qt::transparent);
        root->blank = window()->createTextureFromImage(none, QQuickWindow::TextureHasAlphaChannel);
    }

    if (window()->rendererInterface()->graphicsApi() == QSGRendererInterface::Software) {
        const bool moving = ticker_.state() == QAbstractAnimation::Running;
        const double t = moving ? std::floor(time_ * kSoftwareRate) / kSoftwareRate : time_;
        const std::vector<double> key{t, finale_, progress_, width(), height(), double(studio_->painted()), logo_.x(), logo_.y(), logo_.width(),
                                      double(logoNamed_)};
        if (root->page && key == root->pageKey)
            return root;
        root->pageKey = key;
        const double k = moving ? kSoftwareDensity : window()->effectiveDevicePixelRatio();
        QImage frame(QSize(std::max(1, int(width() * k)), std::max(1, int(height() * k))), QImage::Format_ARGB32_Premultiplied);
        frame.fill(Qt::transparent);
        const std::vector<Element> elements = diorama::frame(layout_, t, progress_, finale_, landing_);
        int missing = 0;
        {
            QPainter p(&frame);
            p.scale(frame.width() / width(), frame.height() / height());
            diorama::paint(p, elements, [this, &missing](int image) {
                Skin skin = studio_->skin(image);
                missing += skin.image.isNull();
                return skin;
            });
        }
        QSGTexture* fresh = window()->createTextureFromImage(frame, QQuickWindow::TextureHasAlphaChannel);
        if (!root->page) {
            root->page = new QSGSimpleTextureNode;
            root->page->setFiltering(QSGTexture::Linear);
            root->page->setTexture(fresh);
            root->appendChildNode(root->page);
        } else {
            root->page->setTexture(fresh);
        }
        root->page->setRect(boundingRect());
        delete root->pageTexture;
        root->pageTexture = fresh;
        held_ = 1;
        elements_ = int(elements.size());
        missing_ = missing;
        ++textures_;
        return root;
    }

    const std::vector<Element> elements = diorama::frame(layout_, time_, progress_, finale_, landing_);
    int used = 0, missing = 0;
    for (const Element& e : elements) {
        SceneRoot::Loaded& piece = root->loaded[e.image];
        if (!piece.texture || !qFuzzyCompare(piece.density, studio_->density())) {
            const Skin skin = studio_->skin(e.image);
            if (!skin.image.isNull()) { // a peça sobe para a placa de vídeo na primeira vez que aparece, e só
                QSGTexture* before = piece.texture;
                if (before)
                    root->forget(before);
                piece.texture = window()->createTextureFromImage(skin.image, QQuickWindow::TextureHasAlphaChannel);
                piece.texture->setFiltering(QSGTexture::Linear);
                piece.rect = skin.rect;
                piece.density = studio_->density();
                ++textures_;
                delete before;
            }
        }
        if (!piece.texture) {
            ++missing;
            continue;
        }
        if (size_t(used) == root->slots_.size()) {
            root->slots_.push_back(makeSlot());
            root->appendChildNode(root->slots_.back().transform);
        }
        Slot& slot = root->slots_[size_t(used++)];
        if (slot.image != e.image || slot.texture != piece.texture || slot.clip != e.clip) {
            const bool other = slot.texture != piece.texture;
            slot.image = e.image;
            slot.texture = piece.texture;
            slot.clip = e.clip;
            shapeSlot(slot, e.clip.isEmpty() ? corners(piece.rect) : e.clip, piece.rect);
            slot.shape->markDirty(QSGNode::DirtyGeometry);
            if (other) {
                slot.material->setTexture(piece.texture);
                slot.shape->markDirty(QSGNode::DirtyMaterial);
            }
        }
        slot.transform->setMatrix(QMatrix4x4(e.map));
        slot.opacity->setOpacity(std::min(1.0, e.opacity));
    }
    for (size_t k = size_t(used); k < root->slots_.size(); ++k)
        root->slots_[k].opacity->setOpacity(0); // fica na árvore, mas o desenho pula
    elements_ = used;
    missing_ = missing;
    held_ = int(root->loaded.size()) - missing;
    return root;
}

} // namespace flippad::papercraft
