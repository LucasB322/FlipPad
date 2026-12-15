#include "drawing/StrokeRasterizer.h"

#include <QPainterPath>
#include <QPen>
#include <QPolygonF>

namespace flippad {
namespace {

QPointF pt(const StrokePoint& p) { return QPointF(p.x, p.y); }
QPointF mid(const StrokePoint& a, const StrokePoint& b)
{
    return QPointF((double(a.x) + double(b.x)) * 0.5, (double(a.y) + double(b.y)) * 0.5);
}

QRect padded(const QRectF& r, qreal width)
{
    const qreal m = width * 0.5 + 2.0;
    return r.adjusted(-m, -m, m, m).toAlignedRect();
}

// A borracha usa preto opaco com composição "DestinationOut" (remove alfa).
QColor inkColor(const BrushSettings& b)
{
    return b.tool == ToolType::Eraser ? QColor(0, 0, 0, 255) : b.color;
}

QRect drawPiece(QPainter& painter, const Stroke& s, int j)
{
    const int n = int(s.points.size());
    const QList<StrokePoint>& p = s.points;
    const qreal w = StrokeRasterizer::widthAt(s, qMin(j, n - 1));

    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(inkColor(s.brush), w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));

    if (j == 0) { // meia peça inicial: p0 -> ponto médio(p0, p1)
        const QPointF a = pt(p[0]);
        const QPointF b = mid(p[0], p[1]);
        painter.drawLine(QLineF(a, b));
        return padded(QRectF(a, b).normalized(), w);
    }
    if (j == n - 1) { // meia peça final: ponto médio(p[n-2], p[n-1]) -> p[n-1]
        const QPointF a = mid(p[n - 2], p[n - 1]);
        const QPointF b = pt(p[n - 1]);
        painter.drawLine(QLineF(a, b));
        return padded(QRectF(a, b).normalized(), w);
    }
    // curva quadrática entre dois pontos médios, com p[j] de controle
    const QPointF a = mid(p[j - 1], p[j]);
    const QPointF b = mid(p[j], p[j + 1]);
    const QPointF c = pt(p[j]);
    QPainterPath path(a);
    path.quadTo(c, b);
    painter.drawPath(path);
    return padded(QPolygonF({a, c, b}).boundingRect(), w);
}

} // namespace

float StrokeRasterizer::pressureFactor(const BrushSettings& brush, float pressure)
{
    if (!brush.pressureSensitive)
        return 1.f;
    return 0.15f + 0.85f * qBound(0.f, pressure, 1.f); // largura mínima de 15%
}

float StrokeRasterizer::widthAt(const Stroke& stroke, int pointIndex)
{
    const float w = stroke.brush.width * pressureFactor(stroke.brush, stroke.points.at(pointIndex).pressure);
    return qMax(0.5f, w);
}

int StrokeRasterizer::availablePieces(int pointCount, bool finished)
{
    if (pointCount < 2)
        return 0;
    return finished ? pointCount : pointCount - 1;
}

void StrokeRasterizer::configurePainter(QPainter& painter, const BrushSettings& brush)
{
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setCompositionMode(brush.tool == ToolType::Eraser ? QPainter::CompositionMode_DestinationOut
                                                              : QPainter::CompositionMode_SourceOver);
}

QRect StrokeRasterizer::drawDot(QPainter& painter, const Stroke& stroke)
{
    if (stroke.points.isEmpty())
        return {};
    const QPointF c = pt(stroke.points.first());
    const qreal w = widthAt(stroke, 0);
    painter.setPen(Qt::NoPen);
    painter.setBrush(inkColor(stroke.brush));
    painter.drawEllipse(c, w * 0.5, w * 0.5);
    return padded(QRectF(c, c).normalized(), w);
}

QRect StrokeRasterizer::drawPieces(QPainter& painter, const Stroke& stroke, int first, int last)
{
    QRect dirty;
    const int maxPiece = availablePieces(int(stroke.points.size()), true);
    for (int j = qMax(0, first); j < qMin(last, maxPiece); ++j)
        dirty = dirty.united(drawPiece(painter, stroke, j));
    return dirty;
}

QRect StrokeRasterizer::drawStroke(QPainter& painter, const Stroke& stroke)
{
    if (stroke.points.isEmpty())
        return {};
    configurePainter(painter, stroke.brush);
    QRect dirty = drawDot(painter, stroke);
    dirty = dirty.united(drawPieces(painter, stroke, 0, availablePieces(int(stroke.points.size()), true)));
    return dirty;
}

void StrokeRasterizer::replay(QImage& image, const QList<Stroke>& strokes, qsizetype from)
{
    if (from >= strokes.size())
        return;
    QPainter painter(&image);
    for (qsizetype i = qMax<qsizetype>(0, from); i < strokes.size(); ++i)
        drawStroke(painter, strokes.at(i));
}

void StrokeRasterizer::replayAt(QImage& image, QPoint origin, const QList<Stroke>& strokes)
{
    if (strokes.isEmpty())
        return;
    QPainter painter(&image);
    painter.translate(-origin.x(), -origin.y());
    for (const Stroke& stroke : strokes)
        drawStroke(painter, stroke);
}

void StrokeRasterizer::replayScaled(QImage& image, const QList<Stroke>& strokes, qreal scale)
{
    if (strokes.isEmpty() || scale <= 0)
        return;
    QPainter painter(&image);
    painter.scale(scale, scale);
    for (const Stroke& stroke : strokes)
        drawStroke(painter, stroke);
}

} // namespace flippad
