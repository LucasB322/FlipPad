#include "app/BrushTipSync.h"

#include <QSet>

#include "domain/AnimationDocument.h"
#include "drawing/BrushTips.h"

namespace flippad {

void registerProjectTips(const AnimationDocument& document)
{
    for (const BrushTipData& t : document.brushTips())
        tips::registerEncoded(t.id, t.data, nullptr);
}

void syncProjectTips(AnimationDocument& document)
{
    if (tips::userTipCount() == 0)
        return;
    QSet<QString> seen;
    QSet<const CelContent*> visited;
    for (const AnimationFrame& f : document.scene().frames)
        for (const CelPtr& cel : f.cels()) {
            if (!cel || visited.contains(cel.get()))
                continue;
            visited.insert(cel.get());
            for (const Stroke& s : cel->strokes()) {
                const QString& id = s.brush.tip;
                if (id.isEmpty() || tips::isBuiltin(id) || seen.contains(id))
                    continue;
                seen.insert(id);
                const QImage mask = tips::mask(id);
                if (!mask.isNull())
                    document.addBrushTip(BrushTipData{id, tips::encode(mask)});
            }
        }
}

} // namespace flippad
