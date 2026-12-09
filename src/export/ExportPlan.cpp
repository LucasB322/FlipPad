#include "export/ExportPlan.h"

#include <algorithm>
#include <cmath>

namespace flippad {

QList<PlanStep> buildPlan(const QList<int>& holds, ExportPlayback playback, bool loops)
{
    QList<PlanStep> plan;
    const int n = int(holds.size());
    const auto hold = [&](int i) { return std::max(1, holds.at(i)); };
    for (int i = 0; i < n; ++i)
        plan.append({i, hold(i), false});
    if (playback == ExportPlayback::PingPong && n > 1) {
        const int last = loops ? 1 : 0;
        for (int i = n - 2; i >= last; --i)
            plan.append({i, hold(i), true});
    }
    return plan;
}

int planTicks(const QList<PlanStep>& plan)
{
    int total = 0;
    for (const PlanStep& s : plan)
        total += s.ticks;
    return total;
}

QList<int> gifDelaysCs(const QList<PlanStep>& plan, const QList<FrameId>& frameIds, int fps, GifTiming timing,
                       const QHash<FrameId, int>& customMs, int defaultMs, int* clamped)
{
    QList<int> out;
    out.reserve(plan.size());
    double endMs = 0;
    qint64 emittedCs = 0;
    int adjusted = 0;
    for (const PlanStep& s : plan) {
        double ms = s.ticks * 1000.0 / std::max(1, fps);
        if (timing == GifTiming::Custom) {
            const FrameId id = s.frame >= 0 && s.frame < frameIds.size() ? frameIds.at(s.frame) : kInvalidFrameId;
            ms = std::max(1, customMs.value(id, defaultMs));
        }
        endMs += ms;
        qint64 cs = std::llround(endMs / 10.0) - emittedCs;
        if (cs < GifSettings::kMinDelayCs) {
            cs = GifSettings::kMinDelayCs;
            ++adjusted;
        }
        cs = std::min<qint64>(cs, 65535);
        emittedCs += cs;
        out << int(cs);
    }
    if (clamped)
        *clamped = adjusted;
    return out;
}

} // namespace flippad
