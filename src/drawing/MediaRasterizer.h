#pragma once
#include <functional>
#include <memory>
#include <mutex>

#include <QHash>
#include <QImage>
#include <QList>
#include <QTransform>

#include "domain/Layer.h"
#include "domain/Media.h"
#include "drawing/CelRaster.h"

namespace flippad {

// Fonte de quadros de vídeo (o adaptador FFmpeg, na camada app). A imagem do instante `timeUs` do arquivo, com no
// máximo `maxSide` pixels no lado maior; nula = indisponível (sem decodificador neste aparelho, arquivo estragado...).
// Chamada da thread da interface e das threads da exportação: a implementação protege o próprio estado.
class VideoFrameSource {
public:
    virtual ~VideoFrameSource() = default;
    virtual QImage frameAt(const MediaAsset& asset, qint64 timeUs, int maxSide) = 0;
};

// Desenha camadas de IMAGEM e de VÍDEO (Mega Update) como um raster comum: o resto da composição (opacidade, mesclagem,
// efeitos, máscaras, onion skin, exportação) trata a mídia igual ao desenho. A imagem é decodificada uma vez e guardada
// (reduzida se passar de kMaxSide no lado maior); a colocação — posição, escala, rotação, espelho e recorte — é
// aplicada ao montar o raster. O arquivo original nunca muda.
class MediaRasterizer {
public:
    static constexpr int kMaxSide = 4096;
    explicit MediaRasterizer(qint64 budgetBytes = 384LL * 1024 * 1024);

    void setVideoSource(std::shared_ptr<VideoFrameSource> source);
    bool hasVideoSource() const;
    // Quem cria a fonte de vídeo quando um rasterizador precisa de uma (o app instala a do FFmpeg, se a compilação tem;
    // sem ela, camadas de vídeo ficam vazias e a interface avisa). Cada rasterizador cria a sua (threads separadas).
    using VideoSourceFactory = std::function<std::shared_ptr<VideoFrameSource>()>;
    static void setDefaultVideoSourceFactory(VideoSourceFactory factory);
    static bool videoSupported(); // há uma fábrica instalada
    // O raster da camada. `mediaTimeUs`: para vídeo, o instante do ARQUIVO (o chamador calcula pelo quadro); ignorado
    // para imagem. `scale`: escala do raster (1 = pixels do projeto; miniaturas usam menos). `limit`: até onde o raster
    // pode ir, em pixels do projeto (área de trabalho). Nulo = nada a mostrar.
    CelRaster raster(const Layer& layer, const MediaAsset& asset, qint64 mediaTimeUs, double scale, const QRect& limit);
    // A imagem decodificada de um ativo de imagem (orientação EXIF aplicada); nula se não decodifica.
    QImage image(const MediaAsset& asset);
    // O quadro de um vídeo naquele instante (nulo sem fonte de vídeo).
    QImage videoFrame(const MediaAsset& asset, qint64 timeUs);
    // Matriz que leva pixels da imagem DECODIFICADA (tamanho `decoded`) para o quadro do projeto. `original` = tamanho
    // da mídia no arquivo (a escala da colocação é relativa a ele).
    static QTransform placementMatrix(const MediaPlacement& m, QSize original, QSize decoded);
    // O recorte em pixels da imagem decodificada.
    static QRectF cropRect(const MediaPlacement& m, QSize decoded);
    void clear();

private:
    struct Entry {
        QByteArray key;
        CelRaster raster;
        qint64 bytes = 0;
    };
    QImage decodedFor(const MediaAsset& asset, qint64 timeUs);
    mutable std::mutex mutex_;
    std::shared_ptr<VideoFrameSource> video_;
    QHash<QString, QImage> images_;   // ativo de imagem -> decodificada
    QList<Entry> rasters_;            // do mais antigo ao mais recente
    qint64 budget_;
    qint64 bytes_ = 0;
};

} // namespace flippad
