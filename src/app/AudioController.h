#pragma once
#include <memory>
#include <optional>

#include <QByteArray>
#include <QObject>
#include <QElapsedTimer>
#include <QTimer>

#include "app/AudioBackend.h"
#include "domain/AudioTrack.h"

namespace flippad {

class AnimationDocument;
class EditorController;

// A faixa de ÁUDIO COMPLEMENTAR do flipbook (V.3 fase 7). Uma só faixa: não é editor de áudio nem de vídeo.
//   - importar MP3, AIFF, WAV, FLAC, AAC, M4A (WAV/AIFF por decodificadores próprios; os outros pelo da plataforma);
//   - forma de onda simplificada (guardada no projeto), início e fim aproveitados, quadro onde começa, volume;
//   - toca junto com a reprodução da animação, SINCRONIZADO com os quadros: começa na posição do quadro atual, recomeça
//     no laço, silencia na volta do vai-e-volta e se corrige se escorregar mais que kResyncUs;
//   - remover ou substituir (um passo no histórico; desfazer devolve a faixa anterior);
//   - gravar do microfone quando a plataforma permite (opcional: com a animação tocando, a partir do quadro atual).
// O arquivo original fica no projeto (sem recompressão) e volta ao reabrir.
class AudioController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool hasAudio READ hasAudio NOTIFY audioChanged)
    Q_PROPERTY(QString name READ name NOTIFY audioChanged)
    Q_PROPERTY(QString formatLabel READ formatLabel NOTIFY audioChanged)
    Q_PROPERTY(double duration READ duration NOTIFY audioChanged)        // segundos (arquivo inteiro)
    Q_PROPERTY(double trimStart READ trimStart NOTIFY audioChanged)      // segundos
    Q_PROPERTY(double trimEnd READ trimEnd NOTIFY audioChanged)
    Q_PROPERTY(int startFrame READ startFrameNumber NOTIFY audioChanged) // 1..N (para o usuário)
    Q_PROPERTY(double startTime READ startTime NOTIFY audioChanged)      // segundos na animação
    Q_PROPERTY(double volume READ volume NOTIFY audioChanged)            // 0..2
    Q_PROPERTY(QByteArray peaks READ peaks NOTIFY audioChanged)
    Q_PROPERTY(double animationDuration READ animationDuration NOTIFY timingChanged)
    Q_PROPERTY(double framesPerSecond READ framesPerSecond NOTIFY timingChanged)
    Q_PROPERTY(bool decoded READ decoded NOTIFY decodedChanged)          // pronto para tocar
    Q_PROPERTY(bool decoding READ decoding NOTIFY decodedChanged)
    Q_PROPERTY(bool canPlay READ canPlay CONSTANT)
    Q_PROPERTY(bool canRecord READ canRecord CONSTANT)
    Q_PROPERTY(QString playbackNote READ playbackNote CONSTANT)
    Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
    Q_PROPERTY(double recordSeconds READ recordSeconds NOTIFY recordingChanged)
    Q_PROPERTY(double recordLevel READ recordLevel NOTIFY recordingChanged)
    Q_PROPERTY(bool playingAudio READ playingAudio NOTIFY playingAudioChanged)
    Q_PROPERTY(QString formatsLabel READ formatsLabel CONSTANT)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
public:
    static constexpr qint64 kResyncUs = 80'000;   // a partir de quanto escorregamento o áudio é reposicionado
    static constexpr qint64 kSettleUs = 100'000;  // o dispositivo precisa tocar isto antes de medir o atraso fixo

    explicit AudioController(EditorController* editor, AudioBackend backend = createPlatformAudioBackend(), QObject* parent = nullptr);
    ~AudioController() override;

    bool hasAudio() const;
    QString name() const;
    QString formatLabel() const;
    double duration() const;
    double trimStart() const;
    double trimEnd() const;
    int startFrameNumber() const;
    double startTime() const;
    double volume() const;
    QByteArray peaks() const;
    double animationDuration() const;
    double framesPerSecond() const;
    bool decoded() const { return pcm_ != nullptr; }
    bool decoding() const { return decoding_; }
    bool canPlay() const { return backend_.output && backend_.output->available(); }
    bool canRecord() const { return backend_.input && backend_.input->available(); }
    QString playbackNote() const;
    bool recording() const { return recording_; }
    double recordSeconds() const;
    double recordLevel() const;
    bool playingAudio() const { return backend_.output && backend_.output->running(); }
    QString formatsLabel() const;
    QString status() const { return status_; }

    Q_INVOKABLE bool importAudio(const QString& pathOrUrl); // importa ou SUBSTITUI a faixa (um passo)
    Q_INVOKABLE bool removeAudio();
    // `dragging`: parte de um arraste (vira UM passo ao soltar: endDrag).
    Q_INVOKABLE void setTrim(double startSeconds, double endSeconds, bool dragging = false);
    Q_INVOKABLE void setStartFrame(int frameNumber); // 1..N
    Q_INVOKABLE void setVolume(double volume, bool dragging = false);
    Q_INVOKABLE void endDrag();
    Q_INVOKABLE bool startRecording(bool withAnimation);
    Q_INVOKABLE bool stopRecording();  // vira a faixa (substitui a anterior; desfazível)
    Q_INVOKABLE void cancelRecording();
    Q_INVOKABLE void clearStatus() { setStatus(QString()); }

    // testes e diagnóstico
    media::AudioWindow window() const;
    qint64 heardUs() const;          // posição da animação que está saindo no alto-falante agora
    int resyncCount() const { return resyncs_; }
    bool driftCorrection() const { return correction_; } // desligada se o relógio do dispositivo se mostrou instável
    const media::PcmAudio* pcm() const { return pcm_.get(); }
    media::AudioMixer& mixer() { return mixer_; }
    bool waitDecoded(int timeoutMs = 20000);

signals:
    void audioChanged();
    void timingChanged();
    void decodedChanged();
    void recordingChanged();
    void playingAudioChanged();
    void statusChanged();

private:
    AnimationDocument* doc() const;
    void setStatus(const QString& text);
    void onSessionChanged();
    void onAudioChanged();
    void decodeCurrent();
    void setPcm(std::shared_ptr<const media::PcmAudio> pcm);
    void push(std::optional<AudioTrack> after, const QString& text, int mergeId = 0);
    QList<int> holds() const;
    qint64 frameUs(int index) const;
    void onPlayingChanged(bool playing);
    void onFrameChanged();
    void startOutput(qint64 animationUs);
    void stopOutput();
    std::optional<AudioTrack> trackFromPcm(const media::PcmAudio& pcm, const QByteArray& data, const QString& format, const QString& name) const;

    EditorController* editor_;
    AudioBackend backend_;
    media::AudioMixer mixer_;
    std::shared_ptr<const media::PcmAudio> pcm_;
    QByteArray decodedData_;   // bytes que geraram pcm_ (trocar só o trecho/volume não decodifica de novo)
    QByteArray stashData_;     // a decodificação anterior (desfazer/refazer uma troca não decodifica de novo)
    std::shared_ptr<const media::PcmAudio> stashPcm_;
    bool decoding_ = false;
    QList<QMetaObject::Connection> sessionConnections_;
    QString status_;
    // reprodução
    qint64 startedAtUs_ = 0;
    qint64 baseline_ = 0;        // distância quadro x áudio medida depois que o dispositivo assentou (atraso fixo)
    bool baselineValid_ = false;
    bool correction_ = true;     // correção de escorregamento ligada (nesta reprodução)
    QList<qint64> recentResyncs_; // instantes (ms) dos últimos reposicionamentos
    QElapsedTimer clock_;
    int lastFrame_ = -1;
    int resyncs_ = 0;
    // arrastes (um passo por arraste)
    int dragMergeId_ = 0;
    int dragCounter_ = 7000;
    // gravação
    bool recording_ = false;
    bool recordWithAnimation_ = false;
    int recordStartFrame_ = 0;
    QTimer recordTimer_;
};

} // namespace flippad
