#include "stage/Timecode.h"

#include <algorithm>

namespace flippad {

QString Timecode::toString() const
{
    return QStringLiteral("%1:%2:%3:%4")
        .arg(hours, 2, 10, QLatin1Char('0'))
        .arg(minutes, 2, 10, QLatin1Char('0'))
        .arg(seconds, 2, 10, QLatin1Char('0'))
        .arg(frames, 2, 10, QLatin1Char('0'));
}

Timecode timecodeFromTicks(qint64 ticks, int fps)
{
    fps = std::max(1, fps);
    ticks = std::max<qint64>(0, ticks);
    Timecode t;
    t.frames = int(ticks % fps);
    const qint64 totalSeconds = ticks / fps;
    t.seconds = int(totalSeconds % 60);
    t.minutes = int((totalSeconds / 60) % 60);
    t.hours = int(totalSeconds / 3600);
    return t;
}

qint64 ticksBefore(const AnimationDocument& doc, int frameIndex)
{
    qint64 ticks = 0;
    const int end = std::clamp(frameIndex, 0, doc.frameCount());
    for (int i = 0; i < end; ++i)
        ticks += doc.frameAt(i).holdCount();
    return ticks;
}

Timecode timecodeOfFrame(const AnimationDocument& doc, int frameIndex)
{
    return timecodeFromTicks(ticksBefore(doc, frameIndex), doc.settings().framesPerSecond);
}

} // namespace flippad
