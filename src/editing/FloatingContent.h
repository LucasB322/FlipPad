#pragma once
#include <QImage>
#include <QTransform>

#include "domain/Layer.h"
#include "drawing/CelRaster.h"
#include "editing/SelectionMask.h"

namespace flippad {

// Conteúdo selecionado "solto" para transformar (V.3 fase 5). Guarda o desenho da célula dividido em dois:
//   - buraco: o desenho SEM a seleção (pixel × (1 − cobertura));
//   - flutuante: só a seleção (pixel × cobertura), recortado ao menor retângulo com tinta.
// Nada disso muda o documento: a pré-visualização e a confirmação usam compose() sobre os pixels ORIGINAIS, então
// arrastar, girar e escalar várias vezes antes de confirmar reamostra o desenho uma vez só.
class FloatingSelection {
public:
    FloatingSelection() = default;
    FloatingSelection(const CelRaster& base, const SelectionMask& mask, const QRect& limit);
    // V.3 fase 7: imagem IMPORTADA solta sobre o desenho `base` (que pode ser vazio): o conteúdo flutuante é a imagem
    // inteira (com a transparência dela), na origem (0,0) do quadro; nada do desenho é tirado. compose() = desenho +
    // imagem transformada por cima.
    static FloatingSelection placing(const CelRaster& base, const QImage& image, const QRect& limit);

    bool isEmpty() const { return sourceRect_.isEmpty(); }
    QRect sourceRect() const { return sourceRect_; }    // onde está o conteúdo selecionado (no quadro)
    bool coversWholeContent() const { return whole_; }  // toda a tinta da célula está 100% selecionada
    // Resultado com a transformação `m` (do quadro para o quadro): buraco + flutuante transformado, recortado a `limit`.
    // O raster cobre exatamente a área que muda (onde a seleção saiu e onde ela chegou).
    CelRaster compose(const QTransform& m) const;
    QRect affectedRect(const QTransform& m) const;

private:
    CelRaster base_;
    QImage hole_;      // do tamanho do raster original
    QImage floating_;  // do tamanho de sourceRect_
    QRect sourceRect_;
    QRect holeChanged_; // onde o buraco difere do original
    QRect limit_;
    bool whole_ = false;
};

// `base` com `part` por cima, substituindo exatamente o retângulo de `part` (pré-visualização da célula inteira).
CelRaster pasted(const CelRaster& base, const CelRaster& part);

// Filtros DENTRO da seleção: resultado = original + (filtrado − original) × cobertura. Fora da seleção, o pixel original
// exato; dentro, o filtro lê também a vizinhança (um desfoque puxa as cores de perto). Devolve o raster da área da
// seleção (recortada a `limit`), pronto para virar pixels gravados.
CelRaster filterWithinSelection(const CelRaster& base, const SelectionMask& mask, const QList<LayerEffect>& effects, const QRect& limit);

} // namespace flippad
