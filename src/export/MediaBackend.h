#pragma once
#include <atomic>
#include <memory>
#include <optional>

#include <QImage>
#include <QList>
#include <QSize>
#include <QString>

#include "export/ExportSettings.h"
#include "media/AudioCodec.h"

namespace flippad {

// Porta para codificação de VÍDEO e decodificação de áudio comprimido (V.3 fase 8). O motor de exportação só conhece
// esta interface; a implementação com FFmpeg mora no módulo "ffmpeg" (único lugar que inclui cabeçalhos da libav*) e
// pode faltar numa compilação: sem backend, a interface simplesmente não oferece vídeo.

struct VideoEncoderInfo {
    VideoCodec codec = VideoCodec::H264;
    QString encoder;      // nome do encoder escolhido (ex.: "libx264", "h264_videotoolbox")
    QString label;        // para a interface (ex.: "H.264 (libx264)")
    bool hardware = false;
    bool alpha = false;   // consegue gravar canal alfa (ProRes 4444; HEVC com alfa da Apple)
    QList<ProResProfile> profiles; // só ProRes
};

struct MediaCapabilities {
    QString backend;      // "FFmpeg 6.1.1 (libavcodec 60.31.102)"
    QList<VideoEncoderInfo> video;     // só os encoders que ABRIRAM de verdade nesta máquina (o preferido de cada codec)
    QStringList workingEncoders;       // todos os candidatos que abriram (diagnóstico)
    QStringList rejectedEncoders;      // existem na biblioteca mas NÃO abriram aqui (ex.: NVENC sem placa): nunca oferecidos
    QList<VideoContainer> containers;
    bool aac = false;
    QString aacEncoder;
    bool pcm = false;
    QStringList decodableAudio;        // formatos de áudio que o backend decodifica (mp3, mp2, flac, aac, m4a, ac3, caf)

    const VideoEncoderInfo* encoderFor(VideoCodec codec) const
    {
        for (const VideoEncoderInfo& e : video)
            if (e.codec == codec)
                return &e;
        return nullptr;
    }
    // Combinação aceita pelo contêiner (consultado no próprio muxer) E pela política do FlipPad:
    // MP4 = H.264/HEVC + AAC; MOV = H.264/HEVC/ProRes + AAC/PCM.
    bool supports(VideoContainer container, VideoCodec codec) const;
    bool supports(VideoContainer container, VideoCodec codec, AudioCodec audio) const;
    QList<std::pair<VideoContainer, VideoCodec>> combos; // preenchido pelo backend (consulta ao muxer)
    QList<std::pair<VideoContainer, AudioCodec>> audioCombos;
};

struct VideoEncodeParams {
    QString path;
    VideoContainer container = VideoContainer::Mp4;
    VideoCodec codec = VideoCodec::H264;
    QString encoder;
    ProResProfile proresProfile = ProResProfile::Hq;
    ExportQuality quality = ExportQuality::High;
    QSize size;
    int fps = 12;
    bool alpha = false;
    AudioCodec audio = AudioCodec::None;
    int sampleRate = 48000;
    int channels = 2;
};

// Um arquivo sendo gravado. Uso: open -> (writeVideo | writeAudio)* -> finish; abort em qualquer ponto descarta.
class MediaWriter {
public:
    virtual ~MediaWriter() = default;
    virtual bool open(const VideoEncodeParams& params, QString* error) = 0;
    // Quadro do tamanho de `params.size`, ARGB32 NÃO pré-multiplicado (alfa reto), um por tick (CFR).
    virtual bool writeVideo(const QImage& frame, QString* error) = 0;
    // Amostras intercaladas de 16 bits na taxa/canais de `params`; podem chegar em qualquer tamanho.
    virtual bool writeAudio(const qint16* interleaved, qint64 frames, QString* error) = 0;
    virtual bool finish(QString* error) = 0;
    virtual void abort() = 0;
};

// O que uma leitura independente do arquivo encontrou (validação da saída).
struct MediaProbe {
    bool ok = false;
    QString error;
    QString container;   // "mov,mp4,m4a,3gp,3g2,mj2"
    QString videoCodec;  // "h264", "hevc", "prores"
    QString pixelFormat; // "yuv420p", "yuva444p10le", ...
    bool alpha = false;
    QSize size;
    double fps = 0;
    qint64 videoFrames = 0; // pacotes de vídeo contados (lendo o arquivo inteiro)
    double videoSeconds = 0;
    QString audioCodec;  // "aac", "pcm_s16le" ou vazio
    int sampleRate = 0;
    int channels = 0;
    double audioSeconds = 0;
};

class MediaBackend {
public:
    virtual ~MediaBackend() = default;
    virtual const MediaCapabilities& capabilities() = 0; // calculado uma vez (abre cada encoder candidato)
    virtual std::unique_ptr<MediaWriter> createWriter() = 0;
    virtual MediaProbe probe(const QString& path) = 0;
    // Decodifica um arquivo de áudio inteiro (MP3, FLAC, AAC, M4A, AC3, CAF...) para 16 bits, na taxa e canais originais.
    // `cancel` é conferido a cada pacote (decodificação em segundo plano).
    virtual std::optional<media::PcmAudio> decodeAudio(const QByteArray& data, qint64 maxDurationUs, QString* error,
                                                       const std::atomic<bool>* cancel = nullptr) = 0;
};

} // namespace flippad
