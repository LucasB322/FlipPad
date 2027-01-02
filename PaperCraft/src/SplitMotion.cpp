#include "SplitMotion.h"

#include <QSignalBlocker>

#include <algorithm>
#include <cmath>

namespace flippad::papercraft {

SplitMotion::SplitMotion(QObject* parent) : QObject(parent)
{
    glide_.setEasingCurve(QEasingCurve::OutCubic);
    connect(&glide_, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) { setValue(v.toReal()); });
    connect(&glide_, &QVariantAnimation::finished, this, [this] { setValue(target_); });
    connect(&glide_, &QVariantAnimation::stateChanged, this, &SplitMotion::glidingChanged);
}

void SplitMotion::componentComplete()
{
    ready_ = true;
    follow();
}

void SplitMotion::setStage(StageController* stage)
{
    if (stage == stage_)
        return;
    if (stage_)
        stage_->disconnect(this);
    stage_ = stage;
    if (stage_)
        connect(stage_, &StageController::layoutChanged, this, &SplitMotion::follow);
    emit stageChanged();
    follow();
}

void SplitMotion::setAnimated(bool animated)
{
    if (animated == animated_)
        return;
    animated_ = animated;
    if (!animated_ && isGliding()) {
        glide_.stop();
        setValue(target_);
    }
    emit animatedChanged();
}

void SplitMotion::setDuration(int ms)
{
    ms = std::clamp(ms, 0, 2000);
    if (ms == duration_)
        return;
    duration_ = ms;
    emit animatedChanged();
}

// O StageController mudou (tudo de uma vez: alturas, arrasto, recolhida, tela cheia).
void SplitMotion::follow()
{
    if (!stage_ || !ready_)
        return;
    followHeights();
    if (stage_ && stage_->isFullscreen() != fullscreen_) {
        fullscreen_ = !fullscreen_;
        emit fullscreenChanged();
    }
}

void SplitMotion::followHeights()
{
    const qreal target = stage_->stageHeight(), below = stage_->timelineHeight(), usable = target + below;
    const bool resized = !qFuzzyCompare(usable + 1, usable_ + 1); // a janela (ou a tela cheia) mudou de tamanho
    const bool moved = !qFuzzyCompare(target + 1, target_ + 1);
    usable_ = usable;
    target_ = target;
    if (below > 1 && !(stage_->isDraggingDivider() && stage_->isTimelineCollapsed()))
        drawer_ = below; // puxando a aba de volta, o caderno sai inteiro (não nasce espremido)
    drawer_ = std::min(drawer_, usable_);
    if (resized || stage_->isDraggingDivider() || !animated_ || duration_ <= 0) {
        glide_.stop();
        value_ = target; // sem animação: na hora
        emit valueChanged();
        return;
    }
    if (moved) { // de onde estiver (mesmo no meio de outro deslize) até o lugar novo
        {
            const QSignalBlocker quiet(&glide_); // trocar os extremos não pode mexer na divisa (ver PanelMotion::run)
            glide_.stop();
            glide_.setStartValue(value_);
            glide_.setEndValue(target);
            glide_.setDuration(duration_);
        }
        glide_.start();
    }
    emit valueChanged(); // a altura do caderno pode ter mudado
}

void SplitMotion::setValue(qreal v)
{
    if (qFuzzyCompare(v + 1, value_ + 1))
        return;
    value_ = v;
    emit valueChanged();
}

} // namespace flippad::papercraft
