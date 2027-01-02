// Ferramenta de desenvolvimento: a folha de amostras da coleção Papercraft, desenhada pelo motor de verdade.
//
//   papercraft_pinceis --out pinceis.png [--colunas 2] [--medir]
//
// Cada pincel: um traço com pressão, uma forma pintada para lá e para cá e um contorno fechado. `--medir` mostra quanto
// custa desenhar ao vivo (por amostra da caneta) e refazer cada traço.
#include <QCommandLineParser>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

#include "brushes/BrushCollections.h"
#include "domain/AnimationDocument.h"
#include "drawing/DrawingEngine.h"
#include "drawing/StrokeRenderer.h"
#include "materials/Material.h"
#include "rendering/FrameRenderer.h"

using namespace flippad;

namespace {

constexpr double kPi = 3.14159265358979323846;

Stroke strokeOf(const BrushPreset& p, const QColor& color, const QList<StrokePoint>& points, float width)
{
    Stroke s;
    s.brush = p.settings;
    s.brush.color = color;
    s.brush.width = width;
    s.brush.material.seed = 77;
    s.points = points;
    return s;
}

QList<StrokePoint> wave(QPointF from, double length, double height)
{
    QList<StrokePoint> out;
    for (int i = 0; i <= 90; ++i) {
        const double t = i / 90.0;
        out << StrokePoint{float(from.x() + t * length), float(from.y() + std::sin(t * 2 * kPi) * height), float(0.35 + 0.65 * std::sin(t * kPi)), 0, 0};
    }
    return out;
}

QList<StrokePoint> scribble(QRectF r, double step)
{
    QList<StrokePoint> out;
    bool right = true;
    for (double y = r.top(); y <= r.bottom() + 0.1; y += step, right = !right)
        for (int i = 0; i <= 12; ++i)
            out << StrokePoint{float(right ? r.left() + r.width() * i / 12 : r.right() - r.width() * i / 12), float(y), 1, 0, 0};
    return out;
}

QList<StrokePoint> star(QPointF c, double radius)
{
    QList<StrokePoint> out;
    QPolygonF p;
    for (int i = 0; i <= 10; ++i) {
        const double a = -kPi / 2 + i * kPi / 5, r = i % 2 ? radius * 0.5 : radius;
        p << c + QPointF(std::cos(a) * r, std::sin(a) * r);
    }
    for (int i = 0; i + 1 < p.size(); ++i)
        for (int k = 0; k < 8; ++k) {
            const QPointF q = p[i] + (p[i + 1] - p[i]) * (k / 8.0);
            out << StrokePoint{float(q.x()), float(q.y()), 1, 0, 0};
        }
    return out;
}

// Um projeto de verdade: um personagem de papel de `pieces` peças, redesenhado em `frames` quadros.
void measureProject(const char* label, const std::function<BrushSettings(int)>& brush, int frames, int pieces)
{
    AnimationSettings settings;
    settings.canvasWidth = 1920;
    settings.canvasHeight = 1080;
    AnimationDocument doc(settings, frames);
    DrawingEngine engine(&doc);
    FrameRenderer renderer(&engine);
    QObject::connect(&engine, &DrawingEngine::strokeFinished, &doc,
                     [&doc](quint64 f, quint64 l, const CelPtr&, const CelPtr& after) { doc.setCel(f, l, after); });
    const auto draw = [&](int piece, int frame) {
        engine.setBrush(brush(piece));
        const QList<StrokePoint> path = wave(QPointF(260 + 110 * (piece % 9), 240 + 170 * (piece / 9) + 6 * frame), 380, 70);
        for (int i = 0; i < path.size(); ++i) {
            InputSample s;
            s.position = QPointF(path[i].x, path[i].y);
            s.pressure = path[i].pressure;
            s.hasPressure = true;
            i == 0 ? engine.beginStroke(s) : engine.addSample(s);
            if (i % 2 == 0)
                engine.celRaster(engine.strokeFrameId(), engine.strokeLayerId());
        }
        engine.endStroke();
    };
    for (int f = 0; f < frames; ++f) {
        doc.setCurrentIndex(f);
        for (int p = 0; p < pieces; ++p)
            draw(p, f);
    }
    QElapsedTimer clock;
    // 1) um traço a mais: o que a interface refaz ao soltar a caneta (a miniatura do quadro e a da camada)
    doc.setCurrentIndex(0);
    draw(pieces, 0);
    clock.start();
    renderer.frameThumbnail(doc.currentFrameId(), 96);
    const double after = clock.nsecsElapsed() / 1e6;
    // 2) reabrir: nada em cache
    engine.cache().clear();
    FrameRenderer fresh(&engine);
    clock.start();
    std::vector<double> each;
    for (int f = 0; f < frames; ++f) {
        QElapsedTimer one;
        one.start();
        fresh.frameThumbnail(doc.frameAt(f).id(), 96);
        each.push_back(one.nsecsElapsed() / 1e6);
    }
    const double thumbs = clock.nsecsElapsed() / 1e6;
    std::sort(each.begin(), each.end());
    // 3) andar pelos quadros
    clock.start();
    for (int f = 0; f < frames; ++f)
        fresh.composeFrame(doc.frameAt(f).id(), true);
    const double walk = clock.nsecsElapsed() / 1e6;
    std::printf("%-26s %d quadros x %d peças: miniatura depois de um traço %.1f ms; %d miniaturas ao abrir %.0f ms (pior %.0f); compor cada quadro %.0f ms\n", label,
                frames, pieces, after, frames, thumbs, each.back(), walk / frames);
}

} // namespace

int main(int argc, char* argv[])
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QCommandLineParser parser;
    parser.addOption({"out", "a folha (PNG)", "arquivo", "pinceis.png"});
    parser.addOption({"colunas", "colunas da folha", "n", "2"});
    parser.addOption({"medir", "mede o desenho ao vivo e o refazer"});
    parser.process(app);

    QList<BrushPreset> presets;
    for (const brushcollections::Collection& c : brushcollections::all())
        presets += c.presets;
    if (parser.isSet("medir")) {
        for (const BrushPreset& p : std::as_const(presets)) {
            AnimationSettings settings;
            settings.canvasWidth = 1920;
            settings.canvasHeight = 1080;
            AnimationDocument doc(settings, 1);
            DrawingEngine engine(&doc);
            BrushSettings b = p.settings;
            b.color = QColor(0xC6, 0x9A, 0x62);
            engine.setBrush(b);
            const QList<StrokePoint> path = wave(QPointF(200, 540), 1500, 260);
            constexpr int kPerFrame = 2; // amostras da caneta por quadro mostrado (120 por segundo numa tela de 60 Hz)
            std::vector<double> ms;
            QElapsedTimer clock;
            for (int i = 0; i < path.size(); ++i) {
                InputSample s;
                s.position = QPointF(path[i].x, path[i].y);
                s.pressure = path[i].pressure;
                s.hasPressure = true;
                clock.start();
                i == 0 ? engine.beginStroke(s) : engine.addSample(s);
                double took = clock.nsecsElapsed() / 1e6;
                if (i % kPerFrame == 0) {
                    clock.start();
                    engine.celRaster(engine.strokeFrameId(), engine.strokeLayerId()); // a tela olha
                    took += clock.nsecsElapsed() / 1e6;
                }
                static double frame = 0;
                frame += took;
                if (i % kPerFrame == 0) {
                    if (i > 0)
                        ms.push_back(frame);
                    frame = 0;
                }
            }
            const Stroke done = engine.liveStroke();
            QImage image(1920, 1080, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
            clock.start();
            StrokeRenderer::apply(image, QPoint(0, 0), done);
            const double replay = clock.nsecsElapsed() / 1e6;
            engine.cancelStroke();
            std::sort(ms.begin(), ms.end());
            std::printf("%-22s %3.0f px  ao vivo: %.2f ms por quadro (p95 %.2f, pior %.2f; %d quadros de ~34 px de traço)  refazer: %.1f ms\n",
                        qPrintable(p.name), double(p.settings.width), ms[ms.size() / 2], ms[ms.size() * 95 / 100], ms.back(), int(ms.size()), replay);
        }
        const auto paper = [&](int piece) {
            BrushSettings b = presets[(piece * 5) % 16].settings;
            b.color = QColor(0xC6, 0x9A, 0x62);
            b.width = 46;
            return b;
        };
        const auto ink = [](int) {
            BrushSettings b;
            b.engine = BrushEngine::Dab;
            b.width = 46;
            b.opacity = 0.9f;
            return b;
        };
        measureProject("Papercraft", paper, 24, 12);
        measureProject("tinta (carimbos)", ink, 24, 12);
        return 0;
    }

    const int columns = std::max(1, parser.value("colunas").toInt());
    const QSize cell(760, 210);
    const int rows = int(presets.size() + columns - 1) / columns;
    QImage sheet(cell.width() * columns, cell.height() * rows, QImage::Format_ARGB32_Premultiplied);
    sheet.fill(QColor(0xFA, 0xFA, 0xF7));
    for (int i = 0; i < presets.size(); ++i) {
        const BrushPreset& p = presets[i];
        const materials::Material* m = materials::find(p.settings.material.id);
        const QPoint at((i % columns) * cell.width(), (i / columns) * cell.height());
        QImage part(cell, QImage::Format_ARGB32_Premultiplied);
        part.fill(QColor(i / columns % 2 ? 0xF4 : 0xFB, 0xF6, 0xF1));
        const float w = std::min(p.settings.width, 60.f);
        QList<Stroke> strokes;
        if (p.settings.blob) {
            strokes << strokeOf(p, m->natural, star(QPointF(120, 120), 74), p.settings.width);
            strokes << strokeOf(p, QColor(0x5B, 0x9F, 0xDA), star(QPointF(300, 125), 56), p.settings.width);
        } else {
            strokes << strokeOf(p, m->natural, wave(QPointF(50, 120), 270, 26), w);
            strokes << strokeOf(p, m->natural, scribble(QRectF(400, 80, 90, 74), w * 0.45), w);
        }
        strokes << strokeOf(p, QColor(0xD8, 0x4B, 0x4B), wave(QPointF(560, 80), 150, 10), std::min(26.f, w * 0.5f));
        strokes << strokeOf(p, QColor(0x3C, 0x6F, 0xC0), wave(QPointF(560, 150), 150, 12), std::min(14.f, w * 0.3f));
        StrokeRenderer::replayAt(part, QPoint(0, 0), strokes);
        QPainter q(&part);
        QFont f = q.font();
        f.setPixelSize(17);
        f.setBold(true);
        q.setFont(f);
        q.setPen(QColor(0x2A, 0x2F, 0x45));
        q.drawText(14, 24, p.name);
        f.setPixelSize(12);
        f.setBold(false);
        q.setFont(f);
        q.drawText(14, 42, p.description);
        q.end();
        QPainter(&sheet).drawImage(at, part);
    }
    sheet.save(parser.value("out"));
    std::printf("%d pincéis em %s\n", int(presets.size()), qPrintable(parser.value("out")));
    return 0;
}
