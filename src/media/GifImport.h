#pragma once
#include <atomic>
#include <functional>

#include <QImage>
#include <QList>
#include <QRect>
#include <QSize>
#include <QString>

#include "media/FileProbe.h"

namespace flippad::media {

// Estrutura de um GIF, lida SEM decodificar pixels (só os blocos): tamanho lógico, quadros, durações, descarte e
// repetição. Usada para avisar antes de importar (quadros, duração total, memória) e para as durações dos quadros.
struct GifFrameInfo {
    int delayMs = 100;      // já normalizada (veja normalizedDelayMs)
    int rawDelayCs = 0;     // como está no arquivo, em centésimos de segundo
    int disposal = 0;       // 0/1 = manter, 2 = limpar para o fundo, 3 = restaurar o anterior
    bool transparent = false;
    QRect rect;             // área do quadro dentro da tela lógica
};

struct GifInfo {
    QSize size;
    QList<GifFrameInfo> frames;
    int loopCount = -1;     // -1 = sem bloco de repetição; 0 = para sempre
    QString error;          // estrutura inválida (o que veio antes do problema continua em `frames`)
    bool ok() const { return error.isEmpty() && !frames.isEmpty() && !size.isEmpty(); }
    qint64 totalMs() const;
};

// Duração de 0 ou 1 centésimo: os navegadores mostram cada quadro por 100 ms, e o FlipPad faz igual (é o que o autor
// do GIF viu ao criá-lo).
int normalizedDelayMs(int rawDelayCs);
GifInfo scanGif(const QByteArray& data, int maxFrames = 2000);

// Durações -> exposições (ticks de FPS) preservando ao máximo o tempo original: as fronteiras são arredondadas pelo
// tempo ACUMULADO (o erro não se soma quadro a quadro). Cada quadro fica ao menos 1 tick; se um quadro dura menos que
// um tick, a animação fica mais longa (`stretched` conta quantos) e `suggestedFps` diz que FPS evitaria isso.
struct HoldPlan {
    QList<int> holds;
    qint64 sourceMs = 0;    // duração original
    qint64 resultMs = 0;    // duração no FlipPad
    int maxErrorMs = 0;     // maior diferença no início de um quadro
    int stretched = 0;      // quadros mais curtos que um tick
    int suggestedFps = 0;   // FPS (até 60) em que todo quadro tem ao menos 1 tick; 0 = o atual já serve
};
HoldPlan planHolds(const QList<int>& delaysMs, int fps);

// Decodifica os quadros JÁ COMPOSTOS (cada um é a imagem inteira como aparece na tela, respeitando descarte e
// transparência), reduzidos/ampliados para `targetSize`. Para no meio se `cancel` virar true. `onFrame` recebe cada
// quadro (ARGB32 pré-multiplicado) e a duração; devolver false também para. Devolve a mensagem de erro (vazia = ok).
QString decodeGifFrames(const QString& path, QSize targetSize, const std::atomic<bool>* cancel,
                        const std::function<bool(int index, const QImage& frame, int delayMs)>& onFrame,
                        const ImportLimits& limits = {});

} // namespace flippad::media
