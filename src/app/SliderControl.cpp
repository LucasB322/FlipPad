#include "app/SliderControl.h"

#include "domain/Language.h"

#include <algorithm>
#include <cmath>

namespace flippad {

SliderControl::SliderControl(QString key, QString label, double from, double to, Scale scale, Format format, QObject* parent)
    : QObject(parent)
    , key_(std::move(key))
    , label_(std::move(label))
    , from_(from)
    , to_(to)
    , scale_(scale)
    , format_(format)
    , value_(from)
{
    connect(LanguageNotifier::instance(), &LanguageNotifier::changed, this, [this] {
        emit languageChanged();
        emit changed(); // o valor escrito também muda ("a cada 2 quadros", 0,5 / 0.5)
    });
}

QString SliderControl::label() const { return say(label_.toUtf8().constData()); }
QString SliderControl::group() const { return group_.isEmpty() ? QString() : say(group_.toUtf8().constData()); }

void SliderControl::setValue(double value)
{
    if (!std::isfinite(value))
        return;
    value = std::clamp(value, from_, to_);
    if (format_ == Format::Frames || format_ == Format::Integer)
        value = std::round(value); // quadros são inteiros
    if (value == value_)
        return;
    value_ = value;
    emit changed();
}

void SliderControl::userSet(double value)
{
    const double before = value_;
    setValue(value);
    if (value_ != before)
        emit edited(value_);
}

double SliderControl::position() const
{
    if (to_ <= from_)
        return 0;
    if (scale_ == Scale::Logarithmic && from_ > 0)
        return std::log(value_ / from_) / std::log(to_ / from_);
    return (value_ - from_) / (to_ - from_);
}

double SliderControl::valueAt(double position) const
{
    position = std::clamp(position, 0.0, 1.0);
    if (scale_ == Scale::Logarithmic && from_ > 0)
        return from_ * std::pow(to_ / from_, position);
    return from_ + (to_ - from_) * position;
}

QString SliderControl::text() const
{
    switch (format_) {
    case Format::Pixels:
        return value_ < 10 ? QStringLiteral("%1 px").arg(localNumber(value_, 1)) : QStringLiteral("%1 px").arg(std::lround(value_));
    case Format::Percent:
        return QStringLiteral("%1%").arg(std::lround(value_ * 100));
    case Format::Degrees:
        return QStringLiteral("%1°").arg(std::lround(value_));
    case Format::Frames: // a cada N quadros (0 = nunca muda)
        return std::lround(value_) <= 0 ? say("parada") : std::lround(value_) == 1 ? say("a cada quadro") : say("a cada %n quadros", int(std::lround(value_)));
    case Format::Integer:
        return QString::number(std::lround(value_));
    case Format::Signed:
        return QStringLiteral("%1%2%").arg(value_ > 0.005 ? QStringLiteral("+") : QString()).arg(std::lround(value_ * 100));
    default:
        return localNumber(value_, 2);
    }
}

void SliderControl::anchor()
{
    anchorPointer_ = lastPointer_;
    anchorPosition_ = position();
}

void SliderControl::press(double position)
{
    if (!std::isfinite(position))
        return;
    lastPointer_ = position;
    dragging_ = true;
    if (fine_)
        anchor(); // modo fino: tocar não pula; o valor anda a partir de onde está
    else
        userSet(valueAt(position)); // toque direto: vai para a posição tocada
    emit stateChanged();
}

void SliderControl::moveTo(double position)
{
    if (!dragging_ || !std::isfinite(position))
        return;
    lastPointer_ = position;
    if (fine_)
        userSet(valueAt(anchorPosition_ + (position - anchorPointer_) * kFineFactor));
    else
        userSet(valueAt(position));
}

void SliderControl::release()
{
    if (!dragging_)
        return;
    dragging_ = false;
    if (!fineLocked_)
        fine_ = false;
    emit stateChanged();
}

void SliderControl::beginFine()
{
    if (fine_)
        return;
    fine_ = true;
    anchor();
    emit stateChanged();
}

void SliderControl::toggleFineLock()
{
    fineLocked_ = !fineLocked_;
    fine_ = fineLocked_;
    anchor();
    emit stateChanged();
}

void SliderControl::step(int steps)
{
    if (steps == 0)
        return;
    if (scale_ == Scale::Logarithmic)
        userSet(value_ * std::pow(1.03, steps));
    else
        userSet(value_ + (to_ - from_) * 0.01 * steps);
}

} // namespace flippad
