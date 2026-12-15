#pragma once
#include <memory>

#include <QByteArray>
#include <QImage>
#include <QString>

#include "drawing/MediaRasterizer.h"

namespace flippad {

// Vídeo pelo FFmpeg (Mega Update, Parte 1): ler os quadros de um MP4/MOV que está na MEMÓRIA (o arquivo original fica
// dentro do projeto), com a rotação gravada pelo celular aplicada.
struct VideoProbe {
    bool ok = false;
    QString error;
    QString format;        // "mp4" ou "mov"
    QString videoCodec;    // "h264", "hevc", "prores"...
    int width = 0;         // já com a rotação do arquivo (um vídeo em pé de celular fica em pé)
    int height = 0;
    qint64 durationUs = 0;
    double frameRate = 0;
    bool hasAudio = false;
};
VideoProbe probeVideoData(const QByteArray& data);

// Leitor de quadros por TEMPO: o quadro mostrado no instante t (o último que começa até t). Andar para a frente aos
// poucos (tocar, avançar quadro a quadro) não busca de novo; os quadros decodificados por último ficam guardados (~96 MB),
// então voltar quadro a quadro também não; voltar além deles ou pular longe busca no quadro-chave anterior.
class FfmpegVideoReader {
public:
    explicit FfmpegVideoReader(const QByteArray& data);
    ~FfmpegVideoReader();
    FfmpegVideoReader(const FfmpegVideoReader&) = delete;
    FfmpegVideoReader& operator=(const FfmpegVideoReader&) = delete;
    bool ok() const;
    QString error() const;
    QImage frameAt(qint64 timeUs, int maxSide);
    int seekCount() const; // quantas vezes buscou no arquivo (medições e testes)

private:
    struct State;
    std::unique_ptr<State> d_;
};

// A fonte de quadros que a composição usa (tela e exportação): até 4 vídeos abertos ao mesmo tempo, com o último quadro
// de cada guardado. Segura para várias threads (uma trava).
std::shared_ptr<VideoFrameSource> createFfmpegVideoSource();

} // namespace flippad
