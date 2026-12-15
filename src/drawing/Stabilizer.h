#pragma once
#include <QList>

#include "domain/Stroke.h"

namespace flippad {

// Estabilização de traço ("linha preguiçosa"): o ponto desenhado persegue a caneta com atraso proporcional à
// intensidade, filtrando o tremor da mão. Os pontos JÁ ESTABILIZADOS são os que entram no traço e no arquivo, então
// refazer o desenho dá exatamente o mesmo resultado (a estabilização não precisa ser refeita).
// Ao soltar, `catchUp` completa o caminho até onde a caneta realmente parou.
class Stabilizer {
public:
    void reset(float amount, const StrokePoint& first);
    float amount() const { return amount_; }
    StrokePoint next(const StrokePoint& raw);
    QList<StrokePoint> catchUp() const;

private:
    float amount_ = 0.f;
    StrokePoint smooth_;
    StrokePoint raw_;
};

} // namespace flippad
