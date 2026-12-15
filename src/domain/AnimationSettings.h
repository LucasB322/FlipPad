#pragma once
#include <optional>

#include <QString>
#include <QtGlobal>

namespace flippad {

// Como a reprodução termina: para no último quadro, recomeça do primeiro ou volta de trás para frente.
enum class PlaybackMode : quint8 { OneShot = 0, Loop, PingPong };

inline QString playbackModeName(PlaybackMode mode)
{
    return mode == PlaybackMode::OneShot ? QStringLiteral("oneshot") : mode == PlaybackMode::PingPong ? QStringLiteral("pingpong")
                                                                                                     : QStringLiteral("loop");
}

inline std::optional<PlaybackMode> playbackModeFromName(const QString& name)
{
    if (name == QLatin1String("oneshot")) return PlaybackMode::OneShot;
    if (name == QLatin1String("loop")) return PlaybackMode::Loop;
    if (name == QLatin1String("pingpong")) return PlaybackMode::PingPong;
    return std::nullopt;
}

struct AnimationSettings {
    static constexpr int kMinFps = 1;
    static constexpr int kMaxFps = 60;
    static constexpr int kMinCanvasSide = 16;
    static constexpr int kMaxCanvasSide = 4096;

    int canvasWidth = 960;
    int canvasHeight = 540;
    int framesPerSecond = 12;
    PlaybackMode playbackMode = PlaybackMode::Loop;

    // Força valores válidos (o documento sempre trabalha com configurações sãs).
    AnimationSettings sanitized() const
    {
        AnimationSettings s = *this;
        s.canvasWidth = qBound(kMinCanvasSide, s.canvasWidth, kMaxCanvasSide);
        s.canvasHeight = qBound(kMinCanvasSide, s.canvasHeight, kMaxCanvasSide);
        s.framesPerSecond = qBound(kMinFps, s.framesPerSecond, kMaxFps);
        return s;
    }
};

} // namespace flippad
