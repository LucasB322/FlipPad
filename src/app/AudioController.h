#pragma once
#include <memory>
#include <optional>
#include <vector>

#include <QAbstractListModel>
#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariant>

#include "app/AudioBackend.h"
#include "domain/Layer.h"
#include "domain/Media.h"
#include "media/AudioMixer.h"

namespace flippad {

class AnimationDocument;
class AudioController;
class EditorController;

// As faixas de áudio, para a interface (Área de Áudio e timeline). Acompanha o arranjo do documento: se só os valores
// mudam (volume, mudo, nome...), as linhas existentes são atualizadas e os delegates continuam vivos (um gesto em
// andamento não é interrompido); se faixas entram, saem ou trocam de ordem, a lista é refeita.
class AudioLanesModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Role { IdRole = Qt::UserRole + 1, NameRole, VolumeRole, MutedRole, SoloRole, LockedRole, VisibleRole, GroupRole,
                AudibleRole, ClipCountRole };
    explicit AudioLanesModel(AudioController* owner);
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return int(ids_.size()); }
    void sync();

signals:
    void countChanged();

private:
    AudioController* owner_;
    QList<quint64> ids_;
};

// Os clipes de áudio (mesma regra de atualização das faixas). Tempos em segundos; "start" é o instante da animação.
class AudioClipsModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Role { IdRole = Qt::UserRole + 1, LaneIdRole, LaneRowRole, AssetIdRole, NameRole, FormatRole, StartRole, LengthRole,
                TrimStartRole, TrimEndRole, SourceDurationRole, StartFrameRole, OffsetRole, GainRole, FadeInRole, FadeOutRole,
                KeysRole, GroupRole, SelectedRole, DecodedRole, PeaksRole, LockedRole, LaneVisibleRole, LaneAudibleRole };
    explicit AudioClipsModel(AudioController* owner);
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int count() const { return int(ids_.size()); }
    void sync();
    void refreshRoles(const QList<int>& roles); // seleção ou decodificação mudaram: só essas colunas

signals:
    void countChanged();

private:
    AudioController* owner_;
    QList<quint64> ids_;
};

// O ÁUDIO do projeto (Mega Update, Parte 1): várias faixas, cada uma com clipes que apontam para os arquivos originais
// (ativos). Edição não destrutiva: cortar, dividir, aparar, mover, duplicar, copiar/colar, agrupar, volume por clipe e por
// faixa, keyframes de volume com curvas, fade in/out, mudo, solo, bloqueio e visibilidade. Cada edição é UM passo do
// histórico (um arraste também: `dragging` + endDrag).
//
// Reprodução: todas as faixas tocam juntas, SINCRONIZADAS com os quadros (o clipe é ancorado no quadro em que começa
// mais um ajuste fino em ms): começa na posição do quadro atual, recomeça no laço, silencia na volta do vai-e-volta e se
// corrige se escorregar mais que kResyncUs. Cada arquivo é decodificado uma vez (o mesmo som em vários clipes usa a
// mesma decodificação) e fica guardado: desfazer e refazer não decodificam de novo.
//
// "Clipe atual": o último selecionado (sem seleção, o primeiro). As propriedades da faixa única de antes (nome, trecho,
// quadro inicial, volume...) se referem a ele: o painel de áudio simples e a faixa na timeline continuam funcionando.
class AudioController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool hasAudio READ hasAudio NOTIFY audioChanged)
    Q_PROPERTY(QString name READ name NOTIFY audioChanged)
    Q_PROPERTY(QString formatLabel READ formatLabel NOTIFY audioChanged)
    Q_PROPERTY(double duration READ duration NOTIFY audioChanged)        // segundos (arquivo inteiro do clipe atual)
    Q_PROPERTY(double trimStart READ trimStart NOTIFY audioChanged)      // segundos
    Q_PROPERTY(double trimEnd READ trimEnd NOTIFY audioChanged)
    Q_PROPERTY(int startFrame READ startFrameNumber NOTIFY audioChanged) // 1..N (para o usuário)
    Q_PROPERTY(double startTime READ startTime NOTIFY audioChanged)      // segundos na animação
    Q_PROPERTY(double volume READ volume NOTIFY audioChanged)            // 0..2 (do clipe atual)
    Q_PROPERTY(QByteArray peaks READ peaks NOTIFY audioChanged)
    Q_PROPERTY(double animationDuration READ animationDuration NOTIFY timingChanged)
    Q_PROPERTY(double framesPerSecond READ framesPerSecond NOTIFY timingChanged)
    Q_PROPERTY(double contentDuration READ contentDuration NOTIFY audioChanged) // fim do último clipe ou da animação
    Q_PROPERTY(bool decoded READ decoded NOTIFY decodedChanged)          // o clipe atual está pronto para tocar
    Q_PROPERTY(bool decoding READ decoding NOTIFY decodedChanged)
    Q_PROPERTY(bool canPlay READ canPlay CONSTANT)
    Q_PROPERTY(bool canRecord READ canRecord CONSTANT)
    Q_PROPERTY(QString playbackNote READ playbackNote NOTIFY languageChanged)
    Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
    Q_PROPERTY(double recordSeconds READ recordSeconds NOTIFY recordingChanged)
    Q_PROPERTY(double recordLevel READ recordLevel NOTIFY recordingChanged)
    Q_PROPERTY(bool playingAudio READ playingAudio NOTIFY playingAudioChanged)
    Q_PROPERTY(QString formatsLabel READ formatsLabel NOTIFY languageChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    // Área de Áudio
    Q_PROPERTY(flippad::AudioLanesModel* lanes READ lanesModel CONSTANT)
    Q_PROPERTY(flippad::AudioClipsModel* clips READ clipsModel CONSTANT)
    Q_PROPERTY(qint64 currentClip READ currentClipId NOTIFY selectionChanged)
    Q_PROPERTY(qint64 currentLane READ currentLaneId WRITE setCurrentLane NOTIFY selectionChanged)
    Q_PROPERTY(int selectedCount READ selectedCount NOTIFY selectionChanged)
    Q_PROPERTY(bool canPaste READ canPaste NOTIFY clipboardChanged)
    Q_PROPERTY(double playhead READ playhead NOTIFY playheadChanged)     // s: início do quadro atual
    Q_PROPERTY(int maxLanes READ maxLanes CONSTANT)
    Q_PROPERTY(int revision READ revision NOTIFY audioChanged) // muda a cada edição (a interface relê o clipe atual)
public:
    static constexpr qint64 kResyncUs = 80'000;   // a partir de quanto escorregamento o áudio é reposicionado
    static constexpr qint64 kSettleUs = 100'000;  // o dispositivo precisa tocar isto antes de medir o atraso fixo
    // Decodificações guardadas de arquivos que saíram do projeto (desfazer não decodifica de novo): até 64 MB de amostras.
    static constexpr qint64 kSpareSamples = 32LL * 1024 * 1024;
    // Áudio decodificado para tocar ao mesmo tempo: até 1 GB de amostras (uns 90 min de estéreo a 48 kHz).
    static constexpr qint64 kMaxDecodedSamples = 512LL * 1024 * 1024;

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
    double contentDuration() const;
    bool decoded() const;
    bool decoding() const { return busy_ || !jobs_.isEmpty(); }
    bool canPlay() const { return backend_.output && backend_.output->available(); }
    bool canRecord() const { return backend_.input && backend_.input->available(); }
    QString playbackNote() const;
    bool recording() const { return recording_; }
    double recordSeconds() const;
    double recordLevel() const;
    bool playingAudio() const { return backend_.output && backend_.output->running(); }
    QString formatsLabel() const;
    QString status() const { return status_; }
    AudioLanesModel* lanesModel() { return &lanesModel_; }
    AudioClipsModel* clipsModel() { return &clipsModel_; }
    qint64 currentClipId() const;
    qint64 currentLaneId() const;
    int selectedCount() const { return int(selection_.size()); }
    bool canPaste() const { return !clipboard_.isEmpty(); }
    double playhead() const;
    int maxLanes() const { return AudioLane::kMaxLanes; }
    int revision() const { return revision_; }
    // "m:ss.cc" (Área de Áudio e Albums)
    Q_INVOKABLE QString timeText(double seconds) const;

    // ---- a faixa "atual" (painel simples, timeline e o uso de antes)
    // Importa o arquivo como um clipe novo na posição da agulha (quadro atual), na faixa atual se ela estiver livre
    // ali; senão na primeira faixa livre; senão numa faixa nova.
    Q_INVOKABLE bool importAudio(const QString& pathOrUrl);
    Q_INVOKABLE bool removeAudio(); // remove os clipes selecionados (sem seleção: o clipe atual)
    // `dragging`: parte de um arraste (vira UM passo ao soltar: endDrag).
    Q_INVOKABLE void setTrim(double startSeconds, double endSeconds, bool dragging = false);
    Q_INVOKABLE void setStartFrame(int frameNumber); // 1..N
    Q_INVOKABLE void setVolume(double volume, bool dragging = false);
    Q_INVOKABLE void endDrag();
    Q_INVOKABLE bool startRecording(bool withAnimation);
    Q_INVOKABLE bool stopRecording();  // vira um clipe novo a partir do quadro onde a gravação começou (desfazível)
    Q_INVOKABLE void cancelRecording();
    Q_INVOKABLE void clearStatus() { setStatus(QString()); }

    // ---- Área de Áudio: seleção
    Q_INVOKABLE void selectClip(qint64 id, bool additive = false); // additive: liga/desliga sem perder os outros
    Q_INVOKABLE void selectAllClips();
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE bool isSelected(qint64 id) const { return selection_.contains(quint64(id)); }
    void setCurrentLane(qint64 id);

    // ---- clipes (sem id: os selecionados)
    Q_INVOKABLE bool importAudioAt(const QString& pathOrUrl, qint64 laneId, double seconds);
    // Move os selecionados (e os do mesmo grupo) `deltaSeconds` no tempo e `laneDelta` faixas. `snap`: o clipe atual cai
    // no início de um quadro.
    Q_INVOKABLE bool moveSelection(double deltaSeconds, int laneDelta, bool snap = true);
    Q_INVOKABLE bool setClipStart(qint64 id, double seconds); // posição exata (ms), ancorada no quadro daquele instante
    // Arrasta uma borda até `seconds` (tempo da animação). Borda esquerda: o som continua no lugar (apara o começo).
    Q_INVOKABLE bool trimClip(qint64 id, bool leftEdge, double seconds, bool dragging = false);
    Q_INVOKABLE bool splitAtPlayhead();                   // os selecionados sob a agulha (sem seleção: todos sob ela)
    Q_INVOKABLE bool splitClipAt(qint64 id, double seconds);
    Q_INVOKABLE bool duplicateSelection();                // logo depois do fim da seleção, na mesma faixa
    Q_INVOKABLE bool copySelection();
    Q_INVOKABLE bool cutSelection();
    Q_INVOKABLE bool paste();                             // na agulha, a partir da faixa atual
    Q_INVOKABLE bool deleteSelection();
    // Apaga o trecho [from, to) dos clipes das faixas da seleção (sem seleção: da faixa atual; `allLanes`: de todas as
    // faixas desbloqueadas). Clipes são aparados ou divididos; o resto não sai do lugar.
    Q_INVOKABLE bool deleteRange(double fromSeconds, double toSeconds, bool allLanes = false);
    Q_INVOKABLE bool groupSelection();
    Q_INVOKABLE bool ungroupSelection();
    Q_INVOKABLE bool setClipGain(qint64 id, double gain, bool dragging = false);  // 0..2
    Q_INVOKABLE bool setClipFades(qint64 id, double fadeInSeconds, double fadeOutSeconds, bool dragging = false);
    Q_INVOKABLE bool renameClip(qint64 id, const QString& name);
    // keyframes de volume (tempo relativo ao início do clipe, ganho 0..1, curva "linear", "smooth" ou "hold")
    Q_INVOKABLE int addVolumeKey(qint64 id, double timeSeconds, double gain);     // -1 = recusado
    Q_INVOKABLE int moveVolumeKey(qint64 id, int index, double timeSeconds, double gain, bool dragging = false);
    Q_INVOKABLE bool removeVolumeKey(qint64 id, int index);
    Q_INVOKABLE bool setVolumeKeyCurve(qint64 id, int index, const QString& curve);
    Q_INVOKABLE bool clearVolumeKeys(qint64 id);
    Q_INVOKABLE QVariantMap clipInfo(qint64 id) const;

    // ---- faixas
    Q_INVOKABLE qint64 addLane(const QString& name = QString()); // 0 = recusado (limite de faixas)
    Q_INVOKABLE bool removeLane(qint64 id);                       // com os clipes dela
    Q_INVOKABLE bool renameLane(qint64 id, const QString& name);
    Q_INVOKABLE bool setLaneVolume(qint64 id, double volume, bool dragging = false); // 0..2
    Q_INVOKABLE bool setLaneMuted(qint64 id, bool muted);
    Q_INVOKABLE bool setLaneSolo(qint64 id, bool solo);
    Q_INVOKABLE bool setLaneLocked(qint64 id, bool locked);
    Q_INVOKABLE bool setLaneVisible(qint64 id, bool visible);
    Q_INVOKABLE bool moveLane(qint64 id, int toIndex);
    Q_INVOKABLE bool setLaneGroup(qint64 id, const QString& group);
    Q_INVOKABLE qint64 duplicateLane(qint64 id); // logo abaixo, com cópias dos clipes
    Q_INVOKABLE QVariantMap laneInfo(qint64 id) const;

    // ---- tempo
    Q_INVOKABLE int frameAtTime(double seconds) const;   // índice do quadro na tela naquele instante
    Q_INVOKABLE double timeOfFrame(int index) const;     // início do quadro, em segundos
    Q_INVOKABLE void seekToTime(double seconds);         // leva a agulha (o quadro atual) até lá

    // testes, diagnóstico e outros controladores
    media::AudioWindow window() const;   // janela do clipe atual
    qint64 heardUs() const;              // posição da animação que está saindo no alto-falante agora
    int resyncCount() const { return resyncs_; }
    bool driftCorrection() const { return correction_; } // desligada se o relógio do dispositivo se mostrou instável
    const media::PcmAudio* pcm() const;  // do clipe atual
    std::shared_ptr<const media::PcmAudio> pcmFor(const QString& assetId) const { return pcms_.value(assetId); }
    media::AudioMixer& mixer() { return mixer_; }
    bool waitDecoded(int timeoutMs = 20000);
    const AudioArrangement& arrangement() const;
    const MediaAsset* assetById(const QString& id) const;
    const AudioClip* clipById(quint64 id) const;
    const AudioLane* laneById(quint64 id) const;
    qint64 clipStartUs(const AudioClip& clip) const;
    int frameAtUs(qint64 us) const; // o último quadro que começa até `us`
    int laneIndex(quint64 laneId) const;
    // Importa bytes já lidos (a biblioteca de sons usa isto). `frame`/`laneId` < 0 = agulha e faixa atual.
    bool importAudioData(const QByteArray& data, const QString& name, int frame = -1, qint64 laneId = -1,
                         qint64 offsetUs = 0);
    // "Separar áudio e vídeo": o arranjo com um clipe que toca o áudio do VÍDEO (o mesmo arquivo), alinhado com a camada
    // (mesmo quadro inicial, mesmo trecho do arquivo), numa faixa livre. Nulo se o vídeo não tem áudio. A importação de
    // vídeo junta isto ao próprio passo; o painel da camada usa separateVideoAudio (um passo).
    std::optional<AudioArrangement> withVideoAudio(const Layer& videoLayer, QString* why = nullptr);
    bool separateVideoAudio(const Layer& videoLayer);
    // Escutar um som (da biblioteca) sem mexer no projeto: do começo, uma vez, pela saída de som. Para a reprodução da
    // animação, se ela estiver tocando; tocar a animação encerra a amostra.
    bool previewSound(std::shared_ptr<const media::PcmAudio> pcm);
    void stopPreview();
    bool previewingSound() const { return previewing_; }

signals:
    void languageChanged(); // os textos das propriedades foram traduzidos de novo
    void audioChanged();
    void timingChanged();
    void decodedChanged();
    void recordingChanged();
    void playingAudioChanged();
    void statusChanged();
    void selectionChanged();
    void clipboardChanged();
    void playheadChanged();
    void previewFinished();
    void recordingSaved(const QByteArray& wav, const QString& name); // a biblioteca guarda em Vozes

private:
    struct DecodeJob {
        QString assetId;   // ativo do projeto (vazio = importação)
        QByteArray data;
        QString format;
        bool background = false; // decodificador próprio em segundo plano (senão, o da plataforma)
        // importação
        QString name;
        int frame = 0;
        qint64 offsetUs = 0;
        quint64 laneId = 0;
        QString text;
    };

    AnimationDocument* doc() const;
    void setStatus(const QString& text);
    void onSessionChanged();
    void onAudioChanged();
    void onTimingChanged();
    void rebuildVoices();
    void syncModels();
    // decodificação
    void requestDecodes();
    void pump();
    void finishJob(const DecodeJob& job, std::optional<media::PcmAudio> pcm, const QString& error);
    void cancelJobs();
    void keepPcm(const QString& assetId, std::shared_ptr<const media::PcmAudio> pcm);
    void trimSpare();
    qint64 decodedSamplesInUse() const;
    AudioDecoder* decoderFor(bool background) const;
    // edição
    bool push(AudioArrangement after, const QString& text, int mergeId = 0);
    int dragMerge(bool dragging);
    const AudioClip* current() const;
    const MediaAsset* assetOf(const AudioClip& clip) const;
    QList<quint64> targetClips() const; // selecionados (sem seleção: o atual)
    bool laneLocked(quint64 laneId) const;
    bool refuseLocked(const QList<quint64>& clips);
    void placeAt(AudioClip& clip, qint64 startUs) const;
    quint64 freeLaneFor(AudioArrangement& arr, qint64 startUs, qint64 lengthUs, quint64 preferred, bool* created);
    bool placeNewClip(const MediaAsset& asset, int frame, qint64 offsetUs, quint64 laneHint, const QString& text,
                      const QString& clipName = QString());
    bool importFile(const QString& pathOrUrl, int frame, qint64 offsetUs, qint64 laneId);
    QList<int> holds() const;
    qint64 frameUs(int index) const;
    const std::vector<qint64>& ticks() const; // ticks_[i] = exposições antes do quadro i (i = 0..N)
    void reindexClips();
    void setSelection(QList<quint64> ids, quint64 primary);
    void pruneSelection();
    // reprodução
    void onPlayingChanged(bool playing);
    void onFrameChanged();
    void startOutput(qint64 animationUs);
    void stopOutput();

    EditorController* editor_;
    AudioBackend backend_;
    std::unique_ptr<AudioDecoder> ownDecoder_; // MP3/MP2 em segundo plano (WAV, AIFF e CAF com PCM ficam na hora)
    media::AudioMixer mixer_;
    AudioLanesModel lanesModel_;
    AudioClipsModel clipsModel_;
    QHash<QString, std::shared_ptr<const media::PcmAudio>> pcms_; // por ativo (o id é o SHA-1 do arquivo)
    QList<QString> spare_;          // decodificados que saíram do projeto, do mais antigo ao mais novo
    QSet<QString> undecodable_;     // ativos que este aparelho não decodifica (avisado uma vez)
    QList<DecodeJob> jobs_;
    bool busy_ = false;
    QString inFlight_;              // ativo sendo decodificado agora (vazio: nenhum, ou uma importação)
    quint64 jobGeneration_ = 0;
    QList<QMetaObject::Connection> sessionConnections_;
    QString status_;
    mutable std::vector<qint64> ticks_; // cache do tempo dos quadros (refeito quando exposições, quadros ou FPS mudam)
    mutable bool ticksValid_ = false;
    QHash<quint64, int> clipRow_;       // id -> posição no arranjo (conferido a cada uso)
    int revision_ = 0;
    // seleção (estado da interface: não vai para o histórico nem para o arquivo)
    QList<quint64> selection_;
    quint64 currentClip_ = 0;
    quint64 currentLane_ = 0;
    // área de transferência
    QList<AudioClip> clipboard_;
    QList<MediaAsset> clipboardAssets_;
    QList<int> clipboardLaneOffsets_;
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
    // amostra da biblioteca
    media::AudioMixer previewMixer_;
    bool previewing_ = false;
    qint64 previewLengthUs_ = 0;
    QTimer previewTimer_;
    // gravação
    bool recording_ = false;
    bool recordWithAnimation_ = false;
    int recordStartFrame_ = 0;
    QTimer recordTimer_;
};

} // namespace flippad
