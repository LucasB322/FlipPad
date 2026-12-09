#pragma once
#include <QPoint>
#include <QRect>
#include <QSize>

namespace flippad {

// Limites configuráveis da área de trabalho (Stage + Backstage). A expansão é a margem de cada lado, em múltiplos do
// tamanho do Stage (0 = sem Backstage). Tetos duros evitam consumo excessivo de memória (um raster do tamanho da
// área de trabalho custa 4 bytes por pixel): a margem é reduzida até caber nos dois tetos. Sempre contém o Stage.
struct WorkspaceLimits {
    static constexpr double kMaxExpansion = 4.0;
    static constexpr int kDefaultMaxSide = 8192;
    static constexpr qint64 kDefaultMaxPixels = 40'000'000; // ~160 MB por raster do tamanho da área de trabalho

    double expansion = 1.0;
    int maxSide = kDefaultMaxSide;
    qint64 maxPixels = kDefaultMaxPixels;

    // A área de trabalho (em coordenadas do quadro; a origem fica negativa quando há margem).
    QRect workspaceFor(QSize stage) const;

    // Desloca um desenho (caixa `bounds`) por `delta` sem deixá-lo ir mais para fora da área de trabalho do que já está:
    // dentro dela, ele fica dentro; se já estava parcialmente fora (limite reduzido depois), pode voltar à vontade.
    static QPoint clampMove(const QRect& bounds, const QRect& workspace, QPoint delta);
};

} // namespace flippad
