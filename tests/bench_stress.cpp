// Medições de ESTRESSE do motor (use Release): documentos com 100/500/1000 quadros x 4 camadas,
// reprodução fria/quente, miniaturas, navegação aleatória, abrir/salvar, histórico e operações de
// quadros. Só imprime números medidos (não é um teste). Uso:
//   QT_QPA_PLATFORM=offscreen ./bench_stress --frames 500 [--strokes 400] [--layers 16] [--skip-io]
//   QT_QPA_PLATFORM=offscreen ./bench_stress --frames 1 --history
//   QT_QPA_PLATFORM=offscreen ./bench_stress --frames 120 --strokes 150 --playback-sim 24 [--prefetch]
//   QT_QPA_PLATFORM=offscreen ./bench_stress --frames 12 --edit-probe   (fase 5: seleção, transformação e filtros)
//   QT_QPA_PLATFORM=offscreen ./bench_stress --frames 1 --gesture-probe (fase 6: gestos e vista girada)
//   QT_QPA_PLATFORM=offscreen ./bench_stress --frames 1 --import-probe (fase 7: imagens, GIF, texto e áudio)
//   QT_QPA_PLATFORM=offscreen ./bench_stress --frames 48 --export-probe (fase 8: prévia, GIF, vídeo, imagens, memória)
//   QT_QPA_PLATFORM=offscreen ./bench_stress --video-probe video.mp4     (Mega Update: vídeo como camada)
//   QT_QPA_PLATFORM=offscreen ./bench_stress --vfx-probe                 (Mega Update, Parte 2: efeitos e linha viva)
#include <algorithm>
#include <cstdio>
#include <vector>

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QPainter>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QSet>
#include <QTemporaryDir>
#include <QThread>

#include "animation/PlaybackController.h"
#include "app/AudioController.h"
#include "app/ExportController.h"
#include "ExportFixtures.h"
#include "app/EditorController.h"
#include "app/FontLibrary.h"
#include "app/ImportController.h"
#include "app/TextController.h"
#include "drawing/TextLayout.h"
#include "media/AudioCodec.h"
#include "media/AudioMixer.h"
#include "media/GifImport.h"
#include "media/ImageImport.h"
#include "app/SelectionController.h"
#include "app/StageController.h"
#include "app/TimelineController.h"
#include "brushes/BrushLibrary.h"
#include "domain/Effects.h"
#include "drawing/StrokeRenderer.h"
#include "history/Commands.h"
#include "history/UndoStack.h"
#include "persistence/ProjectSerializer.h"
#include "rendering/FrameRenderer.h"
#include "stage/CanvasGestures.h"
#include "stage/StageView.h"
#include "stage/WorkspaceLimits.h"
#include "timeline/TickModel.h"
#include "timeline/TimelineModel.h"

using namespace flippad;

namespace {

struct Mem {
    double rssMiB = 0, peakMiB = 0;
};

void resetPeak() // zera o pico de RSS (VmHWM) para medir fases separadas (Linux)
{
    QFile f(QStringLiteral("/proc/self/clear_refs"));
    if (f.open(QIODevice::WriteOnly))
        f.write("5");
}

Mem memNow()
{
    Mem m;
    QFile f(QStringLiteral("/proc/self/status")); // Linux; nos outros sistemas fica zerado
    if (f.open(QIODevice::ReadOnly)) {
        const QList<QByteArray> lines = f.readAll().split('\n');
        for (const QByteArray& l : lines) {
            if (l.startsWith("VmRSS:"))
                m.rssMiB = l.mid(6).trimmed().split(' ').first().toDouble() / 1024.0;
            else if (l.startsWith("VmHWM:"))
                m.peakMiB = l.mid(6).trimmed().split(' ').first().toDouble() / 1024.0;
        }
    }
    return m;
}

struct Stats {
    double mean = 0, p50 = 0, p95 = 0, max = 0;
};

Stats stats(std::vector<double> v)
{
    Stats s;
    if (v.empty())
        return s;
    std::sort(v.begin(), v.end());
    double sum = 0;
    for (double x : v)
        sum += x;
    s.mean = sum / double(v.size());
    s.p50 = v[v.size() / 2];
    s.p95 = v[size_t(double(v.size() - 1) * 0.95)];
    s.max = v.back();
    return s;
}

void say(const QString& line) { fprintf(stdout, "%s\n", qPrintable(line)); fflush(stdout); }

QString fmt(const Stats& s)
{
    return QStringLiteral("média %1 · p50 %2 · p95 %3 · máx %4 ms")
        .arg(s.mean, 0, 'f', 2).arg(s.p50, 0, 'f', 2).arg(s.p95, 0, 'f', 2).arg(s.max, 0, 'f', 2);
}

Stroke wiggle(AnimationDocument& doc, QRandomGenerator& rng, double cx, double cy, double spread, int points,
              double width, const QColor& color)
{
    Stroke s;
    s.id = doc.allocateStrokeId();
    s.brush.color = color;
    s.brush.width = float(width);
    double x = cx + rng.bounded(int(spread * 2)) - spread, y = cy + rng.bounded(int(spread * 2)) - spread;
    for (int i = 0; i < points; ++i) {
        x += rng.bounded(17) - 8;
        y += rng.bounded(17) - 8;
        s.points.append(StrokePoint{float(x), float(y), 0.3f + 0.7f * float(rng.generateDouble())});
    }
    return s;
}

CelPtr content(AnimationDocument& doc, QRandomGenerator& rng, int strokes, double cx, double cy, double spread,
               int points, double width, const QColor& color)
{
    QList<Stroke> list;
    for (int i = 0; i < strokes; ++i)
        list.append(wiggle(doc, rng, cx, cy, spread, points, width, color));
    return CelContent::create(doc.allocateContentId(), std::move(list));
}

// Projeto sintético reproduzível: fundo e cenário compartilhados por todos os quadros; personagem único
// por quadro (`characterStrokes` traços de 25 pontos numa região móvel); efeitos em 1 de cada 4 quadros.
std::unique_ptr<AnimationDocument> buildProject(int frames, quint32 seed, int characterStrokes = 40, int extraLayers = 0)
{
    QRandomGenerator rng(seed);
    auto doc = std::make_unique<AnimationDocument>(AnimationSettings{}, frames);
    Stroke sky;
    sky.id = doc->allocateStrokeId();
    sky.brush.color = QColor("#BFE3FF");
    sky.brush.width = 500;
    sky.points = {StrokePoint{-50, 270}, StrokePoint{1010, 270}};
    const CelPtr background = CelContent::create(doc->allocateContentId(), {sky});
    const CelPtr scenery = content(*doc, rng, 12, 480, 450, 300, 30, 40, QColor("#8BC34A"));
    for (int f = 0; f < frames; ++f) {
        const FrameId id = doc->frameAt(f).id();
        doc->setCel(id, doc->layerAt(0).id, background);
        doc->setCel(id, doc->layerAt(1).id, scenery);
        const double cx = 200 + (f * 7) % 560;
        doc->setCel(id, doc->layerAt(2).id, content(*doc, rng, characterStrokes, cx, 300, 90, 25, 5, QColor("#1B1B1B")));
        if (f % 4 == 0)
            doc->setCel(id, doc->layerAt(3).id, content(*doc, rng, 8, cx + 80, 200, 60, 10, 6, QColor("#2F8BFF")));
    }
    for (int e = 0; e < extraLayers; ++e) { // camadas extras, cada uma com um pouco de conteúdo por quadro
        Layer extra;
        extra.id = doc->allocateLayerId();
        extra.name = QStringLiteral("Extra %1").arg(e + 1);
        doc->insertLayer(doc->layerCount(), extra);
        for (int f = 0; f < frames; ++f) {
            if ((f + e) % 3 == 0)
                continue;
            doc->setCel(doc->frameAt(f).id(), extra.id,
                        content(*doc, rng, 6, 150 + (e * 53) % 700, 150 + (e * 37) % 300, 70, 14, 4, QColor::fromHsv((e * 40) % 360, 180, 200)));
        }
    }
    doc->setCurrentIndex(0);
    return doc;
}

struct Rig {
    std::unique_ptr<AnimationDocument> doc;
    std::unique_ptr<DrawingEngine> engine;
    std::unique_ptr<FrameRenderer> renderer;
    QImage target{960, 540, QImage::Format_ARGB32_Premultiplied};

    explicit Rig(std::unique_ptr<AnimationDocument> d)
        : doc(std::move(d))
        , engine(std::make_unique<DrawingEngine>(doc.get()))
        , renderer(std::make_unique<FrameRenderer>(engine.get()))
    {
    }
    double paintCurrent(bool onion = false)
    {
        QElapsedTimer t;
        t.start();
        QPainter p(&target);
        CompositeOptions o;
        o.onionSkin = onion;
        renderer->paintCanvas(p, QRectF(0, 0, 960, 540), o);
        return double(t.nsecsElapsed()) / 1e6;
    }
};

} // namespace

int main(int argc, char* argv[])
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QCommandLineParser parser;
    parser.addOption({"frames", "número de quadros", "n", "100"});
    parser.addOption({"skip-io", "não mede salvar/abrir"});
    parser.addOption({"history", "mede só o crescimento de memória do histórico"});
    parser.addOption({"strokes", "traços do personagem por quadro (desenho complexo)", "n", "40"});
    parser.addOption({"layers", "camadas extras além das 4 padrão", "n", "0"});
    parser.addOption({"playback-sim", "simula a reprodução (1ª passada, cache frio) a N fps e mede o custo de cada tick na thread da interface", "fps"});
    parser.addOption({"prefetch", "liga a pré-carga em segundo plano na simulação (se o motor tiver)"});
    parser.addOption({"workspace", "com --canvas-probe: margem do Backstage em múltiplos do quadro por lado (0 = sem Backstage)", "fator", "0"});
    parser.addOption({"timeline-probe", "mede as operações em lote da timeline (quadros x 4 camadas, com --frames)"});
    parser.addOption({"brush-probe", "mede o custo por amostra de cada pincel da biblioteca (tamanhos 8/40/120) e da mistura, em 1920x1080"});
    parser.addOption({"canvas-probe", "mede o custo de desenhar um traço (caneta no papel, movimento, soltar) em canvas de vários tamanhos"});
    parser.addOption({"gesture-probe", "mede o reconhecedor de gestos e o custo de pintar a vista reta x girada (1920x1080)"});
    parser.addOption({"export-probe", "mede a exportação (fase 8): prévia, paleta, GIF, vídeo H.264/HEVC/ProRes com áudio, sequência, 4K e memória"});
    parser.addOption({"import-probe", "mede importar imagens grandes (reduzidas), GIF de 240 quadros, texto e áudio (fase 7)"});
    parser.addOption({"edit-probe", "mede seleção, transformação (prévia/confirmação, vetorial x pixels, vários quadros) e filtros em 1920x1080"});
    parser.addOption({"vfx-probe", "Mega Update, Parte 2: mede cada efeito (VFX) na camada, efeitos animados e com chaves, gravar definitivamente e a linha viva (aplicar, compor, converter) em 1920x1080"});
    parser.addOption({"video-probe", "Mega Update: importa o vídeo indicado (MP4/MOV) num projeto 1920x1080 a 24 fps e mede ler, colocar e mostrar os quadros (em ordem, para trás e pulando) na thread da interface", "arquivo"});
    parser.process(app);
    const int F = parser.value("frames").toInt();

    QString cpu;
    QFile ci(QStringLiteral("/proc/cpuinfo"));
    if (ci.open(QIODevice::ReadOnly)) {
        for (const QByteArray& l : ci.readAll().split('\n'))
            if (l.startsWith("model name")) {
                cpu = QString::fromUtf8(l.mid(l.indexOf(':') + 1).trimmed());
                break;
            }
    }
    say(QString("== FlipPad estresse | %1 quadros x %6 camadas, %7 traços/quadro no personagem | canvas 960x540 | CPU: %2 | núcleos: %3 | Qt %4 | %5 | offscreen/software ==")
            .arg(F).arg(cpu).arg(QThread::idealThreadCount()).arg(QString::fromLatin1(qVersion())).arg(FLIPPAD_BUILD_TYPE)
            .arg(4 + parser.value("layers").toInt()).arg(parser.value("strokes").toInt()));

    if (parser.isSet("video-probe")) { // Mega Update: vídeo como camada (o quadro é decodificado ao compor)
        QTemporaryDir dir;
        AnimationSettings s;
        s.canvasWidth = 1920;
        s.canvasHeight = 1080;
        s.framesPerSecond = 24;
        EditorController editor(s, 1);
        StageController stage(&editor, dir.filePath(QStringLiteral("interface.ini")));
        TimelineController timeline(&editor, dir.filePath(QStringLiteral("timeline.ini")));
        SelectionController sel(&editor, &stage);
        sel.setTimeline(&timeline);
        FontLibrary fonts(dir.filePath(QStringLiteral("Fontes")));
        TextController text(&editor, &stage, &fonts);
        AudioController audio(&editor);
        ImportController importer(&editor, &stage, &sel, &text, &audio);
        QElapsedTimer t;
        t.start();
        if (!importer.openFile(parser.value("video-probe"), QStringLiteral("video"))) {
            say(QStringLiteral("V não abriu: ") + importer.status());
            return 1;
        }
        say(QString("V abrir (ler o arquivo + cabeçalho): %1 ms | %2").arg(t.nsecsElapsed() / 1e6, 0, 'f', 1).arg(importer.summary()));
        importer.setVideoAudio(false);
        t.restart();
        if (!importer.placeVideo()) {
            say(QStringLiteral("V não colocou: ") + importer.status());
            return 1;
        }
        AnimationDocument* doc = editor.document();
        say(QString("V colocar (camada + quadros, sem decodificar): %1 ms, %2 quadros").arg(t.nsecsElapsed() / 1e6, 0, 'f', 1).arg(doc->frameCount()));
        const int total = doc->frameCount();
        const auto compose = [&](int i) {
            QElapsedTimer f;
            f.start();
            const QImage img = editor.renderer()->composeFrame(doc->frameAt(i).id());
            Q_UNUSED(img);
            return f.nsecsElapsed() / 1e6;
        };
        const int half = total / 2;
        std::vector<double> forward, backward, jumps;
        for (int i = 0; i < std::min(half, 72); ++i)
            forward.push_back(compose(i));
        for (int i = total - 1; i >= std::max(half, total - 24); --i) // para trás, quadro a quadro (nunca vistos)
            backward.push_back(compose(i));
        QRandomGenerator rng(7);
        QSet<int> seen;
        for (int i = 0; i < std::min(half, 72); ++i)
            seen.insert(i);
        for (int i = std::max(half, total - 24); i < total; ++i)
            seen.insert(i);
        for (int k = 0; k < 24 && seen.size() < total; ++k) { // pulos para quadros nunca vistos (arrastar a agulha)
            int i = int(rng.bounded(total));
            while (seen.contains(i))
                i = (i + 1) % total;
            seen.insert(i);
            jumps.push_back(compose(i));
        }
        say("V em ordem (tocar, 1ª passada): " + fmt(stats(forward)));
        say("V para trás, quadro a quadro:   " + fmt(stats(backward)));
        say("V pulando (agulha arrastada):   " + fmt(stats(jumps)));
        return 0;
    }
    if (parser.isSet("vfx-probe")) { // Mega Update, Parte 2: efeitos (VFX) e linha viva num quadro 1920x1080
        QTemporaryDir dir;
        AnimationSettings s;
        s.canvasWidth = 1920;
        s.canvasHeight = 1080;
        s.framesPerSecond = 24;
        EditorController editor(s, 12);
        StageController stage(&editor, dir.filePath(QStringLiteral("interface.ini")));
        TimelineController timeline(&editor, dir.filePath(QStringLiteral("timeline.ini")));
        SelectionController sel(&editor, &stage);
        sel.setTimeline(&timeline);
        AnimationDocument* doc = editor.document();
        const LayerId layer = doc->currentLayerId();
        // um desenho de 60 traços (8 a 20 px), exposto nos 12 quadros
        QRandomGenerator rng(11);
        for (int k = 0; k < 60; ++k) {
            editor.setBrushWidth(8 + float(k % 7) * 2);
            editor.setBrushColor(QColor::fromHsv((k * 37) % 360, 170, 190));
            InputSample p;
            QPointF a(120 + rng.bounded(1680), 80 + rng.bounded(920));
            p.position = a;
            editor.engine()->beginStroke(p);
            for (int i = 1; i <= 40; ++i) {
                p.position = a + QPointF(i * 6.0, 40 * std::sin(i * 0.3 + k));
                editor.engine()->addSample(p);
            }
            editor.engine()->endStroke();
        }
        const CelPtr drawing = doc->cel(doc->frameAt(0).id(), layer);
        for (int i = 1; i < doc->frameCount(); ++i)
            doc->setCel(doc->frameAt(i).id(), layer, drawing);
        QElapsedTimer t;
        const auto ms = [&] { return t.nsecsElapsed() / 1e6; };
        const auto setEffects = [&](const QList<LayerEffect>& effects) {
            const Layer before = doc->layerAt(doc->currentLayerIndex());
            Layer after = before;
            after.effects = effects;
            editor.undoStack()->push(std::make_unique<UpdateLayerCommand>(doc, layer, before, after, QStringLiteral("bench")));
        };
        say(QString("X desenho: 60 traços no quadro 1920x1080, o mesmo desenho exposto em 12 quadros"));
        // 1) cada efeito na camada: compor o quadro frio e quente; os animados, os 12 quadros (cada fase é uma imagem)
        for (const QString& type : sel.filterTypes()) {
            sel.beginFilter(type);
            const LayerEffect e = sel.draftEffect();
            sel.cancelFilter();
            setEffects({e});
            editor.selectFrame(0);
            t.start();
            editor.renderer()->composeFrame(doc->frameAt(0).id());
            const double cold = ms();
            t.start();
            editor.renderer()->composeFrame(doc->frameAt(0).id());
            const double warm = ms();
            QString extra;
            if (effectVaries(e)) {
                std::vector<double> each;
                for (int i = 1; i < doc->frameCount(); ++i) {
                    t.start();
                    editor.renderer()->composeFrame(doc->frameAt(i).id());
                    each.push_back(ms());
                }
                std::sort(each.begin(), each.end());
                extra = QString(" | animado: quadros 2-12 mediana %1 ms, pior %2 ms").arg(each[each.size() / 2], 0, 'f', 1).arg(each.back(), 0, 'f', 1);
            }
            say(QString("X efeito %1: frio %2 ms, quente %3 ms%4").arg(SelectionController::effectLabel(e.type)).arg(cold, 0, 'f', 1)
                    .arg(warm, 0, 'f', 1).arg(extra));
            editor.undo();
        }
        // 2) efeito com chaves (desfoque 2 -> 24 px em 12 quadros)
        {
            LayerEffect blur;
            blur.type = EffectType::GaussianBlur;
            LayerEffect v0 = blur, v1 = blur;
            v0.radius = 2;
            v1.radius = 24;
            blur.keys = {EffectKey{0, v0.values(), EffectKey::Ease::Smooth}, EffectKey{11, v1.values(), EffectKey::Ease::Linear}};
            setEffects({blur});
            std::vector<double> each;
            for (int i = 0; i < doc->frameCount(); ++i) {
                t.start();
                editor.renderer()->composeFrame(doc->frameAt(i).id());
                each.push_back(ms());
            }
            std::sort(each.begin(), each.end());
            say(QString("X desfoque com chaves (2 -> 24 px, 12 quadros): mediana %1 ms, pior %2 ms por quadro").arg(each[each.size() / 2], 0, 'f', 1)
                    .arg(each.back(), 0, 'f', 1));
            t.start();
            sel.bakeLayerEffects();
            say(QString("X gravar definitivamente (12 quadros, cada um com o seu): %1 ms").arg(ms(), 0, 'f', 1));
            editor.undo();
            editor.undo();
        }
        // 3) linha viva nos 60 traços: aplicar, ver os 12 quadros (frio = cada variação desenhada; quente = cache), converter
        {
            StrokeAnimation boil = StrokeAnimation::preset(LineAnimation::LineBoil);
            boil.every = 1;
            t.start();
            const int n = sel.applyLineAnimation(boil);
            say(QString("X linha viva aplicada a %1 traços: %2 ms").arg(n).arg(ms(), 0, 'f', 1));
            const CelPtr boiled = doc->cel(doc->frameAt(0).id(), layer);
            for (int i = 1; i < doc->frameCount(); ++i)
                doc->setCel(doc->frameAt(i).id(), layer, boiled);
            QSet<int> variants;
            for (int i = 0; i < doc->frameCount(); ++i)
                variants.insert(boil.canonicalFrame(i));
            say(QString("X (o modo Line Boil repete um ciclo de %1 desenhos diferentes nos 12 quadros)").arg(variants.size()));
            for (const char* pass : {"frio", "quente"}) {
                std::vector<double> each;
                for (int i = 0; i < doc->frameCount(); ++i) {
                    t.start();
                    editor.renderer()->composeFrame(doc->frameAt(i).id());
                    each.push_back(ms());
                }
                std::sort(each.begin(), each.end());
                say(QString("X linha viva (60 traços, a cada quadro), compor %1: mediana %2 ms, pior %3 ms").arg(QLatin1String(pass))
                        .arg(each[each.size() / 2], 0, 'f', 1).arg(each.back(), 0, 'f', 1));
            }
            timeline.selectRange(0, doc->frameCount() - 1);
            sel.setAllSelectedFrames(true);
            t.start();
            const int frames = sel.convertLineAnimation();
            say(QString("X converter em desenhos editáveis (%1 quadros): %2 ms").arg(frames).arg(ms(), 0, 'f', 1));
            editor.undo(); // volta ao desenho parado, exposto nos 12 quadros
            editor.undo();
            sel.setAllSelectedFrames(false);
        }
        // 4) linha viva na camada (efeito: deforma a imagem pronta)
        {
            sel.beginFilter(QStringLiteral("boil"));
            LayerEffect e = sel.draftEffect();
            sel.cancelFilter();
            e.boil.every = 1;
            e.boil.randomness = 1.f; // um desenho diferente em cada quadro (o pior caso)
            setEffects({e});
            QSet<int> variants;
            for (int i = 0; i < doc->frameCount(); ++i)
                variants.insert(e.boil.canonicalFrame(i));
            say(QString("X linha viva na camada com %1 variações nos 12 quadros:").arg(variants.size()));
            std::vector<double> each;
            for (int i = 0; i < doc->frameCount(); ++i) {
                t.start();
                editor.renderer()->composeFrame(doc->frameAt(i).id());
                each.push_back(ms());
            }
            std::sort(each.begin(), each.end());
            say(QString("X linha viva na camada (efeito), 12 quadros frios: mediana %1 ms, pior %2 ms").arg(each[each.size() / 2], 0, 'f', 1)
                    .arg(each.back(), 0, 'f', 1));
        }
        return 0;
    }

    if (parser.isSet("timeline-probe")) { // fase 4: operações em lote, modelo por tick e reprodução em projetos grandes
        const int n = parser.isSet("frames") ? parser.value("frames").toInt() : 2000;
        AnimationSettings cfg;
        cfg.canvasWidth = 960;
        cfg.canvasHeight = 540;
        EditorController editor(cfg, 1);
        QTemporaryDir dir;
        TimelineController timeline(&editor, dir.filePath(QStringLiteral("t.ini")));
        AnimationDocument* d = editor.document();
        // conteúdo real: um traço por camada, com exposições (o mesmo desenho a cada 3 quadros), como numa animação
        QList<AnimationFrame> frames;
        QList<CelPtr> cels;
        for (int i = 0; i < n; ++i) {
            AnimationFrame f(d->allocateFrameId());
            f.setHoldCount(1 + i % 3);
            if (i % 3 == 0) // desenho novo a cada 3 quadros; nos outros, o mesmo fica exposto
                for (int l = 0; l < d->layerCount(); ++l) {
                    Stroke st;
                    st.id = d->allocateStrokeId();
                    st.brush.width = 8;
                    st.points = {StrokePoint{float(50 + i % 400), 100.f}, StrokePoint{float(300 + i % 400), float(200 + l * 50)}};
                    cels << CelContent::create(d->allocateContentId(), {st});
                }
            for (int l = 0; l < d->layerCount(); ++l)
                f.setCel(d->layerAt(l).id, cels[cels.size() - d->layerCount() + l]);
            frames << f;
        }
        QElapsedTimer t;
        t.start();
        d->replaceFrames(frames, frames.first().id());
        const auto ms = [&t] { const double v = double(t.nsecsElapsed()) / 1e6; t.restart(); return v; };
        say(QString("T montar %1 quadros x %2 camadas (%3 ticks): %4 ms").arg(n).arg(d->layerCount()).arg(d->totalHoldCount()).arg(ms(), 0, 'f', 1));
        timeline.selectAll();
        say(QString("T selecionar tudo: %1 ms").arg(ms(), 0, 'f', 2));
        timeline.duplicateSelection();
        say(QString("T duplicar tudo (%1 -> %2 quadros): %3 ms").arg(n).arg(d->frameCount()).arg(ms(), 0, 'f', 1));
        editor.undo();
        say(QString("T desfazer a duplicação: %1 ms").arg(ms(), 0, 'f', 1));
        editor.redo();
        say(QString("T refazer a duplicação: %1 ms").arg(ms(), 0, 'f', 1));
        editor.undo();
        ms();
        timeline.selectRange(n / 4, n / 4 + n / 4);
        timeline.moveSelectionTo(n);
        say(QString("T mover %1 quadros para o fim: %2 ms").arg(n / 4 + 1).arg(ms(), 0, 'f', 1));
        timeline.mirrorSelection(true);
        say(QString("T espelhar %1 quadros (camada atual): %2 ms").arg(n / 4 + 1).arg(ms(), 0, 'f', 1));
        timeline.changeSelectionHold(1);
        say(QString("T exposição +1 em %1 quadros: %2 ms").arg(n / 4 + 1).arg(ms(), 0, 'f', 1));
        timeline.copySelection();
        timeline.paste();
        say(QString("T copiar + colar %1 quadros: %2 ms").arg(n / 4 + 1).arg(ms(), 0, 'f', 1));
        timeline.deleteSelection();
        say(QString("T excluir %1 quadros: %2 ms").arg(n / 4 + 1).arg(ms(), 0, 'f', 1));
        // modelo da timeline desenhada: ler as células de 60 colunas visíveis (o que a tela faz ao rolar)
        auto* ticks = timeline.ticks();
        std::vector<double> rows;
        for (int k = 0; k < 200; ++k) {
            const int first = int(QRandomGenerator::global()->bounded(qMax(1, ticks->rowCount() - 60)));
            t.restart();
            for (int r = first; r < first + 60; ++r)
                ticks->data(ticks->index(r, 0), TickModel::CellsRole);
            rows.push_back(double(t.nsecsElapsed()) / 1e6);
        }
        say(QString("T ler 60 colunas visíveis do modelo por tick (%1 linhas): %2").arg(ticks->rowCount()).arg(fmt(stats(rows))));
        // reprodução nos 3 modos: quadro de cada tick de um ciclo inteiro
        for (const PlaybackMode m : {PlaybackMode::OneShot, PlaybackMode::Loop, PlaybackMode::PingPong}) {
            d->setPlaybackMode(m);
            const qint64 cycle = editor.playback()->cycleTicks();
            t.restart();
            qint64 checksum = 0;
            for (qint64 k = 0; k < cycle; k += 97)
                checksum += editor.playback()->frameIndexAtTick(k);
            const double per = double(t.nsecsElapsed()) / 1e3 / double(qMax<qint64>(1, cycle / 97));
            say(QString("T reprodução %1: ciclo de %2 ticks, %3 µs por consulta (soma %4)").arg(playbackModeName(m)).arg(cycle).arg(per, 0, 'f', 2).arg(checksum));
        }
        return 0;
    }

    if (parser.isSet("export-probe")) { // fase 8
        using namespace flippad::testing;
        const int frames = std::max(2, parser.value("frames").toInt());
        AnimationSettings st;
        st.canvasWidth = 1920;
        st.canvasHeight = 1080;
        st.framesPerSecond = 24;
        AnimationDocument doc(st, frames);
        // fundo: um degradê de tela cheia COMPARTILHADO por todos os quadros (como um cenário exposto); por cima, um
        // personagem (círculo com contorno) que anda de quadro em quadro
        QImage bg(1920, 1080, QImage::Format_ARGB32_Premultiplied);
        {
            QPainter p(&bg);
            QLinearGradient g(0, 0, 0, 1080);
            g.setColorAt(0, QColor(120, 190, 250));
            g.setColorAt(0.65, QColor(220, 240, 255));
            g.setColorAt(0.66, QColor(120, 190, 80));
            g.setColorAt(1, QColor(70, 140, 50));
            p.fillRect(bg.rect(), g);
            p.setBrush(QColor(255, 200, 0));
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPoint(1650, 200), 110, 110);
        }
        Stroke bs;
        bs.id = doc.allocateStrokeId();
        bs.brush.tool = ToolType::Fill;
        bs.brush.engine = BrushEngine::Dab;
        bs.patch = StrokeRenderer::makePatch(bg, QPoint(0, 0), bg.rect());
        const CelPtr bgCel = CelContent::create(doc.allocateContentId(), {bs});
        for (int i = 0; i < frames; ++i) {
            doc.setCel(doc.frameAt(i).id(), doc.layerAt(0).id, bgCel);
            QImage actor(220, 220, QImage::Format_ARGB32_Premultiplied);
            actor.fill(Qt::transparent);
            QPainter p(&actor);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(QColor(40, 40, 50), 10));
            p.setBrush(QColor::fromHsv((i * 7) % 360, 200, 240));
            p.drawEllipse(QRectF(15, 15, 190, 190));
            p.end();
            Stroke a;
            a.id = doc.allocateStrokeId();
            a.brush.tool = ToolType::Fill;
            a.brush.engine = BrushEngine::Dab;
            const QPoint at(100 + i * 1500 / frames, 600 - int(300 * std::abs(std::sin(i * 0.4))));
            a.patch = StrokeRenderer::makePatch(actor, at, QRect(at, actor.size()));
            doc.setCel(doc.frameAt(i).id(), doc.layerAt(doc.layerCount() - 1).id, CelContent::create(doc.allocateContentId(), {a}));
        }
        setSingleAudio(doc, trackFromWav(clickWav(double(frames) / 24.0, 0.5), double(frames) / 24.0, 0));
        ExportSnapshot snap;
        snap.settings = doc.settings();
        snap.scene = doc.scene();
        say(QString("Projeto: %1 quadros 1920x1080 a 24 fps, fundo compartilhado + personagem por quadro, faixa WAV de %2 s").arg(frames).arg(frames / 24.0, 0, 'f', 2));
        const std::shared_ptr<MediaBackend> backend = createPlatformMediaBackend();
        QElapsedTimer t;
        t.start();
        if (backend) {
            const MediaCapabilities& c = backend->capabilities();
            say(QString("Capacidades: %1 em %2 ms (abriram: %3; recusados: %4)").arg(c.backend).arg(t.elapsed())
                    .arg(c.workingEncoders.join(", "), c.rejectedEncoders.join(", ")));
        }
        // 1. prévia (o que a janela gera em segundo plano a cada mudança)
        const auto previewCost = [&](ExportSettings s, const QString& label) {
            ExportFrameSource src(snap, s);
            t.restart();
            if (s.kind == ExportKind::Gif)
                src.gifQuantizer(); // paleta (16 amostras) — uma vez por mudança de escolha
            const double paletteMs = double(t.nsecsElapsed()) / 1e6;
            std::vector<double> v;
            for (int i = 0; i < std::min(frames, 8); ++i) {
                t.restart();
                const QImage img = src.preview(i);
                v.push_back(double(t.nsecsElapsed()) / 1e6);
            }
            say(QString("P prévia %1: %2%3").arg(label, fmt(stats(v)), s.kind == ExportKind::Gif ? QString(" (paleta: %1 ms)").arg(paletteMs, 0, 'f', 1) : QString()));
        };
        ExportSettings vs;
        vs.kind = ExportKind::Video;
        previewCost(vs, "vídeo 1080p");
        ExportSettings gs;
        gs.kind = ExportKind::Gif;
        previewCost(gs, "GIF 1080p, 256 cores, Floyd-Steinberg");
        gs.gif.dither = GifDither::Ordered;
        gs.gif.colors = 32;
        previewCost(gs, "GIF 1080p, 32 cores, ordenado");
        ExportSettings js;
        js.kind = ExportKind::Image;
        js.imageFormat = ImageFormat::Jpg;
        previewCost(js, "JPG 1080p (comprime e descomprime)");
        // 2. exportações completas
        QTemporaryDir dir;
        const auto run = [&](ExportSettings s, const QString& name, const QString& label) {
            ExportJob job;
            job.snapshot = snap;
            job.settings = s;
            job.target = dir.filePath(name);
            std::atomic_bool cancel{false};
            resetPeak();
            const Mem before = memNow();
            t.restart();
            const ExportOutcome r = runExport(job, backend.get(), cancel);
            const double secs = double(t.nsecsElapsed()) / 1e9;
            const Mem after = memNow();
            if (!r.ok) {
                say(QString("E %1: FALHOU (%2)").arg(label, r.error));
                return;
            }
            say(QString("E %1: %2 s (%3 quadros/s), %4 KB, pico de memória +%5 MiB").arg(label).arg(secs, 0, 'f', 2)
                    .arg(r.encodedFrames / secs, 0, 'f', 1).arg(r.bytes / 1024).arg(after.peakMiB - before.rssMiB, 0, 'f', 0));
        };
        ExportSettings gif;
        gif.kind = ExportKind::Gif;
        gif.resolution = {ResolutionPreset::P480, 0, 0};
        run(gif, "anim.gif", "GIF 854x480, 256 cores, Floyd-Steinberg");
        gif.playback = ExportPlayback::PingPong;
        gif.gif.dither = GifDither::Ordered;
        gif.gif.colors = 64;
        run(gif, "pp.gif", "GIF 854x480 Ping Pong, 64 cores, ordenado");
        ExportSettings seq;
        seq.kind = ExportKind::ImageSequence;
        run(seq, "seq", "sequência PNG 1080p");
        if (backend && !backend->capabilities().video.isEmpty()) {
            ExportSettings v;
            v.kind = ExportKind::Video;
            for (const VideoEncoderInfo& e : backend->capabilities().video) {
                v.video.codec = e.codec;
                v.video.container = e.codec == VideoCodec::ProRes ? VideoContainer::Mov : VideoContainer::Mp4;
                v.transparent = e.codec == VideoCodec::ProRes && e.alpha;
                v.video.proresProfile = v.transparent ? ProResProfile::P4444 : ProResProfile::Hq;
                v.video.audio = AudioCodec::Aac;
                run(v, QString("v-%1.%2").arg(e.encoder, videoContainerSuffix(v.video.container)),
                    QString("%1 1080p%2 + AAC").arg(e.label, v.transparent ? " 4444 com alfa" : ""));
            }
            v = {};
            v.kind = ExportKind::Video;
            v.resolution = {ResolutionPreset::P2160, 0, 0};
            run(v, "v-4k.mp4", "H.264 4K (3840x2160, ampliado) + AAC");
        }
        return 0;
    }

    if (parser.isSet("import-probe")) { // fase 7
        QTemporaryDir dir;
        // 1. foto grande: JPEG 4000 x 3000 decodificado inteiro x já reduzido para 2x o Stage 960x540
        QImage photo(4000, 3000, QImage::Format_RGB32);
        QPainter pp(&photo);
        QLinearGradient grad(0, 0, 4000, 3000);
        grad.setColorAt(0, QColor(30, 90, 200));
        grad.setColorAt(1, QColor(240, 200, 40));
        pp.fillRect(photo.rect(), grad);
        for (int i = 0; i < 400; ++i)
            pp.fillRect(QRect((i * 97) % 3900, (i * 61) % 2900, 80, 80), QColor::fromHsv(i % 360, 200, 220));
        pp.end();
        const QString jpg = dir.filePath("foto.jpg");
        photo.save(jpg, "JPG", 90);
        photo = QImage();
        for (const QSize max : {QSize(), QSize(1920, 1080)}) {
            QElapsedTimer t;
            t.start();
            const media::DecodedImage d = media::decodeImage(jpg, max);
            say(QString("I foto JPEG 4000x3000 (%1 KB) %2: %3 ms, resultado %4x%5 (%6 MB de pixels)")
                    .arg(QFileInfo(jpg).size() / 1024).arg(max.isEmpty() ? "inteira" : "reduzida p/ 1920x1080").arg(t.elapsed())
                    .arg(d.image.width()).arg(d.image.height()).arg(double(d.image.sizeInBytes()) / (1 << 20), 0, 'f', 1));
        }
        // 2. GIF de 240 quadros 320x240 (tests/data/import/long.gif) num projeto 960x540: decodificar + gravar no documento
        {
            EditorController editor(AnimationSettings{}, 1);
            StageController stage(&editor, dir.filePath("i.ini"));
            SelectionController sel(&editor, &stage);
            FontLibrary fonts(dir.filePath("f"));
            TextController text(&editor, &stage, &fonts);
            AudioController audio(&editor);
            ImportController importer(&editor, &stage, &sel, &text, &audio);
            const QString gif = QStringLiteral(FLIPPAD_SOURCE_DIR "/tests/data/import/long.gif");
            QElapsedTimer t;
            t.start();
            importer.openFile(gif, "gif");
            importer.startGif();
            importer.waitForGif(120000);
            const qint64 ms = t.elapsed();
            qint64 bytes = 0;
            QSet<const CelContent*> seen;
            for (int i = 0; i < editor.document()->frameCount(); ++i)
                for (const CelPtr& c : editor.document()->frameAt(i).cels())
                    if (c && !seen.contains(c.get())) {
                        seen.insert(c.get());
                        for (const Stroke& s : c->strokes())
                            bytes += s.patch.pixels.size();
                    }
            say(QString("I GIF 240 quadros 320x240: %1 ms até entrar no projeto (%2 quadros, %3 conteúdos distintos, %4 MB de pixels)")
                    .arg(ms).arg(editor.document()->frameCount() - 1).arg(seen.size()).arg(double(bytes) / (1 << 20), 0, 'f', 1));
            // 3. texto: medir + desenhar (2 linhas, 48 px) e a prévia de um texto novo num quadro com desenho
            TextElement te;
            te.content = QStringLiteral("Olá, FlipPad!\nQuadro a quadro");
            te.pixelSize = 48.f;
            te.box = text::measure(te);
            Stroke ts;
            ts.brush.tool = ToolType::Text;
            ts.text = te;
            QImage img(800, 200, QImage::Format_ARGB32_Premultiplied);
            const int reps = 300;
            t.restart();
            for (int i = 0; i < reps; ++i) {
                te.box = text::measure(te);
                img.fill(Qt::transparent);
                StrokeRenderer::apply(img, QPoint(0, 0), ts);
            }
            say(QString("T texto 2 linhas 48 px: medir + desenhar %1 ms").arg(double(t.nsecsElapsed()) / 1e6 / reps, 0, 'f', 3));
            stage.selectTool("text");
            text.beginAt(100, 100);
            t.restart();
            for (int i = 0; i < 100; ++i) { // digitação: cada letra refaz a prévia
                text.setContent(QStringLiteral("Texto ") + QString::number(i));
                text.flushPreview();
            }
            say(QString("T prévia ao digitar (célula com GIF de 320x240): %1 ms por tecla").arg(double(t.nsecsElapsed()) / 1e6 / 100, 0, 'f', 3));
            text.cancel();
        }
        // 4. áudio: WAV de 3 min estéreo 44,1 kHz (31 MB): decodificar, forma de onda, mixagem de 10 ms
        {
            media::PcmAudio pcm;
            pcm.sampleRate = 44100;
            pcm.channels = 2;
            pcm.samples.resize(size_t(44100) * 2 * 180);
            for (size_t i = 0; i < pcm.samples.size(); ++i)
                pcm.samples[i] = qint16((i * 37) % 20000 - 10000);
            const QByteArray wav = media::encodeWav(pcm);
            QElapsedTimer t;
            t.start();
            QString error;
            const auto back = media::decodeWav(wav, AudioTrack::kMaxDurationUs, &error);
            const qint64 decodeMs = t.elapsed();
            t.restart();
            const QByteArray peaks = media::computePeaks(*back, AudioTrack::kPeakIntervalUs);
            const qint64 peaksMs = t.elapsed();
            say(QString("A WAV 3 min estéreo (%1 MB): decodificar %2 ms, forma de onda %3 ms (%4 valores, %5 KB no projeto)")
                    .arg(wav.size() / (1 << 20)).arg(decodeMs).arg(peaksMs).arg(peaks.size()).arg(peaks.size() / 1024));
            media::AudioMixer mixer;
            mixer.setSource(std::make_shared<media::PcmAudio>(*back));
            mixer.setOutputFormat(48000, 2);
            mixer.setWindow({0, 1'000'000, 170'000'000});
            mixer.setVolume(0.8f);
            std::vector<qint16> out(480 * 2);
            const int blocks = 20000;
            t.restart();
            for (int i = 0; i < blocks; ++i)
                mixer.render(out.data(), 480);
            say(QString("A mixagem com conversão 44,1 -> 48 kHz e volume: %1 µs por bloco de 10 ms (%2% de um núcleo)")
                    .arg(double(t.nsecsElapsed()) / 1e3 / blocks, 0, 'f', 2).arg(double(t.nsecsElapsed()) / blocks / 1e7 * 100.0, 0, 'f', 3)); // ns por bloco / 10 ms
            // salvar/abrir um projeto com esse áudio
            EditorController editor(AnimationSettings{}, 3);
            AudioTrack track;
            track.name = QStringLiteral("trilha");
            track.format = QStringLiteral("wav");
            track.data = wav;
            track.durationUs = back->durationUs();
            track.trimEndUs = track.durationUs;
            track.peaks = peaks;
            setSingleAudio(*editor.document(), track);
            const QString path = dir.filePath("audio.flippad.json");
            t.restart();
            QString err;
            ProjectSerializer::save(*editor.document(), path, &err);
            const qint64 saveMs = t.elapsed();
            t.restart();
            const LoadResult r = ProjectSerializer::load(path);
            say(QString("A projeto com o WAV de 3 min: salvar %1 ms, abrir %2 ms, arquivo %3 MB (%4)")
                    .arg(saveMs).arg(t.elapsed()).arg(QFileInfo(path).size() / (1 << 20)).arg(r.ok() ? "ok" : r.error));
        }
        return 0;
    }

    if (parser.isSet("gesture-probe")) { // fase 6
        // 1. reconhecedor: eventos de dois dedos (pan + pinça + rotação) e toques
        CanvasGestures g;
        QElapsedTimer t;
        const int events = 200000;
        t.start();
        qint64 now = 0;
        for (int i = 0; i < events; ++i) {
            if (i % 50 == 0)
                g.update({}, now += 400);
            const double a = (i % 50) * 0.02;
            g.update({{1, QPointF(400 - 100 * std::cos(a), 300 - 100 * std::sin(a))}, {2, QPointF(400 + 100 * std::cos(a) + i % 50, 300 + 100 * std::sin(a))}},
                     now += 8);
        }
        say(QString("G reconhecedor de gestos: %1 µs por evento de toque (%2 eventos)").arg(double(t.nsecsElapsed()) / 1e3 / events, 0, 'f', 3).arg(events));
        // 2. pintar a vista inteira (1280x800) de um quadro 1920x1080 com 300 traços: reta x girada
        AnimationSettings cfg;
        cfg.canvasWidth = 1920;
        cfg.canvasHeight = 1080;
        EditorController editor(cfg, 1);
        QRandomGenerator rng(9);
        for (int i = 0; i < 300; ++i) {
            editor.setBrushWidth(4 + rng.bounded(30));
            editor.setBrushColor(QColor::fromHsv(rng.bounded(360), 180, 200));
            InputSample s;
            s.position = QPointF(rng.bounded(1800) + 60, rng.bounded(960) + 60);
            editor.engine()->beginStroke(s);
            for (int k = 0; k < 10; ++k) {
                s.position += QPointF(rng.bounded(81) - 40, rng.bounded(81) - 40);
                editor.engine()->addSample(s);
            }
            editor.engine()->endStroke();
        }
        StageView view;
        view.setStageSize(QSize(1920, 1080));
        view.setWorkspace(editor.engine()->workspaceRect());
        view.setViewportSize(QSizeF(1280, 800));
        QImage target(1280, 800, QImage::Format_ARGB32_Premultiplied);
        const auto paint = [&] {
            std::vector<double> v;
            for (int k = 0; k < 20; ++k) {
                QPainter p(&target);
                p.setTransform(view.stageToViewport());
                t.start();
                editor.renderer()->paintStage(p, CompositeOptions{}, view.visibleStageRect());
                v.push_back(double(t.nsecsElapsed()) / 1e6);
            }
            return stats(v);
        };
        view.fit();
        const Stats straight = paint();
        view.rotateAt(30, QPointF(640, 400));
        const Stats turned = paint();
        view.fit();
        view.setZoom(2.0);
        const Stats zoomed = paint();
        view.rotateAt(30, QPointF(640, 400));
        const Stats zoomedTurned = paint();
        say(QString("G pintar a vista inteira 1280x800 (quadro 1920x1080, 300 traços), ajustada: reta %1 | girada 30° %2").arg(fmt(straight), fmt(turned)));
        say(QString("G idem com zoom 200%: reta %1 | girada 30° %2").arg(fmt(zoomed), fmt(zoomedTurned)));
        return 0;
    }

    if (parser.isSet("edit-probe")) { // fase 5: seleção, transformação e filtros num desenho grande
        AnimationSettings cfg;
        cfg.canvasWidth = 1920;
        cfg.canvasHeight = 1080;
        const int frames = qMax(2, F);
        EditorController editor(cfg, frames);
        QTemporaryDir dir;
        StageController stage(&editor, dir.filePath(QStringLiteral("i.ini")));
        TimelineController timeline(&editor, dir.filePath(QStringLiteral("t.ini")));
        SelectionController sel(&editor, &stage);
        sel.setTimeline(&timeline);
        AnimationDocument* d = editor.document();
        const LayerId layer = d->currentLayerId();
        QRandomGenerator rng(5);
        const auto drawLine = [&](QPointF a, QPointF b, double w, QColor c) {
            editor.setBrushWidth(w);
            editor.setBrushColor(c);
            InputSample s;
            s.position = a;
            editor.engine()->beginStroke(s);
            for (int k = 1; k <= 12; ++k) {
                s.position = a + (b - a) * (k / 12.0) + QPointF(0, 30 * std::sin(k));
                editor.engine()->addSample(s);
            }
            editor.engine()->endStroke();
        };
        for (int f = 0; f < frames; ++f) {
            editor.selectFrame(f);
            const int n = f == 0 ? 300 : 40;
            for (int i = 0; i < n; ++i)
                drawLine(QPointF(rng.bounded(1800) + 60, rng.bounded(960) + 60), QPointF(rng.bounded(1800) + 60, rng.bounded(960) + 60),
                         4 + rng.bounded(36), QColor::fromHsv(rng.bounded(360), 180, 200));
        }
        editor.selectFrame(0);
        const QRect ws = editor.engine()->workspaceRect();
        say(QString("E desenho grande: quadro 1920x1080, área de trabalho %1x%2, quadro 1 com 300 traços (4..40 px), %3 quadros com 40")
                .arg(ws.width()).arg(ws.height()).arg(frames - 1));
        QElapsedTimer t;
        const auto ms = [&] { return double(t.nsecsElapsed()) / 1e6; };
        const auto gesture = [&](const QString& mode, QPointF a, QPointF b) {
            sel.setMode(mode);
            sel.pointer(StageViewport::EditPress, a, 0);
            sel.pointer(StageViewport::EditDrag, (a + b) / 2, 0);
            sel.pointer(StageViewport::EditDrag, b, 0);
            sel.pointer(StageViewport::EditRelease, b, 0);
        };
        stage.selectTool(QStringLiteral("select"));
        // --- seleção ---
        t.start();
        gesture(QStringLiteral("rect"), QPointF(100, 100), QPointF(1700, 1000));
        say(QString("E selecionar retângulo 1600x900 (máscara + contorno): %1 ms").arg(ms(), 0, 'f', 1));
        t.start();
        gesture(QStringLiteral("ellipse"), QPointF(300, 150), QPointF(1500, 950));
        say(QString("E selecionar elipse 1200x800: %1 ms").arg(ms(), 0, 'f', 1));
        QPointF ink(960, 540);
        for (int k = 0; k < 400; ++k) { // um ponto com tinta para a seleção automática
            const QPointF p(rng.bounded(1800) + 60, rng.bounded(960) + 60);
            const CelRaster r = editor.engine()->celRaster(d->currentFrameId(), layer);
            if (r.rect().contains(p.toPoint()) && qAlpha(r.image.pixel(p.toPoint() - r.origin)) == 255) {
                ink = p;
                break;
            }
        }
        sel.setContiguous(true);
        t.start();
        gesture(QStringLiteral("auto"), ink, ink);
        say(QString("E seleção automática contígua (tolerância 24): %1 ms, %2 px selecionados").arg(ms(), 0, 'f', 1).arg(sel.mask().selectedPixels()));
        sel.setContiguous(false);
        t.start();
        gesture(QStringLiteral("auto"), ink, ink);
        say(QString("E seleção automática global (mesma cor no quadro todo): %1 ms").arg(ms(), 0, 'f', 1));
        t.start();
        sel.invert();
        say(QString("E inverter a seleção (com contorno): %1 ms").arg(ms(), 0, 'f', 1));
        // --- transformação: seleção parcial (pixels) ---
        gesture(QStringLiteral("rect"), QPointF(0, 0), QPointF(960, 1080));
        t.start();
        sel.beginTransform();
        say(QString("E começar a transformar metade do quadro (soltar o conteúdo): %1 ms").arg(ms(), 0, 'f', 1));
        std::vector<double> preview;
        for (int k = 1; k <= 30; ++k) {
            TransformState st = sel.transformState();
            st.rotation = k * 3;
            st.scaleX = st.scaleY = 1.0 - k * 0.01;
            st.translate += QPointF(3, 1);
            t.start();
            sel.setTransformState(st);
            sel.flushPreview();
            preview.push_back(ms());
        }
        say(QString("E pré-visualização a cada movimento (girar+escalar a metade do quadro, refeita do original): %1").arg(fmt(stats(preview))));
        t.start();
        sel.confirmTransform();
        say(QString("E confirmar (pixels prontos, 1 quadro): %1 ms").arg(ms(), 0, 'f', 1));
        editor.undo();
        // --- transformação do desenho inteiro (vetorial) ---
        sel.clear();
        t.start();
        sel.beginTransform();
        TransformState whole = sel.transformState();
        whole.scaleX = whole.scaleY = 0.8;
        whole.rotation = 30;
        sel.setTransformState(whole);
        sel.flushPreview();
        const double vprev = ms();
        t.start();
        sel.confirmTransform();
        const double vconf = ms();
        const CelPtr vc = d->cel(d->currentFrameId(), layer);
        int patches = 0;
        for (const Stroke& st : vc->strokes())
            patches += !st.patch.isEmpty();
        say(QString("E desenho inteiro girado 30° e 80%: começar+prévia %1 ms, confirmar %2 ms (vetorial: %3 traços refeitos, %4 pixels prontos)")
                .arg(vprev, 0, 'f', 1).arg(vconf, 0, 'f', 1).arg(vc->strokeCount()).arg(patches));
        t.start();
        editor.renderer()->composeFrame(d->currentFrameId());
        say(QString("E compor o quadro depois (rasterizar os traços refeitos): %1 ms").arg(ms(), 0, 'f', 1));
        editor.undo();
        // --- vários quadros ---
        timeline.selectRange(0, frames - 1);
        sel.setAllSelectedFrames(true);
        gesture(QStringLiteral("rect"), QPointF(0, 0), QPointF(960, 1080));
        sel.beginTransform();
        sel.nudge(120, 40);
        sel.rotateBy(10);
        t.start();
        sel.confirmTransform();
        say(QString("E confirmar a mesma transformação em %1 quadros (um passo no histórico): %2 ms").arg(frames).arg(ms(), 0, 'f', 1));
        editor.undo();
        sel.setAllSelectedFrames(false);
        timeline.selectRange(0, 0);
        // --- filtros na seleção (elipse 1200x800) ---
        gesture(QStringLiteral("ellipse"), QPointF(300, 150), QPointF(1500, 950));
        for (const QString& type : sel.filterTypes()) {
            sel.beginFilter(type);
            LayerEffect e = sel.draftEffect();
            if (type == QLatin1String("gaussian"))
                e.radius = 12;
            sel.setDraftEffect(e);
            t.start();
            sel.flushPreview();
            const double pv = ms();
            const bool allowed = sel.filterAllowed();
            t.start();
            const bool ok = sel.confirmFilter();
            const double cf = ms();
            say(QString("E filtro %1 na seleção (elipse 1200x800%2): prévia %3 ms, aplicar %4 ms%5")
                    .arg(SelectionController::effectLabel(e.type)).arg(type == QLatin1String("gaussian") ? ", raio 12" : "")
                    .arg(pv, 0, 'f', 1).arg(cf, 0, 'f', 1).arg(allowed ? QString() : QStringLiteral(" (recusado pelo orçamento)")));
            if (ok)
                editor.undo();
        }
        // --- efeitos da camada (não destrutivos): compor frio e quente ---
        sel.clear();
        for (const QString& type : sel.filterTypes()) {
            sel.beginFilter(type);
            LayerEffect e = sel.draftEffect();
            if (type == QLatin1String("gaussian"))
                e.radius = 12;
            sel.setDraftEffect(e);
            if (!sel.confirmFilter()) {
                say(QString("E efeito %1 na camada: recusado pelo orçamento").arg(SelectionController::effectLabel(e.type)));
                sel.cancelFilter();
                continue;
            }
            t.start();
            editor.renderer()->composeFrame(d->currentFrameId());
            const double cold = ms();
            t.start();
            editor.renderer()->composeFrame(d->currentFrameId());
            const double warm = ms();
            say(QString("E efeito %1 na camada: compor o quadro frio %2 ms, quente (cache) %3 ms")
                    .arg(SelectionController::effectLabel(e.type)).arg(cold, 0, 'f', 1).arg(warm, 0, 'f', 1));
            editor.undo();
        }
        // --- traço ao vivo numa camada com efeito: a vista refaz o efeito da camada a cada amostra ---
        for (bool withEffect : {false, true}) {
            if (withEffect) {
                sel.beginFilter(QStringLiteral("gaussian"));
                LayerEffect e = sel.draftEffect();
                e.radius = 8;
                sel.setDraftEffect(e);
                sel.confirmFilter();
            }
            QImage target(1920, 1080, QImage::Format_ARGB32_Premultiplied);
            CompositeOptions opt;
            std::vector<double> sample;
            InputSample s;
            s.position = QPointF(400, 500);
            editor.engine()->beginStroke(s);
            for (int k = 0; k < 24; ++k) {
                s.position += QPointF(20, (k % 2) ? 8 : -8);
                editor.engine()->addSample(s);
                t.start();
                QPainter p(&target);
                editor.renderer()->paintStage(p, opt, QRectF(s.position - QPointF(60, 60), QSizeF(120, 120)));
                p.end();
                sample.push_back(ms());
            }
            editor.engine()->endStroke();
            say(QString("E traço ao vivo, repintar a região suja a cada amostra, camada %1: %2")
                    .arg(withEffect ? QStringLiteral("COM desfoque (raio 8)") : QStringLiteral("sem efeito")).arg(fmt(stats(sample))));
        }
        // --- aplicar definitivamente (todos os quadros) ---
        t.start();
        sel.bakeLayerEffects();
        say(QString("E aplicar definitivamente o desfoque em %1 quadros: %2 ms").arg(frames).arg(ms(), 0, 'f', 1));
        say(QString("E memória: RSS %1 MiB").arg(memNow().rssMiB, 0, 'f', 0));
        return 0;
    }

    if (parser.isSet("brush-probe")) { // custo por amostra de cada pincel (Fase 3): o canvas inteiro nunca é refeito a cada movimento
        AnimationSettings cfg;
        cfg.canvasWidth = 1920;
        cfg.canvasHeight = 1080;
        const BrushLibrary lib;
        for (const BrushPreset& preset : lib.presets()) {
            for (const float size : {8.f, 40.f, 120.f}) {
                AnimationDocument doc(cfg, 1, LayerPreset::Single);
                DrawingEngine engine(&doc);
                QObject::connect(&engine, &DrawingEngine::strokeFinished, &doc,
                                 [&](quint64 f, quint64 l, const CelPtr&, const CelPtr& after) { doc.setCel(f, l, after); });
                engine.setWorkspaceRect(QRect(0, 0, cfg.canvasWidth, cfg.canvasHeight));
                if (preset.kind == BrushPreset::Kind::Smudge) { // tinta embaixo para misturar
                    BrushSettings ink = lib.find(QStringLiteral("flippad.guache"))->settings;
                    ink.width = 60;
                    ink.color = QColor("#1F63FF");
                    engine.setBrush(ink);
                    for (int row = 0; row < 8; ++row) {
                        InputSample a;
                        a.position = QPointF(80, 120 + row * 110);
                        engine.beginStroke(a);
                        for (int k = 1; k <= 30; ++k) {
                            a.position = QPointF(80 + k * 58, 120 + row * 110);
                            engine.addSample(a);
                        }
                        engine.endStroke();
                    }
                }
                BrushSettings b = preset.settings;
                b.width = size;
                b.tool = preset.kind == BrushPreset::Kind::Smudge ? ToolType::Smudge : ToolType::Brush;
                engine.setBrush(b);
                engine.setStabilization(preset.stabilization);
                std::vector<double> move, up;
                QElapsedTimer t;
                for (int i = 0; i < 12; ++i) {
                    InputSample p;
                    p.position = QPointF(150 + (i * 137) % 1500, 100 + (i * 89) % 800);
                    p.pressure = 0.6;
                    engine.beginStroke(p);
                    for (int k = 0; k < 60; ++k) {
                        p.position += QPointF(4, (k % 6 < 3) ? 2 : -2);
                        p.pressure = 0.3 + 0.7 * (k % 20) / 19.0;
                        t.start();
                        engine.addSample(p);
                        move.push_back(double(t.nsecsElapsed()) / 1e6);
                    }
                    t.start();
                    engine.endStroke();
                    up.push_back(double(t.nsecsElapsed()) / 1e6);
                }
                // reconstruir a camada inteira do zero (abrir o projeto / cache frio): todos os traços de uma vez
                const CelPtr cel = doc.cel(doc.currentFrameId(), doc.currentLayerId());
                QImage full(cfg.canvasWidth, cfg.canvasHeight, QImage::Format_ARGB32_Premultiplied);
                full.fill(Qt::transparent);
                t.start();
                if (cel)
                    StrokeRenderer::replayAt(full, QPoint(0, 0), cel->strokes());
                const double replay = double(t.nsecsElapsed()) / 1e6;
                say(QString("B %1 %2px | movimento (addSample) %3 | soltar %4 | refazer a camada (%5 traços) %6 ms")
                        .arg(preset.id, -28).arg(size, 3, 'f', 0).arg(fmt(stats(move))).arg(fmt(stats(up)))
                        .arg(cel ? cel->strokeCount() : 0).arg(replay, 0, 'f', 1));
            }
        }
        return 0;
    }

    if (parser.isSet("canvas-probe")) { // custo do traço por tamanho do quadro (e, com --workspace, do Backstage)
        struct Size { int w, h; const char* name; };
        for (const Size& sz : {Size{960, 540, "960x540 (padrão)"}, Size{1920, 1080, "1920x1080 (Full HD)"},
                                Size{2732, 2048, "2732x2048 (iPad Pro)"}, Size{4096, 4096, "4096x4096 (limite)"}}) {
            AnimationSettings cfg;
            cfg.canvasWidth = sz.w;
            cfg.canvasHeight = sz.h;
            AnimationDocument doc(cfg, 1, LayerPreset::Single);
            DrawingEngine engine(&doc);
            QObject::connect(&engine, &DrawingEngine::strokeFinished, &doc,
                             [&](quint64 f, quint64 l, const CelPtr&, const CelPtr& after) { doc.setCel(f, l, after); });
            WorkspaceLimits limits;
            limits.expansion = parser.value("workspace").toDouble();
            engine.setWorkspaceRect(limits.workspaceFor(QSize(sz.w, sz.h)));
            const QRect ws = engine.workspaceRect();
            qint64 liveMax = 0; // maior imagem ao vivo durante os traços (bytes)
            const Mem before = memNow();
            std::vector<double> down, move, up;
            QElapsedTimer t;
            for (int i = 0; i < 30; ++i) {
                InputSample p0;
                p0.position = QPointF(100 + (i * 37) % (sz.w - 200), 100 + (i * 53) % (sz.h - 200));
                t.start();
                engine.beginStroke(p0);
                down.push_back(double(t.nsecsElapsed()) / 1e6);
                InputSample p = p0;
                for (int k = 0; k < 24; ++k) {
                    p.position += QPointF(7, (k % 2) ? 5 : -5);
                    t.start();
                    engine.addSample(p);
                    move.push_back(double(t.nsecsElapsed()) / 1e6);
                    liveMax = std::max<qint64>(liveMax, qint64(engine.liveRasterRect().width()) * engine.liveRasterRect().height() * 4);
                }
                t.start();
                engine.endStroke();
                up.push_back(double(t.nsecsElapsed()) / 1e6);
            }
            const Mem after = memNow();
            say(QString("C %1 | área de trabalho %7x%8: caneta no papel (beginStroke) %2 | movimento (addSample) %3 | soltar %4 | "
                        "RSS +%5 MiB | maior imagem ao vivo %6 KiB")
                    .arg(sz.name).arg(fmt(stats(down))).arg(fmt(stats(move))).arg(fmt(stats(up)))
                    .arg(after.rssMiB - before.rssMiB, 0, 'f', 0).arg(double(liveMax) / 1024.0, 0, 'f', 0)
                    .arg(ws.width()).arg(ws.height()));
        }
        return 0;
    }

    if (parser.isSet("history")) {
        AnimationDocument doc({}, 1, LayerPreset::Single);
        DrawingEngine engine(&doc);
        UndoStack undo; // limite de 500 comandos, como no aplicativo
        QObject::connect(&engine, &DrawingEngine::strokeFinished, &doc,
                         [&](quint64 f, quint64 l, const CelPtr& before, const CelPtr& after) {
                             undo.push(std::make_unique<SetCelCommand>(&doc, f, l, before, after, QStringLiteral("Traço")));
                         });
        QRandomGenerator rng(7);
        const Mem m0 = memNow();
        QElapsedTimer t;
        std::vector<double> commit;
        for (int i = 1; i <= 3000; ++i) {
            InputSample s;
            s.position = QPointF(100 + rng.bounded(700), 100 + rng.bounded(300));
            engine.beginStroke(s);
            for (int k = 0; k < 24; ++k) {
                s.position += QPointF(rng.bounded(21) - 10, rng.bounded(21) - 10);
                engine.addSample(s);
            }
            t.start();
            engine.endStroke();
            commit.push_back(double(t.nsecsElapsed()) / 1e6);
            if (i == 500 || i == 1500 || i == 3000) {
                const Mem m = memNow();
                say(QString("H %1 traços numa célula (histórico %2 passos): RSS +%3 MiB | terminar traço: %4")
                        .arg(i).arg(undo.count()).arg(m.rssMiB - m0.rssMiB, 0, 'f', 1).arg(fmt(stats(commit))));
                commit.clear();
            }
        }
        return 0;
    }

    if (parser.isSet("playback-sim")) { // reprodução simulada: um tick por período, esperando entre eles
        const double fps = parser.value("playback-sim").toDouble();
        const double periodMs = 1000.0 / fps;
        Rig sim(buildProject(F, 2026, parser.value("strokes").toInt(), parser.value("layers").toInt()));
#if __has_include("drawing/CelRaster.h")
        sim.renderer->setPrefetchEnabled(parser.isSet("prefetch"));
        const quint64 prefetched = 0;
        Q_UNUSED(prefetched)
#endif
        const int ticks = qMin(F, 120);
        std::vector<double> cost;
        int dropped = 0;
        QElapsedTimer clock;
        clock.start();
        for (int i = 0; i < ticks; ++i) {
            const double due = i * periodMs;
            while (double(clock.nsecsElapsed()) / 1e6 < due) { // espera o próximo tick (deixa a thread de fundo trabalhar)
                QCoreApplication::processEvents();
                QThread::msleep(1);
            }
            const double lateStart = double(clock.nsecsElapsed()) / 1e6 - due;
            sim.doc->setCurrentIndex(i);
            const double c = sim.paintCurrent();
            cost.push_back(c);
            if (c + lateStart > periodMs)
                ++dropped; // este quadro não coube no período
        }
        say(QString("PS %1 fps (%2 ms/quadro), pré-carga %3: custo do tick na thread da interface: %4 | quadros fora do prazo: %5 de %6")
                .arg(fps).arg(periodMs, 0, 'f', 1).arg(parser.isSet("prefetch") ? "LIGADA" : "desligada").arg(fmt(stats(cost)))
                .arg(dropped).arg(ticks));
        return 0;
    }

    QElapsedTimer t;
    const Mem m0 = memNow();
    t.start();
    Rig rig(buildProject(F, 2026, parser.value("strokes").toInt(), parser.value("layers").toInt()));
    const double buildMs = double(t.nsecsElapsed()) / 1e6;
    const Mem m1 = memNow();
    say(QString("B construir o projeto: %1 ms | RSS +%2 MiB (dados vetoriais)").arg(buildMs, 0, 'f', 0).arg(m1.rssMiB - m0.rssMiB, 0, 'f', 1));

    { // reprodução: passada fria e passada seguinte
        std::vector<double> cold, warm;
        for (int i = 0; i < F; ++i) {
            rig.doc->setCurrentIndex(i);
            cold.push_back(rig.paintCurrent());
        }
        const Mem m = memNow();
        say(QString("P1 reprodução fria  (1ª passada): %1 | cache: %2 rasters, %3 MiB | RSS +%4 MiB")
                .arg(fmt(stats(cold))).arg(rig.engine->cache().entryCount()).arg(double(rig.engine->cache().bytesUsed()) / 1048576.0, 0, 'f', 1)
                .arg(m.rssMiB - m0.rssMiB, 0, 'f', 1));
        for (int i = 0; i < F; ++i) {
            rig.doc->setCurrentIndex(i);
            warm.push_back(rig.paintCurrent());
        }
        say(QString("P2 reprodução 2ª passada: %1 | refações acumuladas: %2")
                .arg(fmt(stats(warm))).arg(rig.engine->cache().renderCount()));
    }
    { // navegação aleatória (alternância frequente entre quadros), com onion skin ligado
        QRandomGenerator rng(11);
        std::vector<double> nav;
        for (int i = 0; i < 2000; ++i) {
            rig.doc->setCurrentIndex(rng.bounded(F));
            nav.push_back(rig.paintCurrent(true));
        }
        say(QString("N 2000 saltos aleatórios (onion ligado): %1").arg(fmt(stats(nav))));
    }
    { // miniaturas de todos os quadros
        t.start();
        std::vector<double> th;
        for (int i = 0; i < F; ++i) {
            QElapsedTimer one;
            one.start();
            rig.renderer->frameThumbnail(rig.doc->frameAt(i).id(), 112);
            th.push_back(double(one.nsecsElapsed()) / 1e6);
        }
        say(QString("T miniaturas (112 px) de %1 quadros: total %2 ms | por quadro: %3 | %4 MiB retidos")
                .arg(F).arg(double(t.nsecsElapsed()) / 1e6, 0, 'f', 0).arg(fmt(stats(th))).arg(double(rig.renderer->thumbnailBytes()) / 1048576.0, 0, 'f', 1));
    }
    { // operações de quadro com histórico, conferindo o modelo da timeline
        TimelineModel model(rig.doc.get());
        UndoStack undo;
        undo.setUndoLimit(0);
        QRandomGenerator rng(5);
        t.start();
        const int ops = 300;
        for (int i = 0; i < ops; ++i) {
            const int n = rig.doc->frameCount();
            switch (rng.bounded(4)) {
            case 0:
                undo.push(std::make_unique<AddFrameCommand>(rig.doc.get(), rig.doc->allocateFrameId(), rng.bounded(n + 1)));
                break;
            case 1:
                rig.doc->setCurrentIndex(rng.bounded(n));
                undo.push(std::make_unique<DuplicateFrameCommand>(rig.doc.get(), rig.doc->currentFrameId(),
                                                                  rig.doc->frameAt(rig.doc->currentIndex()).duplicated(rig.doc->allocateFrameId())));
                break;
            case 2:
                if (n > 2) {
                    rig.doc->setCurrentIndex(rng.bounded(n));
                    undo.push(std::make_unique<DeleteFrameCommand>(rig.doc.get(), rig.doc->currentFrameId()));
                }
                break;
            default:
                if (n > 2) {
                    const int from = rng.bounded(n);
                    undo.push(std::make_unique<MoveFrameCommand>(rig.doc.get(), from, (from + 1 + rng.bounded(n - 1)) % n));
                }
                break;
            }
        }
        const double opsMs = double(t.nsecsElapsed()) / 1e6;
        bool consistent = model.rowCount() == rig.doc->frameCount();
        for (int i = 0; i < model.rowCount() && consistent; ++i)
            consistent = model.data(model.index(i), TimelineModel::FrameIdRole).toULongLong() == rig.doc->frameAt(i).id();
        t.start();
        while (undo.canUndo())
            undo.undo();
        const double undoMs = double(t.nsecsElapsed()) / 1e6;
        t.start();
        while (undo.canRedo())
            undo.redo();
        say(QString("O %1 operações de quadro: %2 ms (%3 ms/op) | desfazer tudo %4 ms | refazer tudo %5 ms | timeline consistente: %6")
                .arg(ops).arg(opsMs, 0, 'f', 1).arg(opsMs / ops, 0, 'f', 3).arg(undoMs, 0, 'f', 1)
                .arg(double(t.nsecsElapsed()) / 1e6, 0, 'f', 1).arg(consistent ? "sim" : "NÃO"));
    }
    if (!parser.isSet("skip-io")) {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("estresse.flippad.json"));
        const QString oldPath = dir.filePath(QStringLiteral("antigo.json"));
        QString error;

        // 1) a "foto" do projeto: é só o que a thread da interface paga ao salvar em segundo plano
        t.start();
        const ProjectSnapshot snap = ProjectSerializer::snapshot(*rig.doc);
        const double snapMs = double(t.nsecsElapsed()) / 1e6;

        // 2) método anterior: árvore JSON inteira na memória + gravação (bloqueava a interface por este tempo)
        resetPeak();
        Mem before = memNow();
        t.start();
        {
            const QByteArray bytes = ProjectSerializer::toJson(snap).toJson(QJsonDocument::Compact);
            QSaveFile f(oldPath);
            f.open(QIODevice::WriteOnly);
            f.write(bytes);
            f.commit();
        }
        const double oldMs = double(t.nsecsElapsed()) / 1e6;
        const double oldPeak = memNow().peakMiB - before.peakMiB;

        // 3) gravação por fluxo (roda em outra thread no aplicativo)
        resetPeak();
        before = memNow();
        t.start();
        const bool saved = ProjectSerializer::save(snap, path, &error);
        const double streamMs = double(t.nsecsElapsed()) / 1e6;
        const double streamPeak = memNow().peakMiB - before.peakMiB;
        say(QString("I salvar: thread da interface paga só a foto = %1 ms | gravar por fluxo (outra thread) %2 ms, pico de RSS +%3 MiB (%4)"
                    " | método anterior (árvore JSON, bloqueava a interface) %5 ms, pico +%6 MiB | arquivo %7 MiB")
                .arg(snapMs, 0, 'f', 2).arg(streamMs, 0, 'f', 0).arg(streamPeak, 0, 'f', 0).arg(saved ? "ok" : "FALHOU: " + error)
                .arg(oldMs, 0, 'f', 0).arg(oldPeak, 0, 'f', 0).arg(double(QFileInfo(path).size()) / 1048576.0, 0, 'f', 1));

        // 4) abrir: ler + validar (outra thread) e depois montar o documento (thread da interface)
        rig.engine->cache().clear();
        rig.renderer.reset();
        rig.engine.reset();
        rig.doc.reset();
        resetPeak();
        before = memNow();
        t.start();
        ParsedProject parsed = ProjectSerializer::parseFile(path);
        const double parseMs = double(t.nsecsElapsed()) / 1e6;
        const double parsePeak = memNow().peakMiB - before.peakMiB;
        t.start();
        QString why;
        auto reopened = parsed.ok() ? AnimationDocument::fromScene(parsed.settings, std::move(parsed.scene), parsed.currentLayer,
                                                                    parsed.currentFrame, &why)
                                    : nullptr;
        const double buildMs = double(t.nsecsElapsed()) / 1e6;
        say(QString("I abrir: ler+validar (outra thread) %1 ms, pico +%2 MiB | montar o documento (thread da interface) %3 ms (%4)")
                .arg(parseMs, 0, 'f', 0).arg(parsePeak, 0, 'f', 0).arg(buildMs, 0, 'f', 1)
                .arg(reopened ? "ok" : "FALHOU: " + parsed.error + why));
    }
    return 0;
}
