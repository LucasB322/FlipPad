#include "AtelierSounds.h"

#include <QGuiApplication>
#include <QSettings>
#include <QThread>

#include <algorithm>
#include <cmath>
#include <utility>

#include "Assets.h"
#include "domain/SimdState.h"

namespace flippad::papercraft {

namespace {

struct Effect {
    const char* name;
    int takes;  // sons/<nome>-1.wav ... -N.wav
    bool alone; // cala o que o mesmo toque começou (o chocalho não disputa com o lápis do botão que o confirmou)
};
constexpr Effect kEffects[] = {
    {"rascunho", 4, false}, // botões: a ponta do lápis num risco curto
    {"chocalho", 2, true},  // exclusão confirmada: sementes numa caixinha
};

const QString kGroup = QStringLiteral("sons/");
constexpr qint64 kPreRollUs = 500'000;     // o que o arquivo traz antes (e depois) da volta
constexpr qint64 kLoopUs = 68'571'429;     // 32 compassos a 112 por minuto
constexpr qint64 kBlendUs = 60'000;        // uma volta se funde na outra (nas duas toca a mesma coisa)
constexpr qint64 kMusicBufferUs = 300'000; // a música não pode falhar se a tela engasgar...
constexpr qint64 kEffectBufferUs = 50'000; // ...e o lápis tem de soar junto com o toque
constexpr int kTickMs = 100;
constexpr int kIdleTicks = 200; // 20 s sem nenhum som: a saída é fechada (bateria)

} // namespace

bool AtelierSounds::Channel::open(std::vector<media::MixVoice> first)
{
    if (!output || !output->available())
        return false;
    voices = std::move(first);
    mixer.seek(0);
    push();
    if (output->start(&mixer))
        return true;
    voices.clear();
    return false;
}

void AtelierSounds::Channel::close()
{
    if (running())
        output->stop();
    voices.clear();
    mixer.setVoices({});
}

AtelierSounds::AtelierSounds(QSettings* settings, OutputMaker maker, QObject* parent) : QObject(parent), settings_(settings)
{
    music_.output = maker(kMusicBufferUs);
    effects_.output = maker(kEffectBufferUs);
    if (settings_) {
        musicOn_ = settings_->value(kGroup + QStringLiteral("musica"), musicOn_).toBool();
        effectsOn_ = settings_->value(kGroup + QStringLiteral("efeitos"), effectsOn_).toBool();
        muted_ = settings_->value(kGroup + QStringLiteral("mudo"), muted_).toBool();
        musicVolume_ = std::clamp(settings_->value(kGroup + QStringLiteral("volumeDaMusica"), musicVolume_).toDouble(), 0.0, 1.0);
        effectsVolume_ = std::clamp(settings_->value(kGroup + QStringLiteral("volumeDosEfeitos"), effectsVolume_).toDouble(), 0.0, 1.0);
    }
    for (const Effect& e : kEffects) {
        Sample s{QString::fromLatin1(e.name), {}, 0, e.alone};
        for (int i = 1; i <= e.takes; ++i) {
            QString error;
            if (auto pcm = media::decodeWav(assets::read(QStringLiteral(":/sons/%1-%2.wav").arg(s.name).arg(i)), 5'000'000, &error))
                s.takes.push_back(std::make_shared<const media::PcmAudio>(std::move(*pcm)));
        }
        samples_.push_back(std::move(s));
    }
    tick_.setInterval(kTickMs);
    connect(&tick_, &QTimer::timeout, this, &AtelierSounds::tick);
    if (auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
        // (só o celular suspende de verdade; no computador, uma janela atrás de outra continua tocando)
        connect(app, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
            active_ = state != Qt::ApplicationSuspended && state != Qt::ApplicationHidden;
            if (!active_)
                effects_.close();
            updateMusic();
        });
    }
}

AtelierSounds::~AtelierSounds()
{
    cancel_ = true;
    if (loader_)
        loader_->wait();
    music_.close();
    effects_.close();
}

bool AtelierSounds::available() const { return effects_.output && effects_.output->available(); }

QStringList AtelierSounds::effectNames()
{
    QStringList out;
    for (const Effect& e : kEffects)
        out << QString::fromLatin1(e.name);
    return out;
}

void AtelierSounds::store(const char* key, const QVariant& value)
{
    if (settings_)
        settings_->setValue(kGroup + QLatin1String(key), value);
    emit changed();
}

void AtelierSounds::setMusicOn(bool on)
{
    if (on == musicOn_)
        return;
    musicOn_ = on;
    store("musica", on);
    updateMusic();
}

void AtelierSounds::setEffectsOn(bool on)
{
    if (on == effectsOn_)
        return;
    effectsOn_ = on;
    store("efeitos", on);
}

void AtelierSounds::setMuted(bool on)
{
    if (on == muted_)
        return;
    muted_ = on;
    if (on)
        effects_.close();
    store("mudo", on);
    updateMusic();
}

void AtelierSounds::setMusicVolume(double v)
{
    v = std::clamp(v, 0.0, 1.0);
    if (qFuzzyCompare(v + 1, musicVolume_ + 1))
        return;
    musicVolume_ = v;
    store("volumeDaMusica", v);
    if (playing_ && gainTo_ > 0)
        rampTo(loudness(v), 80'000);
}

void AtelierSounds::setEffectsVolume(double v)
{
    v = std::clamp(v, 0.0, 1.0);
    if (qFuzzyCompare(v + 1, effectsVolume_ + 1))
        return;
    effectsVolume_ = v;
    store("volumeDosEfeitos", v);
}

void AtelierSounds::setMusicRoom(bool open)
{
    if (open == room_)
        return;
    room_ = open;
    updateMusic();
    emit playingChanged();
}

void AtelierSounds::setQuiet(bool on)
{
    if (on == quiet_)
        return;
    quiet_ = on;
    if (on)
        effects_.close();
    updateMusic();
    emit playingChanged();
}

// ------------------------------------------------------------------------------------------------ efeitos
void AtelierSounds::play(const QString& effect)
{
    if (!effectsOn_ || muted_ || quiet_ || !active_ || effectsVolume_ <= 0)
        return;
    const auto it = std::find_if(samples_.begin(), samples_.end(), [&](const Sample& s) { return s.name == effect; });
    if (it == samples_.end() || it->takes.empty())
        return;
    const bool running = effects_.running();
    media::MixVoice voice;
    voice.pcm = it->takes[it->next];
    it->next = (it->next + 1) % it->takes.size();
    voice.gain = float(loudness(effectsVolume_));
    voice.window.startUs = running ? effects_.mixer.position() : 0; // a próxima amostra que sair
    voice.window.lengthUs = voice.pcm->durationUs();
    if (!running) {
        if (!effects_.open({std::move(voice)}))
            return;
    } else {
        if (it->alone)
            effects_.voices.clear();
        if (effects_.voices.size() >= 6) // toques em série: os mais antigos já estão no fim
            effects_.voices.erase(effects_.voices.begin());
        effects_.voices.push_back(std::move(voice));
        effects_.push();
    }
    idleTicks_ = 0;
    tick_.start();
    emit played(effect);
}

// ------------------------------------------------------------------------------------------------ música
void AtelierSounds::updateMusic()
{
    const bool want = room_ && musicOn_ && !muted_ && !quiet_ && active_ && music_.output;
    if (want) {
        if (playing_)
            rampTo(loudness(musicVolume_), kFadeInUs); // estava sumindo: volta de onde está
        else if (song_)
            startMusic();
        else
            loadMusic();
    } else if (playing_) {
        if (active_ && !quiet_) {
            rampTo(0, kFadeOutUs);
        } else { // em segundo plano ou com o microfone aberto: na hora
            music_.close();
            playing_ = false;
            emit playingChanged();
        }
    }
}

// Ler 68 s de MP3 leva um instante (mais no celular): fora da linha da interface, só quando a tela da música abre.
void AtelierSounds::loadMusic()
{
    if (loader_ || !music_.output->available())
        return;
    loaded_ = std::make_shared<media::PcmAudio>();
    loader_.reset(QThread::create([this, into = loaded_] {
        resetSimdState();
        QString error;
        if (auto pcm = media::decodeMp3(assets::read(QStringLiteral(":/sons/bossa-nova.mp3")), 120'000'000, &error, &cancel_))
            *into = std::move(*pcm);
    }));
    connect(loader_.get(), &QThread::finished, this, &AtelierSounds::musicLoaded);
    loader_->start(QThread::LowPriority);
}

void AtelierSounds::musicLoaded()
{
    loader_->wait();
    loader_.release()->deleteLater(); // (este sinal é dele)
    if (loaded_ && loaded_->durationUs() >= kLoopUs + 2 * kPreRollUs - 60'000)
        song_ = std::move(loaded_);
    loaded_.reset();
    if (song_)
        updateMusic(); // a tela ainda está aberta?
}

void AtelierSounds::startMusic()
{
    if (music_.running() || !music_.open())
        return;
    playing_ = true;
    loopAt_ = 0;
    gainFrom_ = gainTo_ = 0;
    rampFrom_ = rampTo_ = 0;
    addLoop();
    rampTo(loudness(musicVolume_), kFadeInUs);
    tick_.start();
    emit playingChanged();
}

// Uma volta: começa `kBlendUs` antes da hora, por cima do fim da anterior, que toca exatamente a mesma coisa nesse trecho.
void AtelierSounds::addLoop()
{
    const bool first = music_.voices.empty();
    if (!first)
        loopAt_ += kLoopUs;
    media::MixVoice voice;
    voice.pcm = song_;
    const qint64 lead = first ? 0 : kBlendUs;
    voice.window.startUs = loopAt_ - lead;
    voice.window.trimStartUs = kPreRollUs - lead;
    voice.window.lengthUs = kLoopUs + lead;
    AudioClip clip;
    clip.trimEndUs = voice.window.lengthUs;
    clip.fadeInUs = lead;
    clip.fadeOutUs = kBlendUs;
    voice.clip = clip;
    music_.voices.push_back(std::move(voice));
    applyRamp();
}

double AtelierSounds::musicGainAt(qint64 us) const
{
    if (us >= rampTo_ || rampTo_ <= rampFrom_)
        return gainTo_;
    return gainFrom_ + (gainTo_ - gainFrom_) * std::max(0.0, double(us - rampFrom_) / double(rampTo_ - rampFrom_));
}

void AtelierSounds::rampTo(double gain, qint64 us)
{
    const qint64 now = music_.mixer.position();
    const double from = musicGainAt(now);
    if (std::abs(from - gain) < 1e-6 && std::abs(gainTo_ - gain) < 1e-6)
        return;
    gainFrom_ = from;
    gainTo_ = gain;
    rampFrom_ = now;
    rampTo_ = now + us;
    applyRamp();
}

// A rampa vira pontos no envelope de cada volta (contados do começo dela): o mixer calcula amostra por amostra, sem degraus.
void AtelierSounds::applyRamp()
{
    for (media::MixVoice& v : music_.voices) {
        v.clip->keys = {VolumeKey{rampFrom_ - v.window.startUs, float(gainFrom_), VolumeCurve::Linear},
                        VolumeKey{std::max(rampTo_, rampFrom_ + 1) - v.window.startUs, float(gainTo_), VolumeCurve::Linear}};
    }
    music_.push();
}

void AtelierSounds::tick()
{
    if (playing_) {
        const qint64 now = music_.mixer.position();
        if (gainTo_ <= 0 && now >= rampTo_) { // sumiu: para de verdade e devolve a memória
            music_.close();
            playing_ = false;
            song_.reset();
            emit playingChanged();
        } else {
            std::erase_if(music_.voices, [now](const media::MixVoice& v) { return v.window.endUs() < now; });
            if (gainTo_ > 0 && loopAt_ + kLoopUs - now < 2'000'000)
                addLoop();
        }
    }
    if (effects_.running()) {
        const qint64 now = effects_.mixer.position();
        const bool sounding = std::any_of(effects_.voices.cbegin(), effects_.voices.cend(), [now](const media::MixVoice& v) { return v.window.endUs() >= now; });
        idleTicks_ = sounding ? 0 : idleTicks_ + 1;
        if (idleTicks_ >= kIdleTicks)
            effects_.close();
    }
    if (!playing_ && !effects_.running())
        tick_.stop();
}

} // namespace flippad::papercraft
