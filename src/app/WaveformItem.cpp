#include "app/WaveformItem.h"

#include <algorithm>
#include <cmath>

#include <QPainter>
#include <QPainterPath>

#include "domain/Media.h"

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

void WaveformItem::setFadeIn(double v) { set(fadeIn_, std::max(0.0, v)); }
void WaveformItem::setFadeOut(double v) { set(fadeOut_, std::max(0.0, v)); }

void WaveformItem::setKeys(const QVariantList& k)
{
    if (k == keys_)
        return;
    keys_ = k;
    emit changed();
}

void WaveformItem::setShowEnvelope(bool v)
{
    if (v == showEnvelope_)
        return;
    showEnvelope_ = v;
    emit changed();
}

double WaveformItem::envelopeAt(double seconds) const
{
    // o mesmo cálculo da mistura (domínio: clipGainAt), com o clipe montado das propriedades
    AudioClip c;
    c.trimStartUs = 0;
    c.trimEndUs = qint64(std::llround(std::max(0.0, trimEnd_ - trimStart_) * 1e6));
    c.gain = float(std::clamp(volume_, 0.0, 2.0));
    c.fadeInUs = qint64(std::llround(fadeIn_ * 1e6));
    c.fadeOutUs = qint64(std::llround(fadeOut_ * 1e6));
    for (const QVariant& v : keys_) {
        const QVariantMap m = v.toMap();
        VolumeKey k;
        k.timeUs = qint64(std::llround(m.value(QStringLiteral("time")).toDouble() * 1e6));
        k.gain = float(m.value(QStringLiteral("gain")).toDouble());
        k.curve = volumeCurveFromName(m.value(QStringLiteral("curve")).toString()).value_or(VolumeCurve::Linear);
        c.keys.append(k);
    }
    const qint64 t = std::clamp<qint64>(qint64(std::llround(seconds * 1e6)), 0, std::max<qint64>(0, c.trimEndUs - 1));
    return clipGainAt(c, t);
}

void WaveformItem::setColor(const QColor& c)
{
    if (c == color_)
        return;
    color_ = c;
    emit changed();
}

double WaveformItem::amplitudeAt(double seconds) const
{
    const qint64 i = qint64(std::floor(seconds * 1e6 / double(MediaAsset::kPeakIntervalUs)));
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
    if (mode_ == QLatin1String("clip")) {
        const double length = std::max(1e-6, trimEnd_ - trimStart_);
        QColor fill = color_;
        fill.setAlphaF(0.85);
        for (int x = 0; x < int(std::ceil(w)); ++x) {
            const double rel = (x + 0.5) / w * length; // segundos dentro do clipe
            const double env = std::min(2.0, envelopeAt(rel));
            const double a = std::min(1.0, amplitudeAt(trimStart_ + rel) * 255.0 / maxPeak_ * 0.9) * std::min(1.0, env);
            const double half = std::max(0.5, a * (mid - 2));
            p->fillRect(QRectF(x, mid - half, 1, 2 * half), fill);
        }
        if (showEnvelope_) { // linha do envelope: 100% no topo, 200% acima (cortado), 0% embaixo
            QPainterPath path;
            const int steps = std::max(2, int(w / 3));
            for (int i = 0; i <= steps; ++i) {
                const double x = double(i) / steps * w;
                const double y = (h - 3) - std::min(1.0, envelopeAt(double(i) / steps * length) / 1.0) * (h - 6);
                if (i == 0)
                    path.moveTo(x, y);
                else
                    path.lineTo(x, y);
            }
            QPen pen(QColor(255, 159, 28)); // laranja da marca
            pen.setWidthF(2.0);
            p->setRenderHint(QPainter::Antialiasing, true);
            p->strokePath(path, pen);
        }
        return;
    }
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
