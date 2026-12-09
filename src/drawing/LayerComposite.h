#pragma once
#include <functional>
#include <optional>

#include <QHash>
#include <QList>
#include <QPainter>

#include "domain/Layer.h"
#include "drawing/CelRaster.h"

namespace flippad {

// Composição de uma camada sobre o que está abaixo dela (vista, miniaturas, exportação e conta-gotas usam a mesma).
inline QPainter::CompositionMode compositionModeFor(LayerBlend blend)
{
    switch (blend) {
    case LayerBlend::Normal: return QPainter::CompositionMode_SourceOver;
    case LayerBlend::Multiply: return QPainter::CompositionMode_Multiply;
    case LayerBlend::Screen: return QPainter::CompositionMode_Screen;
    case LayerBlend::Overlay: return QPainter::CompositionMode_Overlay;
    case LayerBlend::Darken: return QPainter::CompositionMode_Darken;
    case LayerBlend::Lighten: return QPainter::CompositionMode_Lighten;
    case LayerBlend::Add: return QPainter::CompositionMode_Plus;
    }
    return QPainter::CompositionMode_SourceOver;
}

// O que pintar de uma camada: o raster JÁ com efeitos e máscara, com a opacidade e a mesclagem dela.
struct LayerSurface {
    LayerId layer = kInvalidLayerId;
    int index = -1; // posição da camada (0 = fundo)
    CelRaster raster;
    qreal opacity = 1.0;
    QPainter::CompositionMode mode = QPainter::CompositionMode_SourceOver;
};

// Guarda os resultados dos efeitos e das máscaras (são caros e só mudam quando o desenho ou o efeito muda). A chave é
// a identidade da imagem de entrada (QImage::cacheKey, que muda a cada alteração) + os parâmetros. Limite em bytes.
class EffectCache {
public:
    explicit EffectCache(qint64 budgetBytes = 96LL * 1024 * 1024) : budget_(budgetBytes) {}
    CelRaster effects(const CelRaster& in, const QList<LayerEffect>& effects, double scale, const QRect& limit);
    CelRaster masked(const CelRaster& layer, const CelRaster& mask, LayerMask mode);
    // Traço ao vivo (só a vista; V.3 fase 5): a entrada é a mesma imagem sendo pintada e `dirty` é o que mudou nela desde
    // o último pedido da mesma `source`. Com os mesmos efeitos, escala, limite e retângulo de entrada, refaz só a
    // vizinhança de `dirty` (dirty + 2x o alcance da cadeia) sobre o resultado anterior, em vez da camada inteira. Qualquer
    // outra mudança (ou dirty vazio) refaz tudo. Medido: 1920x1080 com desfoque de raio 8, de ~109 ms para ~1 ms por amostra.
    CelRaster effectsLive(quint64 source, const CelRaster& in, const QList<LayerEffect>& effects, double scale, const QRect& limit,
                          const QRect& dirty);
    void resetLive() { live_ = {}; }
    void clear();
    int count() const { return int(entries_.size()); }
    qint64 bytes() const { return bytes_; }

private:
    struct Entry {
        CelRaster raster;
        qint64 bytes = 0;
        quint64 used = 0;
    };
    CelRaster lookup(const QByteArray& key);
    void insert(const QByteArray& key, const CelRaster& raster);
    struct Live {
        quint64 source = 0;
        qint64 inKey = 0;
        QRect inRect;
        QList<LayerEffect> effects;
        double scale = 0;
        QRect limit;
        CelRaster out;
    };
    Live live_;
    qint64 budget_;
    qint64 bytes_ = 0;
    quint64 tick_ = 0;
    QHash<QByteArray, Entry> entries_;
};

// Máscara aplicada a um raster: cada pixel da camada × (alfa | brilho×alfa) do pixel da máscara; fora da máscara = nada.
CelRaster applyMask(const CelRaster& layer, const CelRaster& mask, LayerMask mode);

// As camadas de um quadro na ordem de pintura (do fundo para o topo), já com efeitos e máscaras:
//  - camada oculta não aparece; camada sem desenho não aparece;
//  - Recorte: a camada só aparece onde a camada-base (a primeira sem máscara abaixo dela) tem tinta; base oculta = nada;
//  - Alfa / Luminância: a camada logo abaixo vira máscara e deixa de aparecer sozinha (mesmo se estiver visível).
// `rasterOf` dá o desenho de uma camada naquele quadro (nulo = vazio); `scale` é a escala dos rasters (miniaturas);
// `limit` é até onde um efeito pode espalhar a tinta. `cache` pode ser nulo (calcula sem guardar).
// `liveDirtyOf` (opcional, só a vista): para a camada sendo pintada agora, o que mudou desde a última composição — os
// efeitos dela são refeitos só ali (EffectCache::effectsLive). Sem valor = camada parada (cache normal).
QList<LayerSurface> composeLayers(const QList<Layer>& layers, const std::function<CelRaster(const Layer&)>& rasterOf, double scale,
                                  const QRect& limit, EffectCache* cache,
                                  const std::function<std::optional<QRect>(const Layer&)>& liveDirtyOf = {});

} // namespace flippad
