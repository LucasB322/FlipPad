#pragma once
#include <QHash>
#include <QList>

#include "domain/Ids.h"
#include "export/ExportSettings.h"

namespace flippad {

// A ordem em que os quadros do projeto saem no arquivo (V.3 fase 8). Cada passo é um quadro do projeto com a duração
// dele em ticks (1/FPS); `reversed` marca a volta do Ping Pong.
struct PlanStep {
    int frame = 0;
    int ticks = 1;
    bool reversed = false;
    friend bool operator==(const PlanStep&, const PlanStep&) = default;
};

// One Shot: 0, 1, ..., n-1.
// Ping Pong: ida e volta SEM repetir o quadro da ponta: 0..n-1 e depois n-2..1. Se a saída NÃO recomeça sozinha
// (vídeo, sequência, GIF sem laço), a volta termina no primeiro quadro: n-2..0 (assim o arquivo acaba onde começou).
// Num laço (GIF repetindo) o quadro 0 não é repetido no fim, porque o laço já volta para ele: a costura não "engasga".
// Cada passo mantém a exposição (hold) do quadro, também na volta.
QList<PlanStep> buildPlan(const QList<int>& holds, ExportPlayback playback, bool loops);
int planTicks(const QList<PlanStep>& plan);

// Durações do GIF em CENTÉSIMOS (a unidade do formato), por passo. Automática: ticks/FPS. Personalizada: o valor em ms do
// quadro do projeto (`customMs`, por FrameId) ou `defaultMs`. O arredondamento é pelo tempo ACUMULADO (o erro nunca se
// soma ao longo do arquivo), e cada passo fica com pelo menos GifSettings::kMinDelayCs (`clamped` conta os ajustados).
QList<int> gifDelaysCs(const QList<PlanStep>& plan, const QList<FrameId>& frameIds, int fps, GifTiming timing,
                       const QHash<FrameId, int>& customMs, int defaultMs, int* clamped = nullptr);

} // namespace flippad
