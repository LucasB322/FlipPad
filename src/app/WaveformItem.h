#pragma once
#include <QByteArray>
#include <QColor>
#include <QQuickPaintedItem>
#include <QVariantList>

#include "rendering/PaintDensity.h"

namespace flippad {

// Forma de onda simplificada da faixa de áudio (V.3 fase 7). Três jeitos de mostrar:
//   - "timeline": alinhada com os quadros (x = tempo da animação x pixelsPerSecond - viewX); só o trecho aproveitado,
//     a partir de `startTime`;
//   - "file": o arquivo inteiro na largura do item, com o trecho aproveitado destacado (o resto esmaecido);
//   - "clip" (Mega Update): o trecho [trimStart, trimEnd] na largura do item, na altura que o ENVELOPE dá (ganho do
//     clipe, keyframes e fades), com a linha do envelope por cima. A forma de onda vem do arquivo, guardada no projeto:
//     acompanhar o zoom é só redesenhar.
class WaveformItem : public DensePaintedItem {
    Q_OBJECT
    Q_PROPERTY(QByteArray peaks READ peaks WRITE setPeaks NOTIFY changed)
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY changed)
    Q_PROPERTY(double duration READ duration WRITE setDuration NOTIFY changed)       // s (arquivo)
    Q_PROPERTY(double trimStart READ trimStart WRITE setTrimStart NOTIFY changed)    // s
    Q_PROPERTY(double trimEnd READ trimEnd WRITE setTrimEnd NOTIFY changed)          // s
    Q_PROPERTY(double startTime READ startTime WRITE setStartTime NOTIFY changed)    // s na animação
    Q_PROPERTY(double pixelsPerSecond READ pixelsPerSecond WRITE setPixelsPerSecond NOTIFY changed)
    Q_PROPERTY(double viewX READ viewX WRITE setViewX NOTIFY changed)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY changed)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY changed)
    // modo "clip": o envelope (ganho 0..2, fades em s, keyframes [{time, gain, curve}] em s relativos ao clipe)
    Q_PROPERTY(double fadeIn READ fadeIn WRITE setFadeIn NOTIFY changed)
    Q_PROPERTY(double fadeOut READ fadeOut WRITE setFadeOut NOTIFY changed)
    Q_PROPERTY(QVariantList keys READ keys WRITE setKeys NOTIFY changed)
    Q_PROPERTY(bool showEnvelope READ showEnvelope WRITE setShowEnvelope NOTIFY changed)
public:
    explicit WaveformItem(QQuickItem* parent = nullptr);
    void paint(QPainter* painter) override;

    QByteArray peaks() const { return peaks_; }
    void setPeaks(const QByteArray& p);
    QString mode() const { return mode_; }
    void setMode(const QString& m);
    double duration() const { return duration_; }
    void setDuration(double v);
    double trimStart() const { return trimStart_; }
    void setTrimStart(double v);
    double trimEnd() const { return trimEnd_; }
    void setTrimEnd(double v);
    double startTime() const { return startTime_; }
    void setStartTime(double v);
    double pixelsPerSecond() const { return pps_; }
    void setPixelsPerSecond(double v);
    double viewX() const { return viewX_; }
    void setViewX(double v);
    double volume() const { return volume_; }
    void setVolume(double v);
    QColor color() const { return color_; }
    void setColor(const QColor& c);
    double fadeIn() const { return fadeIn_; }
    void setFadeIn(double v);
    double fadeOut() const { return fadeOut_; }
    void setFadeOut(double v);
    QVariantList keys() const { return keys_; }
    void setKeys(const QVariantList& k);
    bool showEnvelope() const { return showEnvelope_; }
    void setShowEnvelope(bool v);
    // ganho do envelope (0..2) no instante `seconds` do CLIPE (modo "clip"; testes)
    Q_INVOKABLE double envelopeAt(double seconds) const;
    // amplitude 0..1 no instante `seconds` do ARQUIVO (testes e acessibilidade)
    Q_INVOKABLE double amplitudeAt(double seconds) const;

signals:
    void changed();

private:
    void set(double& field, double v);
    QByteArray peaks_;
    int maxPeak_ = 1; // a forma de onda é desenhada relativa ao pico do arquivo (um áudio baixo continua visível)
    QString mode_ = QStringLiteral("timeline");
    double duration_ = 0, trimStart_ = 0, trimEnd_ = 0, startTime_ = 0, pps_ = 100, viewX_ = 0, volume_ = 1;
    double fadeIn_ = 0, fadeOut_ = 0;
    QVariantList keys_;
    bool showEnvelope_ = true;
    QColor color_ = QColor(43, 108, 176);
};

} // namespace flippad
