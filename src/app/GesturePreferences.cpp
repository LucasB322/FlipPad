#include "app/GesturePreferences.h"
#include <functional>

#include <algorithm>
#include <cmath>

#include "app/UiPreferences.h"
#include "domain/Language.h"
#include "stage/StageViewport.h"

namespace flippad {

namespace {
constexpr const char* kGroup = "gestos/";

double readRange(QSettings& s, const char* key, double fallback, double lo, double hi)
{
    bool ok = false;
    const double v = s.value(QLatin1String(kGroup) + QLatin1String(key)).toDouble(&ok);
    return ok && std::isfinite(v) && v >= lo && v <= hi ? v : fallback;
}

bool readFlag(QSettings& s, const char* key, bool fallback)
{
    const QVariant v = s.value(QLatin1String(kGroup) + QLatin1String(key));
    if (!v.isValid())
        return fallback;
    const QString t = v.toString().toLower();
    if (t == QLatin1String("true") || t == QLatin1String("1"))
        return true;
    if (t == QLatin1String("false") || t == QLatin1String("0"))
        return false;
    return fallback;
}
} // namespace

GesturePreferences::GesturePreferences(StageViewport* viewport, const QString& iniPath, QObject* parent)
    : QObject(parent)
    , viewport_(viewport)
    , settings_(std::make_unique<QSettings>(iniPath.isEmpty() ? UiPreferences::defaultPath() : iniPath, QSettings::IniFormat))
    , zoom_(std::make_unique<SliderControl>(QStringLiteral("zoomSensitivity"), SAY_NOOP("Sensibilidade do zoom"), 0.5, 2.0,
                                            SliderControl::Scale::Linear, SliderControl::Format::Percent))
    , rotate_(std::make_unique<SliderControl>(QStringLiteral("rotateThreshold"), SAY_NOOP("Girar só depois de"), 5.0, 45.0,
                                              SliderControl::Scale::Linear, SliderControl::Format::Degrees))
    , timeline_(std::make_unique<SliderControl>(QStringLiteral("timelineZoom"), SAY_NOOP("Zoom da timeline"), 0.5, 2.0,
                                                SliderControl::Scale::Linear, SliderControl::Format::Percent))
    , flip_(std::make_unique<SliderControl>(QStringLiteral("flipSensitivity"), SAY_NOOP("Folhear (quadros por arraste)"), 0.5, 3.0,
                                            SliderControl::Scale::Linear, SliderControl::Format::Percent))
{
    onLanguageChange(this, &GesturePreferences::languageChanged);
    load();
    connect(zoom_.get(), &SliderControl::edited, this, [this](double v) { update([v](GestureSettings& s) { s.zoomSensitivity = v; }); });
    connect(rotate_.get(), &SliderControl::edited, this, [this](double v) { update([v](GestureSettings& s) { s.rotateThreshold = v; }); });
    connect(timeline_.get(), &SliderControl::edited, this,
            [this](double v) { update([v](GestureSettings& s) { s.timelineZoomSensitivity = v; }); });
    connect(flip_.get(), &SliderControl::edited, this, [this](double v) { update([v](GestureSettings& s) { s.flipSensitivity = v; }); });
    syncControls();
    if (viewport_)
        viewport_->setGestureSettings(s_);
}

GesturePreferences::~GesturePreferences()
{
    settings_->sync();
}

QStringList GesturePreferences::tapGestureLabels() const
{
    return {tr("Nenhum"), tr("Toque com 2 dedos"), tr("Toque com 3 dedos"), tr("Toque duplo com 2 dedos")};
}

void GesturePreferences::load()
{
    QSettings& s = *settings_;
    const GestureSettings d;
    s_.twoFingerPan = readFlag(s, "pan", d.twoFingerPan);
    s_.pinchZoom = readFlag(s, "pinca", d.pinchZoom);
    s_.rotate = readFlag(s, "girar", d.rotate);
    s_.quickFit = readFlag(s, "ajusteRapido", d.quickFit);
    s_.fingerDraws = readFlag(s, "dedoDesenha", d.fingerDraws);
    s_.palmRejection = readFlag(s, "rejeitarPalma", d.palmRejection);
    s_.rotateSnap = readFlag(s, "encaixeGiro", d.rotateSnap);
    s_.followPlayhead = readFlag(s, "seguirPlayhead", d.followPlayhead);
    s_.reduceMotion = readFlag(s, "reduzirAnimacoes", d.reduceMotion);
    const QStringList taps = GestureSettings::tapGestures();
    const QString undo = s.value(QLatin1String(kGroup) + QLatin1String("desfazer"), d.undoGesture).toString();
    const QString redo = s.value(QLatin1String(kGroup) + QLatin1String("refazer"), d.redoGesture).toString();
    s_.undoGesture = taps.contains(undo) ? undo : d.undoGesture;
    s_.redoGesture = taps.contains(redo) ? redo : d.redoGesture;
    if (s_.undoGesture == s_.redoGesture && s_.undoGesture != QLatin1String("none")) { // arquivo editado à mão
        s_.undoGesture = d.undoGesture;
        s_.redoGesture = d.redoGesture;
    }
    s_.zoomSensitivity = readRange(s, "sensibilidadeZoom", d.zoomSensitivity, 0.5, 2.0);
    s_.rotateThreshold = readRange(s, "limiteGiro", d.rotateThreshold, 5.0, 45.0);
    s_.timelineZoomSensitivity = readRange(s, "zoomTimeline", d.timelineZoomSensitivity, 0.5, 2.0);
    s_.flipSensitivity = readRange(s, "folhear", d.flipSensitivity, 0.5, 3.0);
}

void GesturePreferences::save()
{
    QSettings& s = *settings_;
    const auto put = [&s](const char* key, const QVariant& v) { s.setValue(QLatin1String(kGroup) + QLatin1String(key), v); };
    put("pan", s_.twoFingerPan);
    put("pinca", s_.pinchZoom);
    put("girar", s_.rotate);
    put("ajusteRapido", s_.quickFit);
    put("dedoDesenha", s_.fingerDraws);
    put("rejeitarPalma", s_.palmRejection);
    put("encaixeGiro", s_.rotateSnap);
    put("seguirPlayhead", s_.followPlayhead);
    put("reduzirAnimacoes", s_.reduceMotion);
    put("desfazer", s_.undoGesture);
    put("refazer", s_.redoGesture);
    put("sensibilidadeZoom", s_.zoomSensitivity);
    put("limiteGiro", s_.rotateThreshold);
    put("zoomTimeline", s_.timelineZoomSensitivity);
    put("folhear", s_.flipSensitivity);
    s.sync();
}

void GesturePreferences::syncControls()
{
    zoom_->setValue(s_.zoomSensitivity);
    rotate_->setValue(s_.rotateThreshold);
    timeline_->setValue(s_.timelineZoomSensitivity);
    flip_->setValue(s_.flipSensitivity);
}

void GesturePreferences::update(const std::function<void(GestureSettings&)>& edit)
{
    GestureSettings next = s_;
    edit(next);
    if (next == s_)
        return;
    s_ = next;
    save();
    syncControls();
    if (viewport_)
        viewport_->setGestureSettings(s_);
    emit changed();
}

void GesturePreferences::setUndoGesture(const QString& g)
{
    if (!GestureSettings::tapGestures().contains(g))
        return;
    update([g](GestureSettings& s) {
        if (g != QLatin1String("none") && s.redoGesture == g)
            s.redoGesture = s.undoGesture; // troca: o mesmo gesto não pode fazer as duas coisas
        s.undoGesture = g;
    });
}

void GesturePreferences::setRedoGesture(const QString& g)
{
    if (!GestureSettings::tapGestures().contains(g))
        return;
    update([g](GestureSettings& s) {
        if (g != QLatin1String("none") && s.undoGesture == g)
            s.undoGesture = s.redoGesture;
        s.redoGesture = g;
    });
}

void GesturePreferences::resetDefaults()
{
    update([](GestureSettings& s) { s = GestureSettings{}; });
}

} // namespace flippad
