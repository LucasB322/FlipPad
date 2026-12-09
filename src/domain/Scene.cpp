#include "domain/Scene.h"

#include <QSet>

namespace flippad {

bool validateScene(const Scene& scene, QString* error)
{
    const auto fail = [error](const QString& why) {
        if (error)
            *error = why;
        return false;
    };

    if (scene.layers.isEmpty())
        return fail(QStringLiteral("a cena precisa de ao menos uma camada"));
    if (scene.frames.isEmpty())
        return fail(QStringLiteral("a cena precisa de ao menos um quadro"));

    QSet<LayerId> layerIds;
    for (const Layer& layer : scene.layers) {
        if (layer.id == kInvalidLayerId)
            return fail(QStringLiteral("camada com id inválido"));
        if (layerIds.contains(layer.id))
            return fail(QStringLiteral("id de camada repetido: %1").arg(layer.id));
        layerIds.insert(layer.id);
        if (!(layer.opacity >= 0.0 && layer.opacity <= 1.0))
            return fail(QStringLiteral("opacidade fora de [0,1] na camada %1").arg(layer.id));
        if (layer.name.size() > Layer::kMaxNameLength)
            return fail(QStringLiteral("nome longo demais na camada %1").arg(layer.id));
    }

    QSet<FrameId> frameIds;
    for (const AnimationFrame& frame : scene.frames) {
        if (frame.id() == kInvalidFrameId)
            return fail(QStringLiteral("quadro com id inválido"));
        if (frameIds.contains(frame.id()))
            return fail(QStringLiteral("id de quadro repetido: %1").arg(frame.id()));
        frameIds.insert(frame.id());
        for (auto it = frame.cels().constBegin(); it != frame.cels().constEnd(); ++it) {
            if (!layerIds.contains(it.key()))
                return fail(QStringLiteral("o quadro %1 tem célula de uma camada inexistente (%2)")
                                .arg(frame.id())
                                .arg(it.key()));
            if (!it.value())
                return fail(QStringLiteral("célula nula no quadro %1").arg(frame.id()));
        }
    }
    if (scene.audio && !scene.audio->isValid())
        return fail(QStringLiteral("faixa de áudio inválida (duração, trecho, volume ou dados)"));
    if (scene.fonts.size() > EmbeddedFont::kMaxFonts)
        return fail(QStringLiteral("fontes incorporadas demais (%1)").arg(scene.fonts.size()));
    QSet<QString> families;
    for (const EmbeddedFont& f : scene.fonts) {
        if (f.family.isEmpty() || f.data.isEmpty() || f.data.size() > EmbeddedFont::kMaxBytes)
            return fail(QStringLiteral("fonte incorporada inválida (%1)").arg(f.family));
        if (families.contains(f.family))
            return fail(QStringLiteral("fonte incorporada repetida: %1").arg(f.family));
        families.insert(f.family);
    }
    return true;
}

} // namespace flippad
