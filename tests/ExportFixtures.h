#pragma once
// Apoio aos testes de exportação (V.3 fase 8): projetos com quadros fáceis de reconhecer no arquivo final (um bloco de
// cor diferente por quadro, numa posição diferente) e uma faixa de áudio com um "clique" num instante conhecido.
#include <cmath>
#include <algorithm>

#include <QImage>
#include <QPainter>

#include "AudioFixtures.h"
#include "domain/AnimationDocument.h"
#include "drawing/StrokeRenderer.h"
#include "export/ExportPipeline.h"
#include "media/AudioCodec.h"

namespace flippad::testing {

inline QColor frameColor(int i)
{
    static const QColor colors[] = {QColor(230, 30, 30), QColor(30, 160, 40), QColor(30, 60, 230), QColor(240, 200, 20),
                                    QColor(150, 40, 200), QColor(20, 200, 200), QColor(250, 120, 0), QColor(90, 90, 90)};
    return colors[i % 8];
}

// Pinta `rect` com `color` (pixels prontos, sem suavização) no quadro `frame` da camada de cima (ou `layer`).
inline void fillRect(AnimationDocument& doc, int frame, const QRect& rect, const QColor& color, LayerId layer = kInvalidLayerId)
{
    if (layer == kInvalidLayerId)
        layer = doc.layerAt(doc.layerCount() - 1).id;
    QImage img(rect.size(), QImage::Format_ARGB32_Premultiplied);
    img.fill(color);
    Stroke s;
    s.id = doc.allocateStrokeId();
    s.brush.tool = ToolType::Fill;
    s.brush.engine = BrushEngine::Dab;
    s.patch = StrokeRenderer::makePatch(img, rect.topLeft(), rect);
    const FrameId id = doc.frameAt(frame).id();
    const CelPtr cel = doc.frameAt(frame).cel(layer);
    doc.setCel(id, layer, cel ? cel->withStroke(doc.allocateContentId(), std::move(s)) : CelContent::create(doc.allocateContentId(), {s}));
}

// Quadro i: bloco da cor i em x = 8 + 24*i (assim cada quadro é reconhecível pela cor E pela posição).
inline void markFrames(AnimationDocument& doc, int blockSize = 16)
{
    for (int i = 0; i < doc.frameCount(); ++i)
        fillRect(doc, i, QRect(8 + 24 * i, 8, blockSize, blockSize), frameColor(i));
}

struct ExportDoc {
    AnimationDocument doc;

    ExportDoc(QSize canvas, int frames, int fps = 12)
        : doc(settingsFor(canvas, fps), frames)
    {
    }
    static AnimationSettings settingsFor(QSize canvas, int fps)
    {
        AnimationSettings s;
        s.canvasWidth = canvas.width();
        s.canvasHeight = canvas.height();
        s.framesPerSecond = fps;
        return s;
    }
    LayerId topLayer() const { return doc.layerAt(doc.layerCount() - 1).id; }
    void fill(int frame, const QRect& rect, const QColor& color, LayerId layer = kInvalidLayerId) { fillRect(doc, frame, rect, color, layer); }
    void markFrames(int blockSize = 16) { testing::markFrames(doc, blockSize); }
    ExportSnapshot snapshot() const
    {
        ExportSnapshot s;
        s.settings = doc.settings();
        s.scene = doc.scene();
        s.currentFrame = doc.currentIndex();
        return s;
    }
};

// WAV 48 kHz estéreo de `seconds` com silêncio e um pulso (meio quadrado, amplitude alta) de 5 ms em `clickAt` segundos.
inline QByteArray clickWav(double seconds, double clickAt, int rate = 48000)
{
    media::PcmAudio pcm;
    pcm.sampleRate = rate;
    pcm.channels = 2;
    const qint64 frames = qint64(std::llround(seconds * rate));
    pcm.samples.assign(size_t(frames * 2), 0);
    const qint64 at = qint64(std::llround(clickAt * rate));
    for (qint64 i = at; i < std::min(frames, at + rate / 200); ++i) {
        pcm.samples[size_t(i * 2)] = 24000;
        pcm.samples[size_t(i * 2 + 1)] = 24000;
    }
    return media::encodeWav(pcm);
}

inline AudioTrack trackFromWav(const QByteArray& wav, double seconds, int startFrame)
{
    AudioTrack t;
    t.name = QStringLiteral("clique.wav");
    t.format = QStringLiteral("wav");
    t.data = wav;
    t.durationUs = qint64(std::llround(seconds * 1e6));
    t.trimStartUs = 0;
    t.trimEndUs = t.durationUs;
    t.startFrame = startFrame;
    t.volume = 1.f;
    return t;
}

// Primeiro índice (em quadros de áudio) com amplitude acima de `threshold`; -1 se não houver.
inline qint64 firstLoudFrame(const qint16* interleaved, qint64 frames, int channels, int threshold = 8000)
{
    for (qint64 i = 0; i < frames; ++i)
        for (int c = 0; c < channels; ++c)
            if (std::abs(int(interleaved[i * channels + c])) > threshold)
                return i;
    return -1;
}

inline int colorDistance(QRgb a, QRgb b)
{
    return std::max({std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)), std::abs(qBlue(a) - qBlue(b))});
}

} // namespace flippad::testing
