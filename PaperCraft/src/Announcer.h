#pragma once
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>

class QWindow;

namespace flippad::papercraft {

// OS AVISOS FALADOS: diz ao leitor de tela o que acabou de acontecer ("Quadro 4 de 12", "Ferramenta: Borracha", "Camadas: aberta"),
// sem tirar o foco de onde ele está. O Qt só ganhou isto na versão 6.8; até ela, cada sistema recebe o aviso pelo caminho dele:
//   Windows   UiaRaiseNotificationEvent (Narrator e NVDA, Windows 10 1709 ou mais novo);
//   Android   View.announceForAccessibility (TalkBack);
//   iOS       UIAccessibilityAnnouncementNotification (VoiceOver);
//   Linux     o sinal Announcement do AT-SPI, no barramento de acessibilidade (Orca).
// Cada aviso espera um instante antes de sair. Se vierem vários do mesmo assunto (arrastar pela timeline), vale o último; de assuntos
// diferentes (desfazer muda a camada também), saem juntos, na ordem em que aconteceram.
// O último aviso fica em `last` mesmo sem leitor de tela: é o que a barra de consulta mostra e o que os testes conferem.
class Announcer : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString last READ last NOTIFY said)
public:
    explicit Announcer(QObject* parent = nullptr);
    static Announcer* instance();

    QString last() const { return last_; }
    void setEnabled(bool on) { enabled_ = on; }
    bool isEnabled() const { return enabled_; }

    Q_INVOKABLE void say(const QString& text, const QString& subject = {}); // com espera curta: um por assunto
    Q_INVOKABLE void sayNow(const QString& text);     // erros e confirmações: na hora
    Q_INVOKABLE void forget();                       // saiu da tela: o que ainda esperava para ser dito já não interessa

signals:
    void said(const QString& text); // foi (ou seria) falado: a voz do aplicativo e a barra de consulta ouvem aqui

private:
    void deliver();
    static void toReader(const QString& text);
    struct Notice { QString subject, text; };
    QTimer wait_;
    QList<Notice> next_;
    QString last_;
    bool enabled_ = true;
};

} // namespace flippad::papercraft
