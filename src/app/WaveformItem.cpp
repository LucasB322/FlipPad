#include "app/WaveformItem.h"

#include <algorithm>
#include <cmath>

#include <QPainter>

#include "domain/AudioTrack.h"

namespace flippad {

WaveformItem::WaveformItem(QQuickItem* parent)
    : QQuickPaintedItem(parent)
{
    connect(this, &WaveformItem::changed, this, [this] { update(); });
}

void WaveformItem::set(double& field, double v)
{
    if (!std::isfinite(v) || v == field)
        return;
    field = v;
    emit changed();
}

void WaveformItem::setPeaks(const QByteArray& p)
{
    if (p == peaks_)
        return;
    peaks_ = p;
    maxPeak_ = 1;
    for (char c : peaks_)
        maxPeak_ = std::max(maxPeak_, int(uchar(c)));
    emit changed();
}

void WaveformItem::setMode(const QString& m)
{
    if (m == mode_)
        return;
    mode_ = m;
    emit changed();
}

void WaveformItem::setDuration(double v) { set(duration_, v); }
void WaveformItem::setTrimStart(double v) { set(trimStart_, v); }
void WaveformItem::setTrimEnd(double v) { set(trimEnd_, v); }
void WaveformItem::setStartTime(double v) { set(startTime_, v); }
void WaveformItem::setPixelsPerSecond(double v) { set(pps_, std::max(1e-3, v)); }
void WaveformItem::setViewX(double v) { set(viewX_, v); }
void WaveformItem::setVolume(double v) { set(volume_, v); }

void WaveformItem::setColor(const QColor& c)
{
    if (c == color_)
        return;
    color_ = c;
    emit changed();
}

double WaveformItem::amplitudeAt(double seconds) const
{
    const qint64 i = qint64(std::floor(seconds * 1e6 / double(AudioTrack::kPeakIntervalUs)));
    if (i < 0 || i >= peaks_.size())
        return 0.0;
    return uchar(peaks_[i]) / 255.0;
}

void WaveformItem::paint(QPainter* p)
{
    const double w = width(), h = height();
    if (w <= 0 || h <= 0 || peaks_.isEmpty())
        return;
    const double mid = h / 2.0;
    const double gain = std::clamp(volume_, 0.0, 2.0);
    QColor dim = color_;
    dim.setAlphaF(0.28);
    const bool file = mode_ == QLatin1String("file");
    if (file) { // trecho aproveitado
        QColor band = color_;
        band.setAlphaF(0.10);
        const double x0 = duration_ > 0 ? trimStart_ / duration_ * w : 0, x1 = duration_ > 0 ? trimEnd_ / duration_ * w : w;
        p->fillRect(QRectF(x0, 0, x1 - x0, h), band);
    }
    for (int x = 0; x < int(std::ceil(w)); ++x) {
        double t; // segundos no ARQUIVO
        bool inside = true;
        if (file) {
            t = duration_ > 0 ? (x + 0.5) / w * duration_ : 0;
            inside = t >= trimStart_ && t <= trimEnd_;
        } else {
            const double anim = (x + viewX_) / pps_;
            t = trimStart_ + (anim - startTime_);
            if (anim < startTime_ || t > trimEnd_)
                continue;
        }
        const double a = std::min(1.0, amplitudeAt(t) * 255.0 / maxPeak_ * (inside ? gain : 1.0) * 0.9);
        const double half = std::max(0.5, a * (mid - 1));
        p->fillRect(QRectF(x, mid - half, 1, 2 * half), inside ? color_ : dim);
    }
}

} // namespace flippad
