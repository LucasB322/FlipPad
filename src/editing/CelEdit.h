#pragma once
#include <functional>

#include <QTransform>

#include "domain/CelContent.h"
#include "domain/Layer.h"
#include "drawing/CelRaster.h"
#include "editing/SelectionMask.h"

namespace flippad {

// Confirmação de uma edição numa célula (V.3 fase 5): produz o NOVO conteúdo imutável; o original não muda (o histórico
// guarda os dois). Ids novos vêm do documento.
struct EditIds {
    std::function<ContentId()> content;
    std::function<StrokeId()> stroke;
};

enum class EditPath { Unchanged, Vector, Pixels };

struct CelEdit {
    CelPtr content;
    EditPath path = EditPath::Unchanged;
};

// Transformar a parte selecionada de uma célula por `m` (do quadro para o quadro).
//   - Vetorial (qualidade máxima, sem reamostrar): quando a seleção pega TODA a tinta da célula, `m` é uma semelhança
//     (mover, girar, escala uniforme, espelhar) e o resultado cabe na área de trabalho — os traços são refeitos na nova
//     posição, com a nova largura.
//   - Por pixels: nos outros casos (seleção parcial, escala livre...). Grava o resultado (buraco + seleção transformada,
//     reamostrada UMA vez a partir do original) como pixels prontos, só na área que muda. Fora da seleção, nada muda.
// `raster` é o raster atual da célula em resolução cheia; `limit` é a área de trabalho (Stage + Backstage).
CelEdit transformCel(const CelPtr& cel, const CelRaster& raster, const SelectionMask& mask, const QTransform& m, const QRect& limit,
                     const EditIds& ids);

// Filtros dentro da seleção (pixels prontos na área da seleção).
CelEdit filterCel(const CelPtr& cel, const CelRaster& raster, const SelectionMask& mask, const QList<LayerEffect>& effects,
                  const QRect& limit, const EditIds& ids);

// "Aplicar definitivamente" a cadeia de efeitos de uma camada: grava a saída dos efeitos como pixels prontos.
CelEdit bakeEffects(const CelPtr& cel, const CelRaster& raster, const QList<LayerEffect>& effects, const QRect& limit, const EditIds& ids);

// Acrescenta `result` como pixels prontos (substituem exatamente o retângulo do raster). Base das três acima.
CelPtr withPixels(const CelPtr& cel, const CelRaster& result, const EditIds& ids);

} // namespace flippad
