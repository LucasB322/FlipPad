// Medições (use um build Release): os mesmos cenários da auditoria da fase 2 (duplicar quadros,
// miniaturas, desfazer, reprodução fria) mais composição de camadas, atualização por região suja,
// latência do desenho ao vivo e salvar/abrir. Não é um teste: só imprime números.
#include <cmath>
#include <cstdio>
#include <utility>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QGuiApplication>
#include <QPainter>
#include <QRandomGenerator>
#include <QTemporaryDir>

#include "persistence/ProjectSerializer.h"
#include "rendering/FrameRenderer.h"

using namespace flippad;

namespace {

Stroke wiggle(AnimationDocument& doc, QRandomGenerator& rng, int points = 40)
{
    Stroke s;
    s.id = doc.allocateStrokeId();
    s.brush.color = QColor::fromRgba(QColor::fromHsv(rng.bounded(360), 200, 200).rgba());
    s.brush.width = 3 + rng.bounded(14);
    double x = 40 + rng.bounded(880), y = 40 + rng.bounded(460);
    for (int i = 0; i < points; ++i) {
        x += rng.bounded(41) - 20;
        y += rng.bounded(41) - 20;
        s.points.append(StrokePoint{float(x), float(y), 0.3f + 0.7f * float(rng.generateDouble())});
    }
    return s;
}

CelPtr content(AnimationDocument& doc, QRandomGenerator& rng, int strokes)
{
    QList<Stroke> list;
    for (int i = 0; i < strokes; ++i)
        list.append(wiggle(doc, rng));
    return CelContent::create(doc.allocateContentId(), std::move(list));
}

double mib(qint64 bytes) { return double(bytes) / (1024.0 * 1024.0); }
double ms(const QElapsedTimer& t) { return double(t.nsecsElapsed()) / 1e6; }

void say(const QString& line) { fprintf(stdout, "%s\n", qPrintable(line)); fflush(stdout); }

// Um quadro "pesado": 1 camada com `strokes` traços; usado pelos cenários de uma camada.
struct OneLayer {
    AnimationDocument doc;
    DrawingEngine engine;
    FrameRenderer renderer;
    LayerId layer;
    explicit OneLayer(int frames)
        : doc({}, frames, LayerPreset::Single)
        , engine(&doc)
        , renderer(&engine)
        , layer(doc.currentLayerId())
    {
    }
};

} // namespace

int main(int argc, char* argv[])
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QRandomGenerator rng(42);
    QElapsedTimer t;

    say("FlipPad - medições (canvas 960x540, 1 CPU, Qt " + QString::fromLatin1(qVersion()) + ")");

    { // S1: duplicar um quadro 20x (150 traços) e exibir todas as cópias
        OneLayer r(1);
        r.doc.setCel(r.doc.frameAt(0).id(), r.layer, content(r.doc, rng, 150));
        for (int i = 0; i < 20; ++i)
            r.doc.insertFrame(r.doc.frameCount(), r.doc.frameAt(0).duplicated(r.doc.allocateFrameId()));
        t.start();
        for (int i = 0; i < r.doc.frameCount(); ++i)
            r.engine.celImage(r.doc.frameAt(i).id(), r.layer);
        say(QString("S1 duplicar 20x: %1 ms | rasters em cache: %2 | %3 MiB | refações: %4")
                .arg(ms(t), 0, 'f', 1).arg(r.engine.cache().entryCount()).arg(mib(r.engine.cache().bytesUsed()), 0, 'f', 1)
                .arg(r.engine.cache().renderCount()));
    }
    { // S2: miniaturas de 64 quadros (60 traços cada)
        OneLayer r(64);
        for (int i = 0; i < 64; ++i)
            r.doc.setCel(r.doc.frameAt(i).id(), r.layer, content(r.doc, rng, 60));
        t.start();
        for (int i = 0; i < 64; ++i)
            r.renderer.frameThumbnail(r.doc.frameAt(i).id(), 112);
        say(QString("S2 64 miniaturas: %1 ms | rasters em tamanho real retidos: %2 | %3 MiB | miniaturas: %4 KiB")
                .arg(ms(t), 0, 'f', 1).arg(r.engine.cache().entryCount()).arg(mib(r.engine.cache().bytesUsed()), 0, 'f', 1)
                .arg(double(r.renderer.thumbnailBytes()) / 1024.0, 0, 'f', 0));
    }
    { // S3: desfazer 1 traço numa célula com 400 traços
        OneLayer r(1);
        const FrameId f = r.doc.frameAt(0).id();
        QObject::connect(&r.engine, &DrawingEngine::strokeFinished, &r.doc,
                         [&](quint64 fr, quint64 ly, const CelPtr&, const CelPtr& after) { r.doc.setCel(fr, ly, after); });
        r.doc.setCel(f, r.layer, content(r.doc, rng, 399));
        r.engine.celImage(f, r.layer);
        const CelPtr v1 = r.doc.cel(f, r.layer);
        InputSample s;
        s.position = QPointF(100, 100);
        r.engine.beginStroke(s);
        for (int i = 1; i < 30; ++i) {
            s.position = QPointF(100 + i * 10, 100 + (i % 5) * 12);
            r.engine.addSample(s);
        }
        r.engine.endStroke(); // 400 traços: v1 (399) e v2 (400) estão em cache
        t.start();
        r.doc.setCel(f, r.layer, v1); // "desfazer"
        r.engine.celImage(f, r.layer);
        const double cached = ms(t);
        r.engine.cache().clear(); // pior caso: raster descartado por falta de memória
        r.doc.setCel(f, r.layer, v1);
        t.start();
        r.engine.celImage(f, r.layer);
        say(QString("S3 desfazer 1 traço (400 traços): %1 ms com o raster em cache | %2 ms se foi descartado (refação)")
                .arg(cached, 0, 'f', 3).arg(ms(t), 0, 'f', 1));
    }
    { // S4a: reprodução "fria" com 1 camada: 48 quadros x 100 traços
        OneLayer r(48);
        for (int i = 0; i < 48; ++i)
            r.doc.setCel(r.doc.frameAt(i).id(), r.layer, content(r.doc, rng, 100));
        t.start();
        for (int i = 0; i < 48; ++i)
            r.engine.celImage(r.doc.frameAt(i).id(), r.layer);
        const double cold = ms(t) / 48;
        t.start();
        for (int i = 0; i < 48; ++i)
            r.engine.celImage(r.doc.frameAt(i).id(), r.layer);
        say(QString("S4a 48 quadros x 100 traços (1 camada): frio %1 ms/quadro | quente %2 ms/quadro | %3 MiB")
                .arg(cold, 0, 'f', 2).arg(ms(t) / 48, 0, 'f', 3).arg(mib(r.engine.cache().bytesUsed()), 0, 'f', 1));
    }
    // S4b/S5/S6: documento com as 4 camadas padrão e conteúdo em todas
    AnimationDocument doc({}, 48);
    DrawingEngine engine(&doc);
    FrameRenderer renderer(&engine);
    QObject::connect(&engine, &DrawingEngine::strokeFinished, &doc,
                     [&](quint64 fr, quint64 ly, const CelPtr&, const CelPtr& after) { doc.setCel(fr, ly, after); });
    for (int f = 0; f < doc.frameCount(); ++f) {
        for (int l = 0; l < doc.layerCount(); ++l) {
            // fundo/cenário compartilham o mesmo conteúdo em todos os quadros; personagem/efeitos mudam
            if (l < 2) {
                static CelPtr shared[2];
                if (!shared[l])
                    shared[l] = content(doc, rng, 25);
                doc.setCel(doc.frameAt(f).id(), doc.layerAt(l).id, shared[l]);
            } else {
                doc.setCel(doc.frameAt(f).id(), doc.layerAt(l).id, content(doc, rng, 25));
            }
        }
    }
    const QSize canvas(960, 540);
    const auto paintFull = [&](bool onion, const QRect* clip) {
        static QImage img(canvas, QImage::Format_ARGB32_Premultiplied);
        QPainter p(&img);
        if (clip)
            p.setClipRect(*clip);
        CompositeOptions o;
        o.onionSkin = onion;
        o.gridVisible = true;
        renderer.paintCanvas(p, QRectF(QPointF(0, 0), QSizeF(canvas)), o);
    };
    { // S4b: reprodução com 4 camadas (2 compartilhadas): composição completa de cada quadro
        t.start();
        for (int i = 0; i < 48; ++i) {
            doc.setCurrentIndex(i);
            paintFull(false, nullptr);
        }
        const double cold = ms(t) / 48;
        t.start();
        for (int i = 0; i < 48; ++i) {
            doc.setCurrentIndex(i);
            paintFull(false, nullptr);
        }
        const double warm = ms(t) / 48;
        t.start();
        for (int i = 0; i < 48; ++i) {
            doc.setCurrentIndex(i);
            paintFull(true, nullptr);
        }
        say(QString("S4b 48 quadros x 4 camadas: composição frio %1 ms/quadro | quente %2 ms/quadro | com onion %3 ms/quadro | "
                    "rasters %4 (%5 MiB; fundo/cenário compartilhados)")
                .arg(cold, 0, 'f', 2).arg(warm, 0, 'f', 2).arg(ms(t) / 48, 0, 'f', 2)
                .arg(engine.cache().entryCount()).arg(mib(engine.cache().bytesUsed()), 0, 'f', 1));
    }
    { // S5: região suja x repintura completa (4 camadas, onion e grade ligados)
        doc.setCurrentIndex(10);
        const QRect dirty(300, 200, 120, 120);
        paintFull(true, nullptr);
        t.start();
        for (int i = 0; i < 100; ++i)
            paintFull(true, nullptr);
        const double full = ms(t) / 100;
        t.start();
        for (int i = 0; i < 100; ++i)
            paintFull(true, &dirty);
        say(QString("S5 repintar: tela inteira %1 ms | só a região suja (120x120) %2 ms").arg(full, 0, 'f', 2).arg(ms(t) / 100, 0, 'f', 2));
    }
    { // S6: latência do desenho ao vivo com 4 camadas e 50 traços na célula atual
        doc.setCurrentIndex(20);
        doc.setCel(doc.currentFrameId(), doc.currentLayerId(), content(doc, rng, 50));
        InputSample s;
        s.position = QPointF(100, 100);
        t.start();
        engine.beginStroke(s);
        const double begin = ms(t);
        QElapsedTimer samples;
        samples.start();
        const int n = 2000;
        for (int i = 1; i <= n; ++i) {
            s.position = QPointF(100 + (i % 800), 100 + 80 * std::sin(i / 25.0));
            engine.addSample(s);
        }
        const double perSample = double(samples.nsecsElapsed()) / 1e3 / n;
        t.start();
        engine.endStroke();
        say(QString("S6 desenho ao vivo: começar o traço %1 ms | por amostra %2 µs | terminar o traço %3 ms")
                .arg(begin, 0, 'f', 2).arg(perSample, 0, 'f', 1).arg(ms(t), 0, 'f', 2));

        // custo de terminar um traço quando a célula já tem muitos traços (cópia ao editar)
        for (int existing : {200, 800}) {
            doc.setCel(doc.currentFrameId(), doc.currentLayerId(), content(doc, rng, existing));
            engine.celImage(doc.currentFrameId(), doc.currentLayerId());
            s.position = QPointF(50, 50);
            t.start();
            engine.beginStroke(s);
            const double b = ms(t);
            s.position = QPointF(300, 90);
            engine.addSample(s);
            t.start();
            engine.endStroke();
            say(QString("S6 com %1 traços já na célula: começar %2 ms | terminar %3 ms").arg(existing).arg(b, 0, 'f', 2).arg(ms(t), 0, 'f', 2));
        }
    }
    { // S7: salvar/abrir um projeto de 64 quadros x 4 camadas x 20 traços (com conteúdo compartilhado)
        AnimationDocument big({}, 64);
        for (int f = 0; f < 64; ++f) {
            for (int l = 0; l < 4; ++l) {
                if (l < 2 && f > 0)
                    big.setCel(big.frameAt(f).id(), big.layerAt(l).id, big.cel(big.frameAt(0).id(), big.layerAt(l).id));
                else
                    big.setCel(big.frameAt(f).id(), big.layerAt(l).id, content(big, rng, 20));
            }
        }
        QTemporaryDir dir;
        const QString path = dir.filePath("grande.flippad.json");
        t.start();
        const bool saved = ProjectSerializer::save(big, path);
        const double saveMs = ms(t);
        t.start();
        const LoadResult loaded = ProjectSerializer::load(path);
        say(QString("S7 projeto 64 quadros x 4 camadas: salvar %1 ms (%2) | abrir %3 ms | arquivo %4 MiB")
                .arg(saveMs, 0, 'f', 0).arg(saved ? "ok" : "FALHOU").arg(ms(t), 0, 'f', 0)
                .arg(mib(QFileInfo(path).size()), 0, 'f', 1));
        if (!loaded.ok())
            say("ERRO ao abrir: " + loaded.error);
    }
    return 0;
}
