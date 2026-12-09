// TimelineController, parte 3 (V.3 fase 6): escala vertical das linhas, zoom temporal em torno de um ponto, duplo toque,
// folhear e reprodução rápida. As contas ficam aqui (testáveis); o QML só repassa o gesto.
#include <cmath>

#include "animation/PlaybackController.h"
#include "app/EditorController.h"
#include "app/TimelineController.h"

namespace flippad {

void TimelineController::setRowHeight(double height)
{
    if (!std::isfinite(height))
        return;
    height = height <= 0 ? 0 : qBound(kMinRow, height, kMaxRow);
    if (qFuzzyCompare(height + 1, rowHeight_ + 1))
        return;
    rowHeight_ = height;
    saveOnion();
    emit rowsChanged();
}

void TimelineController::scaleRows(double factor, double current)
{
    if (!std::isfinite(factor) || factor <= 0)
        return;
    const double base = rowHeight_ > 0 ? rowHeight_ : (current > 0 ? current : kMinRow);
    setRowHeight(qBound(kMinRow, base * factor, kMaxRow));
}

double TimelineController::zoomAtX(double factor, double viewX, double contentX, double viewWidth)
{
    if (!std::isfinite(factor) || factor <= 0)
        return contentX;
    const double tick = (contentX + viewX) / cellWidth_; // posição (em ticks) sob o dedo
    setCellWidth(cellWidth_ * factor);
    const double x = tick * cellWidth_ - viewX;
    return qBound(0.0, x, qMax(0.0, totalTicks() * cellWidth_ - viewWidth));
}

double TimelineController::doubleTapZoom(double viewX, double contentX, double viewWidth)
{
    if (cellWidth_ >= kMaxCellWidth * 0.99) { // já no máximo: ver tudo
        fitAll(viewWidth);
        return 0;
    }
    return zoomAtX(2.0, viewX, contentX, viewWidth);
}

int TimelineController::scrubIndex(int startIndex, double dx, double pixelsPerFrame) const
{
    const int count = doc()->frameCount();
    if (count <= 0)
        return 0;
    const double step = pixelsPerFrame > 1 ? pixelsPerFrame : 1;
    const int delta = int(std::trunc(dx / step)); // arrastar para a direita avança, como virar a página
    return qBound(0, startIndex + delta, count - 1);
}

QString TimelineController::currentLayerName() const
{
    const AnimationDocument* d = doc();
    return d->layerCount() ? d->layerAt(d->currentLayerIndex()).name : QString();
}

void TimelineController::playFromStart()
{
    editor_->rewind();
    editor_->play();
}

} // namespace flippad
