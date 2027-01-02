#pragma once
#include <QColor>
#include <QJSValue>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariant>

class QSettings;

namespace flippad::papercraft {

// AS PREFERÊNCIAS DE ACESSIBILIDADE (Configurações > Acessibilidade), gravadas no grupo "acessibilidade" do arquivo de
// preferências da interface. Aqui ficam os valores e o que eles mudam na pintura; quem usa cada um são as telas:
//   visão       tamanho da interface e dos textos, tema, contornos, texturas, nomes embaixo dos ícones;
//   leitores    avisos falados do que acontece no editor (Announcer) e a voz do próprio aplicativo (SpeechService);
//   mobilidade  alvos maiores e mais afastados, botões no lugar de arrastar, a barra de apoio, toques repetidos;
//   geral       ajuda "?" nas áreas, confirmação antes de excluir quadros e camadas.
// "Reduzir animações" é uma preferência que já existia (GesturePreferences) e continua lá: a tela mostra a mesma.
class AccessService : public QObject {
    Q_OBJECT
    // visão
    Q_PROPERTY(double uiScale READ uiScale WRITE setUiScale NOTIFY changed)       // 1 a 1.5: o que a pessoa pediu
    Q_PROPERTY(double scale READ scale WRITE setScale NOTIFY scaleChanged)        // o que coube na janela (a raiz das telas usa)
    Q_PROPERTY(double textScale READ textScale WRITE setTextScale NOTIFY changed) // 1 a 1.5, só as letras
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY changed)            // papel, claro, contraste, noite
    Q_PROPERTY(bool contrast READ contrast NOTIFY changed)                        // um dos temas de alto contraste
    Q_PROPERTY(bool dark READ dark NOTIFY changed)
    Q_PROPERTY(bool outlines READ outlines WRITE setOutlines NOTIFY changed)
    Q_PROPERTY(bool plain READ plain WRITE setPlain NOTIFY changed)
    Q_PROPERTY(bool strongOutlines READ strongOutlines NOTIFY changed)            // a escolha ou o que o tema pede
    Q_PROPERTY(bool flat READ flat NOTIFY changed)
    Q_PROPERTY(bool iconLabels READ iconLabels WRITE setIconLabels NOTIFY changed)
    // leitores de tela
    Q_PROPERTY(bool announce READ announce WRITE setAnnounce NOTIFY changed)
    Q_PROPERTY(bool speak READ speak WRITE setSpeak NOTIFY changed)
    // mobilidade
    Q_PROPERTY(bool bigTargets READ bigTargets WRITE setBigTargets NOTIFY changed)
    Q_PROPERTY(bool spacious READ spacious WRITE setSpacious NOTIFY changed)
    Q_PROPERTY(double gap READ gap NOTIFY changed)                                // quanto o espaço entre os controles cresce
    Q_PROPERTY(int touchMargin READ touchMargin NOTIFY changed)                   // px que a área de toque passa do botão
    Q_PROPERTY(double targetScale READ targetScale NOTIFY changed)                // quanto os botões crescem
    Q_PROPERTY(bool stepButtons READ stepButtons WRITE setStepButtons NOTIFY changed)
    Q_PROPERTY(bool assistBar READ assistBar WRITE setAssistBar NOTIFY changed)
    Q_PROPERTY(QString assistSide READ assistSide WRITE setAssistSide NOTIFY changed) // direita, esquerda, embaixo
    Q_PROPERTY(int repeatGuard READ repeatGuard WRITE setRepeatGuard NOTIFY changed)  // ms em que um segundo toque é ignorado
    // geral
    Q_PROPERTY(bool helpButtons READ helpButtons WRITE setHelpButtons NOTIFY changed)
    Q_PROPERTY(bool confirmDeletes READ confirmDeletes WRITE setConfirmDeletes NOTIFY changed)
    Q_PROPERTY(bool customized READ customized NOTIFY changed)                    // alguma escolha difere da de fábrica
    Q_PROPERTY(QString question READ question NOTIFY questionChanged)             // a pergunta à espera de resposta ("" = nenhuma)
    Q_PROPERTY(QString questionAction READ questionAction NOTIFY questionChanged) // o que diz o botão que confirma
    // o aparelho
    Q_PROPERTY(bool readerActive READ readerActive NOTIFY readerChanged)          // um leitor de tela está usando o aplicativo
public:
    explicit AccessService(QSettings* settings, QObject* parent = nullptr);

    double uiScale() const { return v_.uiScale; }
    void setUiScale(double s);
    double scale() const { return scale_; }
    void setScale(double s);
    double textScale() const { return v_.textScale; }
    void setTextScale(double s);
    QString theme() const { return v_.theme; }
    void setTheme(const QString& t);
    bool contrast() const { return v_.theme == QLatin1String("contraste") || v_.theme == QLatin1String("noite"); }
    bool dark() const { return v_.theme == QLatin1String("noite"); }
    bool outlines() const { return v_.outlines; }
    void setOutlines(bool on) { put(v_.outlines, on, "contornos"); }
    bool plain() const { return v_.plain; }
    void setPlain(bool on) { put(v_.plain, on, "semTexturas"); }
    bool strongOutlines() const { return v_.outlines || contrast(); }
    bool flat() const { return v_.plain || contrast(); }
    bool iconLabels() const { return v_.iconLabels; }
    void setIconLabels(bool on) { put(v_.iconLabels, on, "nomesNosIcones"); }
    bool announce() const { return v_.announce; }
    void setAnnounce(bool on) { put(v_.announce, on, "avisos"); }
    bool speak() const { return v_.speak; }
    void setSpeak(bool on) { put(v_.speak, on, "voz"); }
    bool bigTargets() const { return v_.bigTargets; }
    void setBigTargets(bool on) { put(v_.bigTargets, on, "alvosMaiores"); }
    bool spacious() const { return v_.spacious; }
    void setSpacious(bool on) { put(v_.spacious, on, "maisEspaco"); }
    double gap() const { return v_.spacious ? 1.7 : 1.0; }
    int touchMargin() const { return v_.bigTargets ? 8 : 0; }
    double targetScale() const { return v_.bigTargets ? 1.2 : 1.0; }
    bool stepButtons() const { return v_.stepButtons; }
    void setStepButtons(bool on) { put(v_.stepButtons, on, "botoesEmVezDeArrastar"); }
    bool assistBar() const { return v_.assistBar; }
    void setAssistBar(bool on) { put(v_.assistBar, on, "barraDeApoio"); }
    QString assistSide() const { return v_.assistSide; }
    void setAssistSide(const QString& side);
    int repeatGuard() const { return v_.repeatGuard; }
    void setRepeatGuard(int ms);
    bool helpButtons() const { return v_.helpButtons; }
    void setHelpButtons(bool on) { put(v_.helpButtons, on, "ajudaNasAreas"); }
    bool confirmDeletes() const { return v_.confirmDeletes; }
    void setConfirmDeletes(bool on) { put(v_.confirmDeletes, on, "confirmarExclusoes"); }
    bool customized() const { return !(v_ == Values{}); }
    bool readerActive() const { return reader_; }

    Q_INVOKABLE void restoreDefaults(); // tudo desta tela como veio de fábrica
    // Excluir quadros, camadas e desenhos: com "Confirmar antes de excluir" ligado, pergunta e só então chama `then`; sem ela,
    // chama na hora (como sempre foi: desfazer traz de volta). A pergunta aparece no editor (ConfirmCard.qml).
    Q_INVOKABLE void confirm(const QString& question, const QString& action, const QJSValue& then);
    // O que não tem desfazer (apagar um arquivo de som, um pincel): pergunta sempre.
    Q_INVOKABLE void ask(const QString& question, const QString& action, const QJSValue& then);
    Q_INVOKABLE void answer(bool yes);
    QString question() const { return question_; }
    // Uma cor de um dos temas, para a amostra na tela de escolha: "papel", "tinta", "destaque", "mesa", "aviso".
    Q_INVOKABLE static QColor sample(const QString& look, const QString& part);
    QString questionAction() const { return questionAction_; }

signals:
    void changed();
    void scaleChanged();
    void readerChanged();
    void questionChanged();

private:
    struct Values {
        double uiScale = 1, textScale = 1;
        QString theme = QStringLiteral("papel");
        bool outlines = false, plain = false, iconLabels = false;
        bool announce = true, speak = false;
        bool bigTargets = false, spacious = false, stepButtons = false, assistBar = false;
        QString assistSide = QStringLiteral("direita");
        int repeatGuard = 0;
        bool helpButtons = true, confirmDeletes = false;
        friend bool operator==(const Values&, const Values&) = default;
    };
    template <class T> void put(T& member, const T& value, const char* key)
    {
        if (member == value)
            return;
        member = value;
        store(key, QVariant(value));
        apply();
        emit changed();
    }
    void load();
    void store(const char* key, const QVariant& value);
    void apply(); // leva o que a pintura usa (contorno e texturas) às peças
    QSettings* settings_; // do AppShell (pode ser nulo em testes isolados)
    Values v_;
    double scale_ = 1;
    bool reader_ = false;
    QString question_, questionAction_;
    QJSValue then_;
};

} // namespace flippad::papercraft
