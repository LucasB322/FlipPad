#include "SpeechService.h"

#include "domain/Language.h"

#ifdef PAPERCRAFT_HAS_SPEECH
#include <QTextToSpeech>
#else
class QTextToSpeech {}; // sem o módulo: o ponteiro fica sempre vazio
#endif

namespace flippad::papercraft {

SpeechService::SpeechService(QObject* parent) : QObject(parent)
{
    onLanguageChange(this, [this] {
        stop();
        pickVoice();
        emit changed();
    });
}

SpeechService::~SpeechService() = default;

bool SpeechService::ready()
{
#ifdef PAPERCRAFT_HAS_SPEECH
    if (!tried_) {
        tried_ = true;
        if (!qEnvironmentVariableIsSet("FLIPPAD_SEM_VOZ") && !QTextToSpeech::availableEngines().isEmpty()) {
            engine_ = std::make_unique<QTextToSpeech>();
            connect(engine_.get(), &QTextToSpeech::stateChanged, this, [this] {
                pickVoice(); // no Android o motor fica pronto depois de criado
                emit changed();
            });
            pickVoice();
        }
    }
    return engine_ && voice_;
#else
    return false;
#endif
}

void SpeechService::pickVoice()
{
#ifdef PAPERCRAFT_HAS_SPEECH
    voice_ = false;
    if (!engine_ || engine_->state() == QTextToSpeech::Error)
        return;
    const QLocale wanted = appLocale();
    QLocale best;
    const QList<QLocale> all = engine_->availableLocales();
    for (const QLocale& l : all) {
        if (l.language() != wanted.language())
            continue;
        if (!voice_ || l.territory() == wanted.territory())
            best = l;
        voice_ = true;
    }
    if (voice_ && engine_->locale() != best)
        engine_->setLocale(best);
#endif
}

bool SpeechService::available() { return ready(); }

bool SpeechService::speaking() const
{
#ifdef PAPERCRAFT_HAS_SPEECH
    return engine_ && engine_->state() == QTextToSpeech::Speaking;
#else
    return false;
#endif
}

void SpeechService::say(const QString& text)
{
#ifdef PAPERCRAFT_HAS_SPEECH
    if (!ready() || text.trimmed().isEmpty())
        return;
    engine_->stop();
    engine_->say(text);
#else
    Q_UNUSED(text)
#endif
}

void SpeechService::stop()
{
#ifdef PAPERCRAFT_HAS_SPEECH
    if (engine_)
        engine_->stop();
#endif
}

} // namespace flippad::papercraft
