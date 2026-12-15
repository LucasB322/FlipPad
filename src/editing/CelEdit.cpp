#include "editing/CelEdit.h"

#include "drawing/Filters.h"
#include "drawing/StrokeRenderer.h"
#include "editing/FloatingContent.h"

namespace flippad {

CelPtr withPixels(const CelPtr& cel, const CelRaster& result, const EditIds& ids)
{
    if (result.isNull())
        return cel;
    Stroke s;
    s.id = ids.stroke();
    s.brush.tool = ToolType::Fill; // "pixels prontos": o mesmo caminho exato da mistura, do preenchimento e da mescla
    s.brush.engine = BrushEngine::Dab;
    s.patch = StrokeRenderer::makePatch(result.image, result.origin, result.rect());
    if (!cel)
        return CelContent::create(ids.content(), {s});
    return cel->withStroke(ids.content(), std::move(s));
}

CelEdit transformCel(const CelPtr& cel, const CelRaster& raster, const SelectionMask& mask, const QTransform& m, const QRect& limit,
                     const EditIds& ids)
{
    if (!cel || raster.isNull() || m.isIdentity())
        return {cel, EditPath::Unchanged};
    const FloatingSelection floating(raster, mask, limit);
    if (floating.isEmpty())
        return {cel, EditPath::Unchanged};
    // vetorial só se o resultado inteiro continua dentro da área de trabalho (fora dela o desenho é cortado, como em pixels)
    const bool inside = limit.isEmpty() || limit.contains(m.mapRect(QRectF(cel->bounds())).toAlignedRect());
    if (floating.coversWholeContent() && inside) {
        if (CelPtr v = cel->transformed(ids.content(), m, ids.stroke))
            return {v, EditPath::Vector};
    }
    const CelRaster out = floating.compose(m);
    if (out.isNull())
        return {cel, EditPath::Unchanged};
    return {withPixels(cel, out, ids), EditPath::Pixels};
}

CelEdit filterCel(const CelPtr& cel, const CelRaster& raster, const SelectionMask& mask, const QList<LayerEffect>& effects,
                  const QRect& limit, const EditIds& ids)
{
    if (!cel || raster.isNull())
        return {cel, EditPath::Unchanged};
    const CelRaster out = filterWithinSelection(raster, mask, effects, limit);
    if (out.isNull())
        return {cel, EditPath::Unchanged};
    return {withPixels(cel, out, ids), EditPath::Pixels};
}

CelEdit bakeEffects(const CelPtr& cel, const CelRaster& raster, const QList<LayerEffect>& effects, const QRect& limit, const EditIds& ids)
{
    if (!cel || raster.isNull() || !filters::hasEnabled(effects))
        return {cel, EditPath::Unchanged};
    const CelRaster out = filters::applyChain(raster, effects, 1.0, limit);
    return {withPixels(cel, out, ids), EditPath::Pixels};
}

} // namespace flippad
