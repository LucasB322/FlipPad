#include "drawing/StrokeRenderer.h"

#include <algorithm>
#include <vector>

#include <QPainter>

#include "domain/CelContent.h"
#include "drawing/BrushDabs.h"
#include "drawing/MaterialStroke.h"
#include "drawing/StrokeRasterizer.h"
#include "drawing/TextLayout.h"

namespace flippad {

namespace StrokeRenderer {

bool isClassicDirect(const Stroke& s)
{
    return s.patch.isEmpty() && s.brush.engine == BrushEngine::Classic && s.brush.opacity >= 1.f &&
           (s.brush.tool == ToolType::Brush || s.brush.tool == ToolType::Eraser);
}

// (QHash precisa de um tipo de chave simples: o par de índices do ladrilho vira um inteiro de 64 bits)

QImage patchImage(const RasterPatch& patch)
{
    if (!patch.isValid())
        return {};
    return QImage(reinterpret_cast<const uchar*>(patch.pixels.constData()), patch.size.width(), patch.size.height(),
                  patch.size.width() * 4, QImage::Format_ARGB32_Premultiplied);
}

RasterPatch makePatch(const QImage& image, QPoint imageOrigin, const QRect& rect)
{
    RasterPatch p;
    if (rect.isEmpty())
        return p;
    const QImage part = image.copy(rect.translated(-imageOrigin)).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    p.origin = rect.topLeft();
    p.size = rect.size();
    p.pixels.resize(qsizetype(rect.width()) * rect.height() * 4);
    for (int y = 0; y < rect.height(); ++y)
        memcpy(p.pixels.data() + qsizetype(y) * rect.width() * 4, part.constScanLine(y), size_t(rect.width()) * 4);
    return p;
}

static quint64 tileKey(int tx, int ty)
{
    return (quint64(quint32(tx)) << 32) | quint64(quint32(ty));
}

static int tileIndex(int v)
{
    return v >= 0 ? v / kTile : -((-v + kTile - 1) / kTile);
}

QRect classicCoverage(QImage& mask, QPoint maskOrigin, const Stroke& s, int firstPiece, int lastPiece, bool withDot, CoverageTiles& tiles)
{
    const int n = int(s.points.size());
    if (n == 0)
        return {};
    // área conservadora do que será pintado: os pontos envolvidos nas peças + o raio do pincel
    const int lo = withDot ? 0 : qMax(0, firstPiece - 1);
    const int hi = withDot ? 0 : qMin(n - 1, lastPiece);
    if (!withDot && firstPiece >= lastPiece)
        return {};
    QRectF hull(QPointF(s.points[lo].x, s.points[lo].y), QSizeF(0, 0));
    for (int i = lo; i <= hi; ++i)
        hull |= QRectF(QPointF(s.points[i].x, s.points[i].y), QSizeF(0.001, 0.001));
    const double margin = s.brush.boundsMargin();
    const QRect area = hull.adjusted(-margin, -margin, margin, margin).toAlignedRect().intersected(QRect(maskOrigin, mask.size()));
    if (area.isEmpty())
        return {};
    Stroke opaque = s; // o mesmo desenho vetorial, opaco
    opaque.brush.tool = ToolType::Brush;
    opaque.brush.color = QColor(0, 0, 0);
    for (int ty = tileIndex(area.top()); ty <= tileIndex(area.bottom()); ++ty) {
        for (int tx = tileIndex(area.left()); tx <= tileIndex(area.right()); ++tx) {
            QImage& tile = tiles[tileKey(tx, ty)];
            if (tile.isNull()) {
                tile = QImage(kTile, kTile, QImage::Format_ARGB32_Premultiplied);
                tile.fill(Qt::transparent);
            }
            const QPoint tileOrigin(tx * kTile, ty * kTile);
            {
                QPainter p(&tile);
                p.translate(-tileOrigin);
                StrokeRasterizer::configurePainter(p, opaque.brush);
                if (withDot)
                    StrokeRasterizer::drawDot(p, opaque);
                else
                    StrokeRasterizer::drawPieces(p, opaque, firstPiece, lastPiece);
            }
            const QRect copy = area.intersected(QRect(tileOrigin, QSize(kTile, kTile)));
            for (int y = copy.top(); y <= copy.bottom(); ++y) {
                const QRgb* src = reinterpret_cast<const QRgb*>(tile.constScanLine(y - tileOrigin.y()));
                uchar* dst = mask.scanLine(y - maskOrigin.y());
                for (int x = copy.left(); x <= copy.right(); ++x)
                    dst[x - maskOrigin.x()] = uchar(qAlpha(src[x - tileOrigin.x()]));
            }
        }
    }
    return area;
}

// Máscara de cobertura do traço (A8) no retângulo `rect` do quadro.
static QImage strokeMask(const Stroke& s, const QRect& rect)
{
    QImage mask(rect.size(), QImage::Format_Alpha8);
    mask.fill(0);
    if (s.brush.engine == BrushEngine::Dab) {
        dabs::stampStroke(mask, rect.topLeft(), s);
    } else { // clássico: em ladrilhos canônicos (o ponto inicial e depois todas as peças, como ao vivo)
        CoverageTiles tiles;
        classicCoverage(mask, rect.topLeft(), s, 0, 0, true, tiles);
        classicCoverage(mask, rect.topLeft(), s, 0, StrokeRasterizer::availablePieces(int(s.points.size()), true), false, tiles);
    }
    return mask;
}

void apply(QImage& image, QPoint origin, const Stroke& s)
{
    const QRect imageRect(origin, image.size());
    if (!s.patch.isEmpty()) {
        const QImage patch = patchImage(s.patch);
        if (patch.isNull())
            return;
        QPainter p(&image);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.drawImage(s.patch.origin - origin, patch);
        return;
    }
    if (s.isText()) { // V.3 fase 7: texto composto por cima do que veio antes (a borracha depois o apaga)
        if (!CelContent::strokeBounds(s).intersects(imageRect))
            return;
        QPainter p(&image);
        p.translate(-origin.x(), -origin.y());
        text::paint(p, s.text);
        return;
    }
    if (s.points.isEmpty())
        return;
    if (s.brush.tool == ToolType::Smudge || s.brush.tool == ToolType::Fill)
        return; // sem remendo não há o que refazer (o arquivo guarda sempre o remendo)
    const QRect rect = CelContent::strokeBounds(s).intersected(imageRect);
    if (rect.isEmpty())
        return;
    if (MaterialStroke::usable(s.brush)) { // coleção Papercraft: uma peça de papel, papelão ou cartolina
        MaterialStroke::apply(image, origin, s, rect);
        return;
    }
    const QImage mask = strokeMask(s, rect);
    dabs::composite(image, origin, image, origin, mask, rect.topLeft(), rect, s.brush);
}

void replayAt(QImage& image, QPoint origin, const QList<Stroke>& strokes)
{
    for (const Stroke& s : strokes)
        apply(image, origin, s);
}

bool scalesFromFullSize(const QList<Stroke>& strokes)
{
    return !std::all_of(strokes.cbegin(), strokes.cend(), [](const Stroke& s) { return isClassicDirect(s); });
}

// a parte do conteúdo que aparece na miniatura
static QRect visiblePart(const QImage& image, qreal scale, const QRect& bounds)
{
    return bounds.intersected(QRect(QPoint(0, 0), QSizeF(image.width() / scale, image.height() / scale).toSize()));
}

void shrink(QImage& image, const CelRaster& ready, qreal scale, const QRect& bounds)
{
    if (ready.isNull() || scale <= 0)
        return;
    const QRect visible = visiblePart(image, scale, bounds).intersected(QRect(ready.origin, ready.image.size()));
    if (visible.isEmpty())
        return;
    const QImage full = ready.image.copy(visible.translated(-ready.origin)); // (só a parte visível: a borda sai igual)
    QPainter p(&image);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.scale(scale, scale);
    p.drawImage(visible.topLeft(), full);
}

void replayScaled(QImage& image, const QList<Stroke>& strokes, qreal scale, const QRect& bounds)
{
    if (strokes.isEmpty() || scale <= 0)
        return;
    if (!scalesFromFullSize(strokes)) { // o caminho de sempre (miniaturas idênticas às de antes)
        StrokeRasterizer::replayScaled(image, strokes, scale);
        return;
    }
    const QRect visible = visiblePart(image, scale, bounds);
    if (visible.isEmpty())
        return;
    QImage full(visible.size(), QImage::Format_ARGB32_Premultiplied);
    full.fill(Qt::transparent);
    replayAt(full, visible.topLeft(), strokes);
    QPainter p(&image);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    p.scale(scale, scale);
    p.drawImage(visible.topLeft(), full);
}

} // namespace StrokeRenderer

std::optional<RasterPatch> floodFill(const CelRaster& layer, const QRect& domain, QPoint seed, const QColor& color, int tolerance)
{
    FillOptions o;
    o.tolerance = tolerance;
    return floodFill(layer, domain, seed, color, o);
}

std::optional<RasterPatch> floodFill(const CelRaster& layer, const QRect& domain, QPoint seed, const QColor& color, const FillOptions& options)
{
    if (domain.isEmpty() || !domain.contains(seed) || !color.isValid())
        return std::nullopt;
    const int w = domain.width(), h = domain.height();
    const auto place = [&](const CelRaster& r) { // pixels de um raster dentro do domínio (transparente onde não há)
        QImage img(domain.size(), QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        if (!r.isNull()) {
            QPainter p(&img);
            p.setCompositionMode(QPainter::CompositionMode_Source);
            p.drawImage(r.origin - domain.topLeft(), r.image);
        }
        return img;
    };
    QImage work = place(layer);
    const QImage bounds = options.reference ? place(*options.reference) : work; // quem define as bordas
    const auto at = [&](int x, int y) { return reinterpret_cast<const QRgb*>(bounds.constScanLine(y))[x]; };
    const QRgb target = at(seed.x() - domain.left(), seed.y() - domain.top());
    const int tol = std::clamp(options.tolerance, 0, 255);
    const auto similar = [&](QRgb c) {
        return std::abs(qRed(c) - qRed(target)) <= tol && std::abs(qGreen(c) - qGreen(target)) <= tol &&
               std::abs(qBlue(c) - qBlue(target)) <= tol && std::abs(qAlpha(c) - qAlpha(target)) <= tol;
    };
    // pode entrar: 1; parede (linha): 0. Fechar falhas = engordar as paredes metade da falha (a região não passa)
    std::vector<uchar> open(size_t(w) * size_t(h), 0);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            open[size_t(y) * w + x] = similar(at(x, y)) ? 1 : 0;
    std::vector<uchar> passable = open;
    const int half = std::clamp((options.gap + 1) / 2, 0, 16);
    if (half > 0) {
        std::vector<uchar> wall(size_t(w) * size_t(h));
        for (size_t i = 0; i < wall.size(); ++i)
            wall[i] = open[i] ? 0 : 1;
        // dilatação separável (quadrado de 2*half+1): linhas e depois colunas
        std::vector<uchar> tmp(wall.size(), 0);
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                uchar v = 0;
                for (int k = std::max(0, x - half); k <= std::min(w - 1, x + half) && !v; ++k)
                    v = wall[size_t(y) * w + k];
                tmp[size_t(y) * w + x] = v;
            }
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                uchar v = 0;
                for (int k = std::max(0, y - half); k <= std::min(h - 1, y + half) && !v; ++k)
                    v = tmp[size_t(k) * w + x];
                passable[size_t(y) * w + x] = v ? 0 : 1;
            }
        if (!passable[size_t(seed.y() - domain.top()) * w + (seed.x() - domain.left())])
            passable = open; // tocou bem perto de uma linha: sem fechar falhas
    }
    std::vector<uchar> region(size_t(w) * size_t(h), 0); // 1 = região, 2 = borda (folga de 1 px)
    std::vector<int> stack;
    stack.push_back((seed.y() - domain.top()) * w + (seed.x() - domain.left()));
    region[size_t(stack.back())] = 1;
    int x0 = w, y0 = h, x1 = -1, y1 = -1;
    while (!stack.empty()) {
        const int i = stack.back();
        stack.pop_back();
        const int x = i % w, y = i / w;
        x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
        const int nx[4] = {x - 1, x + 1, x, x};
        const int ny[4] = {y, y, y - 1, y + 1};
        for (int k = 0; k < 4; ++k) {
            if (nx[k] < 0 || ny[k] < 0 || nx[k] >= w || ny[k] >= h)
                continue;
            const int j = ny[k] * w + nx[k];
            if (region[size_t(j)] || !passable[size_t(j)])
                continue;
            region[size_t(j)] = 1;
            stack.push_back(j);
        }
    }
    if (half > 0) { // a região volta a encostar nas linhas (só onde de fato não há linha)
        for (int pass = 0; pass < half; ++pass) {
            std::vector<int> grow;
            for (int y = std::max(0, y0 - 1); y <= std::min(h - 1, y1 + 1); ++y)
                for (int x = std::max(0, x0 - 1); x <= std::min(w - 1, x1 + 1); ++x) {
                    const size_t i = size_t(y) * w + x;
                    if (region[i] || !open[i])
                        continue;
                    if ((x > 0 && region[i - 1] == 1) || (x + 1 < w && region[i + 1] == 1) || (y > 0 && region[i - size_t(w)] == 1) ||
                        (y + 1 < h && region[i + size_t(w)] == 1))
                        grow.push_back(int(i));
                }
            for (int i : grow) {
                region[size_t(i)] = 1;
                const int x = i % w, y = i / w;
                x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
            }
        }
    }
    const bool behind = qAlpha(target) < 128; // área vazia: a cor vai por baixo das linhas
    if (behind) { // 1 px de folga para cobrir a borda suavizada das linhas
        for (int y = std::max(0, y0 - 1); y <= std::min(h - 1, y1 + 1); ++y)
            for (int x = std::max(0, x0 - 1); x <= std::min(w - 1, x1 + 1); ++x) {
                if (region[size_t(y) * w + x])
                    continue;
                const bool near = (x > 0 && region[size_t(y) * w + x - 1] == 1) || (x + 1 < w && region[size_t(y) * w + x + 1] == 1) ||
                                  (y > 0 && region[size_t(y - 1) * w + x] == 1) || (y + 1 < h && region[size_t(y + 1) * w + x] == 1);
                if (near)
                    region[size_t(y) * w + x] = 2;
            }
        x0 = std::max(0, x0 - 1), y0 = std::max(0, y0 - 1), x1 = std::min(w - 1, x1 + 1), y1 = std::min(h - 1, y1 + 1);
    }
    const QRgb src = qPremultiply(color.rgba());
    bool changed = false;
    for (int y = y0; y <= y1; ++y) {
        QRgb* row = reinterpret_cast<QRgb*>(work.scanLine(y));
        for (int x = x0; x <= x1; ++x) {
            if (!region[size_t(y) * w + x])
                continue;
            const QRgb dst = row[x];
            QRgb out;
            if (behind) { // destino por cima: out = dst + src * (1 - alfa do destino)
                const float k = 1.f - qAlpha(dst) / 255.f;
                out = qRgba(qRed(dst) + int(std::lround(qRed(src) * k)), qGreen(dst) + int(std::lround(qGreen(src) * k)),
                            qBlue(dst) + int(std::lround(qBlue(src) * k)), qAlpha(dst) + int(std::lround(qAlpha(src) * k)));
            } else {
                out = src;
            }
            if (out != dst)
                changed = true;
            row[x] = out;
        }
    }
    if (!changed)
        return std::nullopt;
    const QRect rect = QRect(QPoint(x0, y0), QPoint(x1, y1)).translated(domain.topLeft());
    return StrokeRenderer::makePatch(work, domain.topLeft(), rect);
}

} // namespace flippad
