#include "app/WorkspaceLayout.h"

#include <QSettings>
#include <QVariantMap>

#include <algorithm>
#include <cmath>

#include "app/StageController.h"
#include "app/UiPreferences.h"
#include "domain/Language.h"

namespace flippad {

namespace {
constexpr double kAnimationDivider = 0.42; // modo animação: a timeline com mais da metade da altura
qreal clampTo(qreal v, qreal lo, qreal hi) { return hi < lo ? lo : std::clamp(v, lo, hi); }
} // namespace

const QStringList& WorkspaceLayout::modes()
{
    static const QStringList all = {QStringLiteral("completo"), QStringLiteral("desenho"), QStringLiteral("animacao"),
                                    QStringLiteral("limpa")};
    return all;
}

WorkspaceLayout::WorkspaceLayout(QSettings* settings, StageController* stage, QObject* parent)
    : QObject(parent), settings_(settings), stage_(stage)
{
    if (settings_) {
        const QString saved = settings_->value(QStringLiteral("atelie/modo")).toString();
        if (modes().contains(saved) && saved != QLatin1String("limpa"))
            mode_ = saved;
        for (const QString& id : settings_->value(QStringLiteral("atelie/fixadas")).toStringList())
            pinned_.insert(id, true);
        toolsFloating_ = settings_->value(QStringLiteral("atelie/ferramentasSoltas"), false).toBool();
        brushFloating_ = settings_->value(QStringLiteral("atelie/pincelSolto"), false).toBool();
    }
    if (stage_) {
        applyModeTimeline(mode_);
        // a tela cheia também liga e desliga por fora (botão do modo Flipbook, Esc): o modo "limpa" acompanha
        bool wasFullscreen = stage_->isFullscreen();
        connect(stage_, &StageController::layoutChanged, this, [this, wasFullscreen]() mutable {
            if (stage_->isFullscreen() != wasFullscreen) {
                wasFullscreen = stage_->isFullscreen();
                emit modeChanged();
            }
        });
    }
}

QString WorkspaceLayout::mode() const
{
    return stage_ && stage_->isFullscreen() ? QStringLiteral("limpa") : mode_;
}

QString WorkspaceLayout::modeLabel(const QString& mode) const
{
    if (mode == QLatin1String("desenho"))
        return say("Desenho");
    if (mode == QLatin1String("animacao"))
        return say("Animação");
    if (mode == QLatin1String("limpa"))
        return say("Tela limpa");
    return say("Completo");
}

void WorkspaceLayout::setMode(const QString& wanted)
{
    if (!modes().contains(wanted) || wanted == mode())
        return;
    if (wanted == QLatin1String("limpa")) { // a tela limpa é a tela cheia do Stage; o modo de antes fica guardado
        if (stage_)
            stage_->setFullscreen(true);
        emit modeChanged();
        return;
    }
    if (stage_ && !stage_->isFullscreen())
        saveModeTimeline(mode_);
    if (stage_)
        stage_->setFullscreen(false);
    mode_ = wanted;
    applyModeTimeline(mode_);
    if (settings_)
        settings_->setValue(QStringLiteral("atelie/modo"), mode_);
    emit modeChanged();
}

void WorkspaceLayout::saveModeTimeline(const QString& mode)
{
    if (!settings_ || !stage_)
        return;
    settings_->setValue(QStringLiteral("atelie/modos/%1/divisor").arg(mode), stage_->dividerRatio());
    settings_->setValue(QStringLiteral("atelie/modos/%1/recolhida").arg(mode), stage_->isTimelineCollapsed());
}

void WorkspaceLayout::applyModeTimeline(const QString& mode)
{
    if (!stage_)
        return;
    const QString base = QStringLiteral("atelie/modos/%1/").arg(mode);
    if (settings_ && settings_->contains(base + QStringLiteral("recolhida"))) { // o modo volta como foi deixado
        stage_->setDividerRatio(settings_->value(base + QStringLiteral("divisor"), stage_->dividerRatio()).toDouble(), false);
        stage_->setTimelineCollapsed(settings_->value(base + QStringLiteral("recolhida")).toBool());
        return;
    }
    if (mode == QLatin1String("desenho")) {
        stage_->setTimelineCollapsed(true); // o Stage ganha a altura toda; a timeline fica na aba
    } else if (mode == QLatin1String("animacao")) {
        stage_->setDividerRatio(kAnimationDivider, false);
        stage_->setTimelineCollapsed(false);
    } else {
        stage_->setTimelineCollapsed(false);
    }
}

// ------------------------------------------------------------------------------------------- geometria
QString WorkspaceLayout::key(const QString& id, const char* field) const
{
    return QStringLiteral("atelie/janelas/%1/%2").arg(id, QLatin1String(field));
}

bool WorkspaceLayout::hasStored(const QString& id) const
{
    return settings_ && settings_->contains(key(id, "w"));
}

QRectF WorkspaceLayout::place(const QString& id, const QRectF& home, qreal areaW, qreal areaH, qreal minW, qreal minH,
                              qreal top) const
{
    const qreal freeH = std::max<qreal>(1, areaH - top);
    qreal w = home.width(), h = home.height();
    const bool stored = hasStored(id);
    if (stored) {
        w = settings_->value(key(id, "w"), w).toDouble();
        h = settings_->value(key(id, "h"), h).toDouble();
    }
    w = clampTo(w, std::min(minW, areaW), areaW);
    h = clampTo(h, std::min(minH, freeH), freeH);
    if (stored) { // frações do espaço que sobra: a janela fica do mesmo lado em qualquer tamanho de tela
        const qreal xf = std::clamp(settings_->value(key(id, "xf"), 0.0).toDouble(), 0.0, 1.0);
        const qreal yf = std::clamp(settings_->value(key(id, "yf"), 0.0).toDouble(), 0.0, 1.0);
        return QRectF(std::round(xf * (areaW - w)), std::round(top + yf * (freeH - h)), w, h);
    }
    return QRectF(clampTo(home.x(), 0, areaW - w), clampTo(home.y(), top, areaH - h), w, h);
}

QRectF WorkspaceLayout::moved(const QRectF& start, qreal dx, qreal dy, qreal areaW, qreal areaH, qreal top) const
{
    const qreal w = std::min(start.width(), areaW), h = std::min(start.height(), std::max<qreal>(1, areaH - top));
    return QRectF(clampTo(start.x() + dx, 0, areaW - w), clampTo(start.y() + dy, top, areaH - h), w, h);
}

QRectF WorkspaceLayout::resized(const QRectF& start, qreal dw, qreal dh, qreal areaW, qreal areaH, qreal minW, qreal minH,
                                qreal top) const
{
    const qreal x = clampTo(start.x(), 0, areaW - std::min(minW, areaW));
    const qreal y = clampTo(start.y(), top, areaH - std::min(minH, areaH - top));
    const qreal w = clampTo(start.width() + dw, std::min(minW, areaW - x), areaW - x);
    const qreal h = clampTo(start.height() + dh, std::min(minH, areaH - y), areaH - y);
    return QRectF(x, y, w, h);
}

void WorkspaceLayout::store(const QString& id, const QRectF& rect, qreal areaW, qreal areaH, qreal top)
{
    if (!settings_ || id.isEmpty() || !rect.isValid())
        return;
    const qreal freeW = areaW - rect.width(), freeH = areaH - top - rect.height();
    settings_->setValue(key(id, "xf"), freeW > 0.5 ? std::clamp(rect.x() / freeW, 0.0, 1.0) : 0.0);
    settings_->setValue(key(id, "yf"), freeH > 0.5 ? std::clamp((rect.y() - top) / freeH, 0.0, 1.0) : 0.0);
    settings_->setValue(key(id, "w"), rect.width());
    settings_->setValue(key(id, "h"), rect.height());
}

int WorkspaceLayout::raise(const QString& id)
{
    if (id.isEmpty() || (stackTop_ > 0 && stack_.value(id) == stackTop_))
        return stack_.value(id); // já está na frente
    if (stackTop_ >= kStackLimit) { // renumera a pilha (1..n, na mesma ordem): o z das janelas fica sempre pequeno
        QList<QPair<int, QString>> order;
        for (auto it = stack_.cbegin(); it != stack_.cend(); ++it)
            order.append({it.value(), it.key()});
        std::sort(order.begin(), order.end());
        stackTop_ = 0;
        for (const auto& [rank, key] : std::as_const(order))
            stack_.insert(key, ++stackTop_);
    }
    stack_.insert(id, ++stackTop_);
    touch();
    return stackTop_;
}

// ------------------------------------------------------------------------------------------- abas, fixar, soltar
void WorkspaceLayout::setMinimized(const QString& id, bool minimized, const QString& title, const QString& icon,
                                   const QColor& color)
{
    if (id.isEmpty() || minimized == isMinimized(id))
        return;
    if (minimized) {
        minimized_.insert(id, {title, icon, color.isValid() ? color : QColor(0xFF, 0xF4, 0xC9)});
        minimizedOrder_.append(id);
    } else {
        minimized_.remove(id);
        minimizedOrder_.removeAll(id);
    }
    touch();
}

void WorkspaceLayout::retitle(const QString& id, const QString& title)
{
    const auto it = minimized_.find(id);
    if (it == minimized_.end() || it->title == title)
        return;
    it->title = title;
    touch();
}

void WorkspaceLayout::restoreAll()
{
    if (minimized_.isEmpty())
        return;
    minimized_.clear();
    minimizedOrder_.clear();
    touch();
}

void WorkspaceLayout::setPinned(const QString& id, bool pinned)
{
    if (id.isEmpty() || pinned == isPinned(id))
        return;
    if (pinned)
        pinned_.insert(id, true);
    else
        pinned_.remove(id);
    if (settings_)
        settings_->setValue(QStringLiteral("atelie/fixadas"), QStringList(pinned_.keys()));
    touch();
}

void WorkspaceLayout::setToolsFloating(bool floating)
{
    if (floating == toolsFloating_)
        return;
    toolsFloating_ = floating;
    if (settings_)
        settings_->setValue(QStringLiteral("atelie/ferramentasSoltas"), floating);
    emit floatingChanged();
}

void WorkspaceLayout::setBrushFloating(bool floating)
{
    if (floating == brushFloating_)
        return;
    brushFloating_ = floating;
    if (settings_)
        settings_->setValue(QStringLiteral("atelie/pincelSolto"), floating);
    emit floatingChanged();
}

void WorkspaceLayout::resetLayout()
{
    if (settings_) {
        settings_->remove(QStringLiteral("atelie/janelas"));
        settings_->remove(QStringLiteral("atelie/modos"));
        settings_->remove(QStringLiteral("atelie/fixadas"));
    }
    minimized_.clear();
    minimizedOrder_.clear();
    pinned_.clear();
    stack_.clear();
    stackTop_ = 0;
    setToolsFloating(false);
    setBrushFloating(false);
    if (stage_) {
        stage_->setFullscreen(false);
        stage_->setDividerRatio(UiPreferences::kDefaultDivider);
        stage_->setTimelineCollapsed(false);
    }
    const bool modeMoved = mode_ != QLatin1String("completo");
    mode_ = QStringLiteral("completo");
    if (settings_)
        settings_->setValue(QStringLiteral("atelie/modo"), mode_);
    ++resetSerial_;
    touch();
    emit resetSerialChanged();
    if (modeMoved)
        emit modeChanged();
}

QVariantList WorkspaceLayout::tray() const
{
    QVariantList out;
    for (const QString& id : minimizedOrder_) {
        const TrayEntry& e = minimized_[id];
        out.append(QVariantMap{{QStringLiteral("id"), id},
                               {QStringLiteral("title"), e.title},
                               {QStringLiteral("icon"), e.icon},
                               {QStringLiteral("color"), e.color}});
    }
    return out;
}

void WorkspaceLayout::touch()
{
    ++revision_;
    emit revisionChanged();
}

} // namespace flippad
