#pragma once
#include <QString>

#include "domain/AnimationDocument.h"

namespace flippad {

// Timecode HH:MM:SS:FF. O "tempo" de um quadro é a soma das durações (hold, em ticks de 1/fps) dos quadros anteriores;
// FF é o tick dentro do segundo (0 .. fps-1), como num timecode de vídeo de taxa inteira. Sem estado: dá para testar à vontade.
struct Timecode {
    int hours = 0;
    int minutes = 0;
    int seconds = 0;
    int frames = 0;
    QString toString() const; // "HH:MM:SS:FF" (horas crescem além de 2 dígitos se preciso)
};

Timecode timecodeFromTicks(qint64 ticks, int fps);
qint64 ticksBefore(const AnimationDocument& doc, int frameIndex); // duração acumulada dos quadros anteriores
Timecode timecodeOfFrame(const AnimationDocument& doc, int frameIndex);

} // namespace flippad
