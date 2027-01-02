#include "Microphone.h"

#include <optional>
#include <utility>

#include <QCoreApplication>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#endif

namespace flippad::papercraft {

namespace {

class QuietMicrophone : public AudioInput {
public:
    QuietMicrophone(std::unique_ptr<AudioInput> real, std::function<bool()> exists)
        : real_(std::move(real)), exists_(std::move(exists))
    {
    }
    bool available() const override
    {
        if (!known_)
            known_ = exists_();
        return *known_;
    }
    // sem repassar ao de verdade: para dar o motivo ele também procuraria o microfone
    QString unavailableReason() const override
    {
        return available() ? QString() : QCoreApplication::translate("flippad::AudioBackend", "nenhum microfone encontrado");
    }
    bool start(QString* why) override { return real_->start(why); }
    void stop() override { real_->stop(); }
    bool running() const override { return real_->running(); }
    media::PcmAudio take() override { return real_->take(); }
    qint64 recordedUs() const override { return real_->recordedUs(); }
    float level() const override { return real_->level(); }

private:
    std::unique_ptr<AudioInput> real_;
    std::function<bool()> exists_;
    mutable std::optional<bool> known_; // o aparelho não muda: uma pergunta basta
};

#ifdef Q_OS_ANDROID
// PackageManager.hasSystemFeature: uma consulta ao sistema, sem permissão e sem abrir o microfone.
bool deviceHasMicrophone()
{
    const QJniObject context(QNativeInterface::QAndroidApplication::context());
    if (!context.isValid())
        return true; // sem resposta: deixa a pessoa tentar gravar, que explica o que faltar
    const QJniObject packages = context.callObjectMethod("getPackageManager", "()Landroid/content/pm/PackageManager;");
    if (!packages.isValid())
        return true;
    const QJniObject feature = QJniObject::fromString(QStringLiteral("android.hardware.microphone"));
    return packages.callMethod<jboolean>("hasSystemFeature", "(Ljava/lang/String;)Z", feature.object<jstring>());
}
#endif

} // namespace

std::unique_ptr<AudioInput> quietMicrophone(std::unique_ptr<AudioInput> real, std::function<bool()> exists)
{
    return std::make_unique<QuietMicrophone>(std::move(real), std::move(exists));
}

AudioBackend createAudioBackend()
{
    AudioBackend backend = createPlatformAudioBackend();
#ifdef Q_OS_ANDROID
    if (platformHasMultimedia()) // (sem o Qt Multimedia não há gravação, e a peça do projeto já responde isso sem perguntar nada)
        backend.input = quietMicrophone(std::move(backend.input), deviceHasMicrophone);
#endif
    return backend;
}

} // namespace flippad::papercraft
