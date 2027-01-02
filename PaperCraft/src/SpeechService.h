#pragma once
#include <QObject>
#include <QString>
#include <QStringList>

#include <memory>

class QTextToSpeech;

namespace flippad::papercraft {

// A VOZ do próprio aplicativo: lê o tutorial em voz alta e, se a pessoa pedir, os avisos do editor. Usa a voz do sistema (Qt
// TextToSpeech), no idioma escolhido. É opcional em tudo: se o Qt foi compilado sem o módulo, ou se o aparelho não tem voz para o
// idioma, `available` é falso e as telas não oferecem o botão. O motor só é criado quando alguém pergunta.
class SpeechService : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed) // há voz neste aparelho para o idioma atual
    Q_PROPERTY(bool speaking READ speaking NOTIFY changed)
public:
    explicit SpeechService(QObject* parent = nullptr);
    ~SpeechService() override;
    bool available();
    bool speaking() const;
    Q_INVOKABLE void say(const QString& text); // interrompe o que estiver sendo lido
    Q_INVOKABLE void stop();

signals:
    void changed();

private:
    bool ready();
    void pickVoice();
    std::unique_ptr<QTextToSpeech> engine_;
    bool tried_ = false, voice_ = false;
};

} // namespace flippad::papercraft
