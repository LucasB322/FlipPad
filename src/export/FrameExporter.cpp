#include "export/FrameExporter.h"
#include <functional>

#include "drawing/LayerComposite.h"

#include <algorithm>

#include <QBuffer>
#include <QDir>
#include <QFileInfo>
#include <QPainter>
#include <QSaveFile>

#include "drawing/Paper.h"

namespace flippad {

OfflineRenderer::OfflineRenderer(const AnimationSettings& settings, Scene scene)
    : stage_(settings.canvasWidth, settings.canvasHeight)
    , fps_(settings.framesPerSecond)
    , scene_(std::move(scene))
    , cache_(stage_, 128LL * 1024 * 1024) // área de trabalho = Stage: o Backstage nunca é rasterizado aqui
{
}

int OfflineRenderer::holdOf(int frameIndex) const
{
    return frameIndex >= 0 && frameIndex < frameCount() ? std::max(1, scene_.frames.at(frameIndex).holdCount()) : 1;
}

int OfflineRenderer::totalTicks() const
{
    int total = 0;
    for (int i = 0; i < frameCount(); ++i)
        total += holdOf(i);
    return total;
}

QImage OfflineRenderer::render(int frameIndex, bool withPaper) const
{
    QImage out(stage_, QImage::Format_ARGB32_Premultiplied);
    out.fill(withPaper ? paperColor() : QColor(Qt::transparent));
    if (frameIndex < 0 || frameIndex >= frameCount())
        return out;
    const AnimationFrame& frame = scene_.frames.at(frameIndex);
    const auto rasterOf = [&](const Layer& layer) {
        if (layer.isMedia()) { // Mega Update: imagem ou vídeo, com a mesma colocação da vista
            const MediaAsset* asset = findAsset(scene_.assets, layer.media.assetId);
            if (!asset || !layer.media.visibleAt(frameIndex))
                return CelRaster{};
            qint64 t = 0;
            if (layer.content == LayerContent::Video) {
                qint64 ticks = 0, startTicks = 0;
                for (int i = 0; i < frameIndex; ++i) {
                    if (i == layer.media.startFrame)
                        startTicks = ticks;
                    ticks += holdOf(i);
                }
                if (layer.media.startFrame >= frameIndex)
                    startTicks = ticks;
                t = layer.media.trimStartUs + (ticks - startTicks) * 1'000'000 / std::max(1, fps_);
                if (t >= layer.media.trimEndUs)
                    return CelRaster{};
            }
            return media_.raster(layer, *asset, t, 1.0, QRect(QPoint(0, 0), stage_));
        }
        const CelPtr cel = frame.cel(layer.id);
        return cel ? cache_.raster(*cel, frameIndex) : CelRaster{};
    };
    QPainter painter(&out);
    // a mesma composição da vista: efeitos, máscaras, opacidade e mesclagem de cada camada
    QList<Layer> layers = scene_.layers; // Mega Update, Parte 2: efeitos no quadro (keyframes e animados)
    for (Layer& l : layers)
        if (!l.effects.isEmpty())
            l.effects = effectsAt(l.effects, frameIndex);
    for (const LayerSurface& s : composeLayers(layers, rasterOf, 1.0, QRect(QPoint(0, 0), stage_), &effects_)) {
        painter.setOpacity(s.opacity);
        painter.setCompositionMode(s.mode);
        painter.drawImage(s.raster.origin, s.raster.image);
    }
    return out;
}

namespace {

ExportResult fail(const QString& message)
{
    ExportResult r;
    r.error = message;
    return r;
}

bool writeBytes(const QString& path, const QByteArray& bytes, QString* error)
{
    QSaveFile file(path); // atômico: grava num temporário e só troca ao confirmar
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit()) {
        if (error)
            *error = QStringLiteral("Não foi possível gravar %1: %2").arg(QDir::toNativeSeparators(path), file.errorString());
        return false;
    }
    return true;
}

QByteArray encodePng(const QImage& image)
{
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes;
}

} // namespace

ExportResult exportFramePng(const OfflineRenderer& renderer, int frameIndex, const QString& filePath, bool transparentBackground)
{
    if (frameIndex < 0 || frameIndex >= renderer.frameCount())
        return fail(QStringLiteral("O quadro %1 não existe.").arg(frameIndex + 1));
    const QString dir = QFileInfo(filePath).absolutePath();
    if (!QDir().mkpath(dir))
        return fail(QStringLiteral("Não foi possível criar a pasta %1.").arg(QDir::toNativeSeparators(dir)));
    const QByteArray bytes = encodePng(renderer.render(frameIndex, !transparentBackground));
    ExportResult r;
    if (bytes.isEmpty())
        return fail(QStringLiteral("Falha ao codificar o PNG."));
    if (!writeBytes(filePath, bytes, &r.error))
        return r;
    r.ok = true;
    r.files = 1;
    r.folder = dir;
    r.firstFile = filePath;
    return r;
}

ExportResult exportSequencePng(const OfflineRenderer& renderer, const QString& folder, const ExportOptions& options,
                               const std::function<bool(int, int)>& progress)
{
    if (renderer.frameCount() == 0)
        return fail(QStringLiteral("O projeto não tem quadros."));
    if (!QDir().mkpath(folder))
        return fail(QStringLiteral("Não foi possível criar a pasta %1.").arg(QDir::toNativeSeparators(folder)));
    const int total = options.expandHolds ? renderer.totalTicks() : renderer.frameCount();
    const int digits = std::max(4, int(QString::number(total).size()));
    ExportResult result;
    result.folder = folder;
    QStringList created;
    const auto cleanup = [&created] {
        for (const QString& path : std::as_const(created))
            QFile::remove(path);
    };
    int written = 0;
    for (int i = 0; i < renderer.frameCount(); ++i) {
        const int copies = options.expandHolds ? renderer.holdOf(i) : 1;
        const QByteArray bytes = encodePng(renderer.render(i, !options.transparentBackground)); // codifica uma vez por quadro
        if (bytes.isEmpty()) {
            cleanup();
            return fail(QStringLiteral("Falha ao codificar o quadro %1.").arg(i + 1));
        }
        for (int c = 0; c < copies; ++c) {
            if (progress && !progress(written, total)) {
                cleanup();
                result.cancelled = true;
                result.files = 0;
                result.firstFile.clear();
                return result;
            }
            const QString name = QStringLiteral("%1-%2.png").arg(options.prefix).arg(written + 1, digits, 10, QLatin1Char('0'));
            const QString path = QDir(folder).filePath(name);
            QString error;
            if (!writeBytes(path, bytes, &error)) {
                cleanup();
                return fail(error);
            }
            created << path;
            if (written == 0)
                result.firstFile = path;
            ++written;
        }
    }
    if (progress)
        progress(written, total);
    result.ok = true;
    result.files = written;
    return result;
}

} // namespace flippad
