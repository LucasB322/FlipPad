#pragma once
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariant>

#include <atomic>
#include <functional>
#include <memory>
#include <vector>

#include "app/AudioBackend.h"

class QSettings;
class QThread;

namespace flippad::papercraft {

// OS SONS DO ATELIÊ (Configurações > Áudio): a música ambiente e os efeitos da interface. Usam as peças de áudio que o FlipPad
// já tem (AudioOutput e AudioMixer); o som dos projetos (AudioController) não passa por aqui e não muda com estas opções.
//
// MÚSICA. Uma bossa nova instrumental original (sons/bossa-nova.mp3), só na tela de criar projetos: a tela diz que está aberta
// (`musicRoom`) e a música entra devagar; ao sair, some em menos de um segundo e para. É sempre a MESMA voz: entrar e sair
// depressa só muda o volume dela, nunca abre uma segunda. O laço não tem emenda: o arquivo guarda meio segundo antes e depois
// da volta, e uma volta se funde na outra. Em segundo plano (ou gravando com o microfone) ela para.
//
// EFEITOS. `play("rascunho")` nos botões, `play("chocalho")` depois de uma exclusão confirmada. Cada um tem algumas variações,
// para não soar como máquina. Para acrescentar outro (papel, folha virada, papelão encaixado, lápis, borracha): pôr
// sons/<nome>-1.wav, -2.wav... e uma linha em kEffects (AtelierSounds.cpp); a tela só chama play("<nome>").
//
// Nada na interface depende de som: tudo o que soa também aparece.
class AtelierSounds : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)                                      // este aparelho toca sons
    Q_PROPERTY(bool musicOn READ musicOn WRITE setMusicOn NOTIFY changed)
    Q_PROPERTY(bool effectsOn READ effectsOn WRITE setEffectsOn NOTIFY changed)
    Q_PROPERTY(double musicVolume READ musicVolume WRITE setMusicVolume NOTIFY changed)       // 0..1
    Q_PROPERTY(double effectsVolume READ effectsVolume WRITE setEffectsVolume NOTIFY changed) // 0..1
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY changed)                          // silencia tudo, sem mexer no resto
    Q_PROPERTY(bool musicRoom READ musicRoom WRITE setMusicRoom NOTIFY playingChanged)       // a tela da música está aberta
    Q_PROPERTY(bool quiet READ quiet WRITE setQuiet NOTIFY playingChanged)                   // gravando: o microfone ouviria
    Q_PROPERTY(bool musicPlaying READ musicPlaying NOTIFY playingChanged)
public:
    using OutputMaker = std::function<std::unique_ptr<AudioOutput>(qint64 bufferUs)>;
    explicit AtelierSounds(QSettings* settings, OutputMaker maker = outputMaker(), QObject* parent = nullptr);
    static OutputMaker& outputMaker() // a saída do aparelho; os testes põem uma de mentira, que anota o que tocaria
    {
        static OutputMaker maker = createPlatformAudioOutput;
        return maker;
    }
    ~AtelierSounds() override;

    bool available() const;
    bool musicOn() const { return musicOn_; }
    void setMusicOn(bool on);
    bool effectsOn() const { return effectsOn_; }
    void setEffectsOn(bool on);
    double musicVolume() const { return musicVolume_; }
    void setMusicVolume(double v);
    double effectsVolume() const { return effectsVolume_; }
    void setEffectsVolume(double v);
    bool muted() const { return muted_; }
    void setMuted(bool on);
    bool musicRoom() const { return room_; }
    void setMusicRoom(bool open);
    bool quiet() const { return quiet_; }
    void setQuiet(bool on);
    bool musicPlaying() const { return playing_; }

    Q_INVOKABLE void play(const QString& effect);
    static QStringList effectNames();

    // para os testes: quantas vozes a música tem agora (uma, ou duas por um instante na virada do laço)
    int musicVoices() const { return int(music_.voices.size()); }
    static constexpr qint64 kFadeInUs = 1'400'000, kFadeOutUs = 800'000;

signals:
    void changed();
    void playingChanged();
    void played(const QString& effect); // saiu de verdade (os testes e a tela de Áudio ouvem)

private:
    struct Channel { // uma saída de som com as vozes dela
        std::unique_ptr<AudioOutput> output;
        media::AudioMixer mixer;
        std::vector<media::MixVoice> voices;
        bool running() const { return output && output->running(); }
        bool open(std::vector<media::MixVoice> first = {}); // começa já com estas vozes: nada de silêncio na frente delas
        void close();
        void push() { mixer.setVoices(voices); }
    };
    void updateMusic();
    void loadMusic();
    void musicLoaded();
    void startMusic();
    void rampTo(double gain, qint64 us);
    double musicGainAt(qint64 us) const;
    void applyRamp();
    void addLoop();
    void tick();
    void store(const char* key, const QVariant& value);
    static double loudness(double volume) { return volume * volume; } // o ouvido não é linear

    QSettings* settings_;
    Channel music_, effects_;
    bool musicOn_ = true, effectsOn_ = true, muted_ = false;
    double musicVolume_ = 0.6, effectsVolume_ = 0.7;
    bool room_ = false, quiet_ = false, active_ = true, playing_ = false;
    // a música: o trecho do arquivo que se repete, a rampa de volume e o que já foi agendado
    std::shared_ptr<const media::PcmAudio> song_;
    std::unique_ptr<QThread> loader_;
    std::shared_ptr<media::PcmAudio> loaded_;
    std::atomic<bool> cancel_{false};
    qint64 loopAt_ = 0;                 // quando começa a volta agendada por último
    qint64 rampFrom_ = 0, rampTo_ = 0;  // instantes da rampa no relógio da música
    double gainFrom_ = 0, gainTo_ = 0;
    struct Sample {
        QString name;
        std::vector<std::shared_ptr<const media::PcmAudio>> takes;
        size_t next = 0;
        bool alone = false;
    };
    std::vector<Sample> samples_;
    QTimer tick_;
    int idleTicks_ = 0;
};

} // namespace flippad::papercraft
