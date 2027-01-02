#include "domain/Scene.h"
#include "domain/Language.h"

#include <QSet>

#include <cmath>

namespace flippad {

bool validateScene(const Scene& scene, QString* error)
{
    const auto fail = [error](const QString& why) {
        if (error)
            *error = why;
        return false;
    };

    if (scene.layers.isEmpty())
        return fail(say("a cena precisa de ao menos uma camada"));
    if (scene.frames.isEmpty())
        return fail(say("a cena precisa de ao menos um quadro"));

    QSet<LayerId> layerIds;
    QSet<LayerId> mediaLayers;
    for (const Layer& layer : scene.layers) {
        if (layer.id == kInvalidLayerId)
            return fail(say("camada com id inválido"));
        if (layerIds.contains(layer.id))
            return fail(say("id de camada repetido: %1").arg(layer.id));
        layerIds.insert(layer.id);
        if (layer.isMedia())
            mediaLayers.insert(layer.id);
        if (!(layer.opacity >= 0.0 && layer.opacity <= 1.0))
            return fail(say("opacidade fora de [0,1] na camada %1").arg(layer.id));
        if (layer.name.size() > Layer::kMaxNameLength)
            return fail(say("nome longo demais na camada %1").arg(layer.id));
    }

    QSet<FrameId> frameIds;
    for (const AnimationFrame& frame : scene.frames) {
        if (frame.id() == kInvalidFrameId)
            return fail(say("quadro com id inválido"));
        if (frameIds.contains(frame.id()))
            return fail(say("id de quadro repetido: %1").arg(frame.id()));
        frameIds.insert(frame.id());
        for (auto it = frame.cels().constBegin(); it != frame.cels().constEnd(); ++it) {
            if (mediaLayers.contains(it.key()))
                return fail(say("o quadro %1 tem desenho numa camada de mídia (%2)").arg(frame.id()).arg(it.key()));
            if (!layerIds.contains(it.key()))
                return fail(say("o quadro %1 tem célula de uma camada inexistente (%2)")
                                .arg(frame.id())
                                .arg(it.key()));
            if (!it.value())
                return fail(say("célula nula no quadro %1").arg(frame.id()));
        }
    }
    QSet<QString> assetIds;
    for (const MediaAsset& a : scene.assets) {
        if (assetIds.contains(a.id))
            return fail(say("ativo de mídia repetido: %1").arg(a.id));
        assetIds.insert(a.id);
        QString why;
        if (!validateAsset(a, &why))
            return fail(why);
    }
    for (const Layer& layer : scene.layers) {
        QString why;
        if (!validateMediaLayer(layer, scene.assets, &why))
            return fail(why);
    }
    {
        QString why;
        if (!validateArrangement(scene.audio, scene.assets, &why))
            return fail(why);
    }
    if (scene.fonts.size() > EmbeddedFont::kMaxFonts)
        return fail(say("fontes incorporadas demais (%1)").arg(scene.fonts.size()));
    QSet<QString> families;
    for (const EmbeddedFont& f : scene.fonts) {
        if (f.family.isEmpty() || f.data.isEmpty() || f.data.size() > EmbeddedFont::kMaxBytes)
            return fail(say("fonte incorporada inválida (%1)").arg(f.family));
        if (families.contains(f.family))
            return fail(say("fonte incorporada repetida: %1").arg(f.family));
        families.insert(f.family);
    }
    return true;
}

const MediaAsset* findAsset(const QList<MediaAsset>& assets, const QString& id)
{
    for (const MediaAsset& a : assets) {
        if (a.id == id)
            return &a;
    }
    return nullptr;
}

bool validateMediaLayer(const Layer& layer, const QList<MediaAsset>& assets, QString* error)
{
    const auto fail = [error](const QString& why) {
        if (error)
            *error = why;
        return false;
    };
    if (!layer.isMedia())
        return true;
    const MediaPlacement& m = layer.media;
    const MediaAsset* asset = findAsset(assets, m.assetId);
    const MediaKind want = layer.content == LayerContent::Image ? MediaKind::Image : MediaKind::Video;
    if (!asset || asset->kind != want)
        return fail(say("camada %1: mídia inexistente").arg(layer.id));
    if (m.startFrame < 0 || m.frameCount < 0)
        return fail(say("camada %1: quadros da mídia inválidos").arg(layer.id));
    if (!std::isfinite(m.x) || !std::isfinite(m.y) || !std::isfinite(m.rotation) || std::abs(m.x) > 1e6 || std::abs(m.y) > 1e6
        || !(m.scaleX >= MediaPlacement::kMinScale && m.scaleX <= MediaPlacement::kMaxScale)
        || !(m.scaleY >= MediaPlacement::kMinScale && m.scaleY <= MediaPlacement::kMaxScale))
        return fail(say("camada %1: posição ou escala da mídia inválida").arg(layer.id));
    const QRectF& c = m.crop;
    if (!(c.left() >= 0 && c.top() >= 0 && c.right() <= 1.0 + 1e-9 && c.bottom() <= 1.0 + 1e-9 && c.width() > 0.001
          && c.height() > 0.001))
        return fail(say("camada %1: recorte inválido").arg(layer.id));
    if (want == MediaKind::Video
        && (m.trimStartUs < 0 || m.trimEndUs > asset->durationUs || m.trimEndUs - m.trimStartUs < 1000))
        return fail(say("camada %1: trecho do vídeo inválido").arg(layer.id));
    return true;
}

} // namespace flippad
