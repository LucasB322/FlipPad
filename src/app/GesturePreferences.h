#pragma once
#include <memory>
#include <functional>

#include <QObject>
#include <QSettings>
#include <QStringList>

#include "app/SliderControl.h"
#include "stage/CanvasGestures.h"

namespace flippad {

class StageViewport;

// Preferências dos gestos (V.3 fase 6), expostas ao QML como `gestures`: liga/desliga cada gesto, escolhe o gesto de
// desfazer e de refazer, sensibilidades (zoom, rotação, zoom da timeline, folhear) e acessibilidade (reduzir animações).
// Gravadas no .ini da interface (grupo "gestos"); valores inválidos voltam ao padrão. Cada mudança chega na hora ao
// StageViewport (o canvas lê de lá).
class GesturePreferences : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool twoFingerPan READ twoFingerPan WRITE setTwoFingerPan NOTIFY changed)
    Q_PROPERTY(bool pinchZoom READ pinchZoom WRITE setPinchZoom NOTIFY changed)
    Q_PROPERTY(bool rotate READ rotate WRITE setRotate NOTIFY changed)
    Q_PROPERTY(bool quickFit READ quickFit WRITE setQuickFit NOTIFY changed)
    Q_PROPERTY(bool fingerDraws READ fingerDraws WRITE setFingerDraws NOTIFY changed)
    Q_PROPERTY(bool palmRejection READ palmRejection WRITE setPalmRejection NOTIFY changed)
    Q_PROPERTY(bool rotateSnap READ rotateSnap WRITE setRotateSnap NOTIFY changed)
    Q_PROPERTY(bool followPlayhead READ followPlayhead WRITE setFollowPlayhead NOTIFY changed)
    Q_PROPERTY(bool reduceMotion READ reduceMotion WRITE setReduceMotion NOTIFY changed)
    Q_PROPERTY(QString undoGesture READ undoGesture WRITE setUndoGesture NOTIFY changed)
    Q_PROPERTY(QString redoGesture READ redoGesture WRITE setRedoGesture NOTIFY changed)
    Q_PROPERTY(QStringList tapGestures READ tapGestures CONSTANT)
    Q_PROPERTY(QStringList tapGestureLabels READ tapGestureLabels NOTIFY languageChanged)
    Q_PROPERTY(double timelineZoom READ timelineZoom NOTIFY changed)   // sensibilidade (expoente) do zoom temporal
    Q_PROPERTY(double flipPixels READ flipPixels NOTIFY changed)      // pixels de arraste por quadro na tira de folhear
    Q_PROPERTY(flippad::SliderControl* zoomSensitivityControl READ zoomSensitivityControl CONSTANT)
    Q_PROPERTY(flippad::SliderControl* rotateThresholdControl READ rotateThresholdControl CONSTANT)
    Q_PROPERTY(flippad::SliderControl* timelineZoomControl READ timelineZoomControl CONSTANT)
    Q_PROPERTY(flippad::SliderControl* flipSensitivityControl READ flipSensitivityControl CONSTANT)
public:
    static constexpr double kFlipBasePixels = 28.0; // com sensibilidade 1

    // `viewport` recebe as preferências; `iniPath` vazio = .ini padrão da interface.
    GesturePreferences(StageViewport* viewport, const QString& iniPath = QString(), QObject* parent = nullptr);
    ~GesturePreferences() override;

    const GestureSettings& settings() const { return s_; }
    bool twoFingerPan() const { return s_.twoFingerPan; }
    void setTwoFingerPan(bool v) { update([v](GestureSettings& s) { s.twoFingerPan = v; }); }
    bool pinchZoom() const { return s_.pinchZoom; }
    void setPinchZoom(bool v) { update([v](GestureSettings& s) { s.pinchZoom = v; }); }
    bool rotate() const { return s_.rotate; }
    void setRotate(bool v) { update([v](GestureSettings& s) { s.rotate = v; }); }
    bool quickFit() const { return s_.quickFit; }
    void setQuickFit(bool v) { update([v](GestureSettings& s) { s.quickFit = v; }); }
    bool fingerDraws() const { return s_.fingerDraws; }
    void setFingerDraws(bool v) { update([v](GestureSettings& s) { s.fingerDraws = v; }); }
    bool palmRejection() const { return s_.palmRejection; }
    void setPalmRejection(bool v) { update([v](GestureSettings& s) { s.palmRejection = v; }); }
    bool rotateSnap() const { return s_.rotateSnap; }
    void setRotateSnap(bool v) { update([v](GestureSettings& s) { s.rotateSnap = v; }); }
    bool followPlayhead() const { return s_.followPlayhead; }
    void setFollowPlayhead(bool v) { update([v](GestureSettings& s) { s.followPlayhead = v; }); }
    bool reduceMotion() const { return s_.reduceMotion; }
    void setReduceMotion(bool v) { update([v](GestureSettings& s) { s.reduceMotion = v; }); }
    QString undoGesture() const { return s_.undoGesture; }
    void setUndoGesture(const QString& g); // o mesmo gesto não serve para os dois: troca com o de refazer
    QString redoGesture() const { return s_.redoGesture; }
    void setRedoGesture(const QString& g);
    QStringList tapGestures() const { return GestureSettings::tapGestures(); }
    QStringList tapGestureLabels() const;
    double timelineZoom() const { return s_.timelineZoomSensitivity; }
    double flipPixels() const { return kFlipBasePixels / s_.flipSensitivity; }
    SliderControl* zoomSensitivityControl() const { return zoom_.get(); }
    SliderControl* rotateThresholdControl() const { return rotate_.get(); }
    SliderControl* timelineZoomControl() const { return timeline_.get(); }
    SliderControl* flipSensitivityControl() const { return flip_.get(); }

    Q_INVOKABLE void resetDefaults();

signals:
    void languageChanged(); // os textos das propriedades foram traduzidos de novo
    void changed();

private:
    void update(const std::function<void(GestureSettings&)>& edit);
    void load();
    void save();
    void syncControls();

    StageViewport* viewport_;
    std::unique_ptr<QSettings> settings_;
    GestureSettings s_;
    std::unique_ptr<SliderControl> zoom_, rotate_, timeline_, flip_;
};

} // namespace flippad
