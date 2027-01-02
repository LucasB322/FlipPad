#pragma once
#include <optional>

#include <QByteArray>
#include <QList>
#include <QRectF>
#include <QString>
#include <QtGlobal>

namespace flippad {

// ---- Mídia do projeto (Mega Update, Parte 1) ---------------------------------------------------------------------
// Ativos: os arquivos ORIGINAIS importados (áudio, imagem, vídeo), sem recompressão. Cada conteúdo é guardado UMA vez
// (id = SHA-1 dos bytes): o mesmo som usado em vários clipes, ou a mesma imagem em várias camadas, não se repete no
// projeto. Clipes e camadas apontam para o ativo pelo id. Ativos sem uso não vão para o arquivo.
enum class MediaKind : quint8 { Audio = 0, Image, Video };
QString mediaKindName(MediaKind kind);
std::optional<MediaKind> mediaKindFromName(const QString& name);

struct MediaAsset {
    static constexpr qint64 kMaxAudioBytes = 100LL * 1024 * 1024;
    static constexpr qint64 kMaxImageBytes = 64LL * 1024 * 1024;
    static constexpr qint64 kMaxVideoBytes = 1024LL * 1024 * 1024; // 1 GiB por vídeo
    static constexpr qint64 kMaxDurationUs = 15LL * 60 * 1'000'000; // áudio e vídeo: 15 minutos
    static constexpr qint64 kPeakIntervalUs = 10'000;               // forma de onda: um valor a cada 10 ms
    static constexpr int kMaxNameLength = 200;
    static constexpr int kMaxSide = 16384;

    QString id; // "sha1-<40 hex>" do conteúdo
    MediaKind kind = MediaKind::Audio;
    QString name;   // nome do arquivo de origem (exibição)
    QString format; // mp3, wav, png, jpg, webp, mp4, mov...
    QByteArray data; // bytes originais
    qint64 durationUs = 0;  // áudio e vídeo
    int width = 0;          // imagem e vídeo
    int height = 0;
    double frameRate = 0;   // vídeo
    bool hasAudio = false;  // vídeo com trilha de som
    QByteArray peaks;       // áudio: 0..255 (máximo absoluto) a cada kPeakIntervalUs

    friend bool operator==(const MediaAsset&, const MediaAsset&) = default;
};

QString mediaAssetId(const QByteArray& data);
bool validateAsset(const MediaAsset& asset, QString* why);

// ---- Áudio em faixas e clipes --------------------------------------------------------------------------------------
// Tempo: a animação começa em 0; o quadro i começa em (soma das exposições antes dele) / FPS. Um clipe começa no início
// do quadro `startFrame` MAIS `offsetUs` (ajuste fino, para alinhar uma fala ao milissegundo) e toca o trecho
// [trimStartUs, trimEndUs) do arquivo. Ancorar no quadro faz o som acompanhar o desenho quando as exposições mudam.
enum class VolumeCurve : quint8 { Linear = 0, Smooth, Hold };
QString volumeCurveName(VolumeCurve curve);
std::optional<VolumeCurve> volumeCurveFromName(const QString& name);

struct VolumeKey {
    qint64 timeUs = 0;  // relativo ao início do clipe
    float gain = 1.f;   // 0..1 (0% a 100%)
    VolumeCurve curve = VolumeCurve::Linear; // como chega ao PRÓXIMO keyframe
    friend bool operator==(const VolumeKey&, const VolumeKey&) = default;
};

struct AudioClip {
    static constexpr qint64 kMinLengthUs = 50'000;
    static constexpr float kMaxGain = 2.f; // 200%
    static constexpr int kMaxKeys = 256;
    static constexpr qint64 kMaxOffsetUs = 10LL * 60 * 1'000'000;
    static constexpr int kMaxNameLength = 200;

    quint64 id = 0;
    quint64 laneId = 0;
    QString assetId;
    QString name; // opcional: vazio = nome do ativo
    int startFrame = 0;
    qint64 offsetUs = 0;
    qint64 trimStartUs = 0;
    qint64 trimEndUs = 0;
    float gain = 1.f;
    qint64 fadeInUs = 0;
    qint64 fadeOutUs = 0;
    QList<VolumeKey> keys; // em ordem de tempo
    quint64 groupId = 0;   // 0 = sem grupo; clipes do mesmo grupo se movem juntos

    qint64 lengthUs() const { return trimEndUs - trimStartUs; }
    friend bool operator==(const AudioClip&, const AudioClip&) = default;
};

struct AudioLane {
    static constexpr int kMaxLanes = 32;
    static constexpr float kMaxVolume = 2.f;
    static constexpr int kMaxNameLength = 80;

    quint64 id = 0;
    QString name;
    float volume = 1.f;
    bool muted = false;
    bool solo = false;
    bool locked = false;  // não aceita edição dos clipes
    bool visible = true;  // aparece na timeline (oculta continua tocando)
    QString group;        // grupo de faixas relacionadas ("" = sem grupo)

    friend bool operator==(const AudioLane&, const AudioLane&) = default;
};

// Ids de faixas, clipes e grupos: 1..2^40 (exatos como número JSON, com folga para ir alocando).
inline constexpr quint64 kMaxAudioId = quint64(1) << 40;

struct AudioArrangement {
    static constexpr int kMaxClips = 4096;
    QList<AudioLane> lanes; // de cima para baixo
    QList<AudioClip> clips;
    bool isEmpty() const { return clips.isEmpty(); }
    friend bool operator==(const AudioArrangement&, const AudioArrangement&) = default;
};

// Ganho do clipe no instante t (relativo ao início do clipe): ganho × keyframes × fade in × fade out. Fora do clipe: 0.
float clipGainAt(const AudioClip& clip, qint64 tUs);
// Faixas que tocam: sem mudo e, se alguma faixa está em solo, só as em solo.
bool laneAudible(const AudioArrangement& arrangement, const AudioLane& lane);
// `assets` resolve os ids; valida referências, limites e ids únicos.
bool validateArrangement(const AudioArrangement& arrangement, const QList<MediaAsset>& assets, QString* why);

// ---- Imagem e vídeo em camadas -------------------------------------------------------------------------------------
// Uma camada de imagem ou de vídeo mostra o ativo inteiro (ou o recorte), transformado, sem virar desenho: o arquivo
// original fica intacto e qualquer ajuste pode ser refeito. Imagem: visível de `startFrame` por `frameCount` quadros
// (0 = até o fim). Vídeo: começa no início de `startFrame` e toca o trecho [trimStartUs, trimEndUs).
enum class LayerContent : quint8 { Drawing = 0, Image, Video };
QString layerContentName(LayerContent content);
std::optional<LayerContent> layerContentFromName(const QString& name);

struct MediaPlacement {
    static constexpr double kMinScale = 0.01;
    static constexpr double kMaxScale = 100.0;
    QString assetId;
    int startFrame = 0;
    int frameCount = 0;
    qint64 trimStartUs = 0;
    qint64 trimEndUs = 0;
    double x = 0;        // centro do recorte no Stage, em pixels do projeto
    double y = 0;
    double scaleX = 1.0; // 1 = tamanho original da mídia em pixels
    double scaleY = 1.0;
    double rotation = 0; // graus, sentido horário
    bool flipH = false;  // espelhada (antes de girar)
    bool flipV = false;
    QRectF crop = QRectF(0, 0, 1, 1); // recorte, normalizado na mídia
    // O quadro `frameIndex` mostra esta mídia? (imagem e vídeo: de startFrame por frameCount quadros; 0 = até o fim)
    bool visibleAt(int frameIndex) const { return frameIndex >= startFrame && (frameCount <= 0 || frameIndex < startFrame + frameCount); }
    friend bool operator==(const MediaPlacement&, const MediaPlacement&) = default;
};

} // namespace flippad
