#pragma once
#include <QObject>
#include <QString>

namespace flippad {

// Lógica de um controle deslizante (tamanho, opacidade, ajustes do pincel), separada do desenho do QML para ser testada:
//   - toque direto: `press(posição)` leva o valor para onde o dedo/caneta/mouse tocou;
//   - arraste contínuo: `moveTo(posição)` enquanto pressionado;
//   - ajuste fino (interação secundária): `beginFine()` (toque longo) ou `toggleFineLock()` (botão direito) — a partir daí
//     o arraste anda 1/10 da distância, a partir do valor atual (sem pular);
//   - passos: `step(n)` (roda do mouse, teclas, botões ±).
// Posição = 0..1 ao longo do controle. A escala pode ser logarítmica (tamanho: mais precisão nos pincéis finos).
class SliderControl : public QObject {
    Q_OBJECT
    Q_PROPERTY(double value READ value WRITE setValue NOTIFY changed)
    Q_PROPERTY(double position READ position NOTIFY changed)
    Q_PROPERTY(QString text READ text NOTIFY changed)
    Q_PROPERTY(QString label READ label NOTIFY languageChanged)
    Q_PROPERTY(QString key READ key CONSTANT)
    Q_PROPERTY(QString group READ group NOTIFY languageChanged) // Mega Update, Parte 2: título da seção na lista de ajustes
    Q_PROPERTY(bool dragging READ isDragging NOTIFY stateChanged)
    Q_PROPERTY(bool fine READ isFine NOTIFY stateChanged)
    Q_PROPERTY(bool fineLocked READ isFineLocked NOTIFY stateChanged)
public:
    enum class Scale { Linear, Logarithmic };
    enum class Format { Pixels, Percent, Degrees, Plain, Frames, Signed, Integer };
    static constexpr double kFineFactor = 0.1;

    // `label` (e o grupo) são o texto em português, marcado com SAY_NOOP: quem pergunta recebe no idioma ligado.
    SliderControl(QString key, QString label, double from, double to, Scale scale, Format format, QObject* parent = nullptr);

    double value() const { return value_; }
    void setValue(double value); // programático: não emite `edited`
    double position() const;
    QString text() const;
    QString label() const;
    QString key() const { return key_; }
    QString group() const;
    void setGroup(const QString& group) { group_ = group; }
    bool isDragging() const { return dragging_; }
    bool isFine() const { return fine_; }
    bool isFineLocked() const { return fineLocked_; }
    double from() const { return from_; }
    double to() const { return to_; }

    Q_INVOKABLE void press(double position);
    Q_INVOKABLE void moveTo(double position);
    Q_INVOKABLE void release();
    Q_INVOKABLE void beginFine();
    Q_INVOKABLE void toggleFineLock();
    Q_INVOKABLE void step(int steps);

signals:
    void changed();
    void stateChanged();
    void languageChanged();
    void edited(double value); // mudança feita pelo usuário

private:
    double valueAt(double position) const;
    void userSet(double value);
    void anchor();

    QString key_, label_, group_;
    double from_, to_;
    Scale scale_;
    Format format_;
    double value_;
    bool dragging_ = false, fine_ = false, fineLocked_ = false;
    double lastPointer_ = 0, anchorPointer_ = 0, anchorPosition_ = 0;
};

} // namespace flippad
