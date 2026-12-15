// Mega Update, Parte 3 — TESTE DE PRODUÇÃO: um projeto realista do começo ao fim, com tudo o que as Partes 1 e 2
// trouxeram ao mesmo tempo (várias camadas, pincéis v3 com ponta de imagem, dispersão e afinar, Blob, linha viva,
// camada de imagem, áudio na Área de Áudio, vídeo como camada quando há FFmpeg, efeitos com chaves e animados).
// Confere: desfazer tudo e refazer tudo volta igual; salvar, fechar e reabrir dá os mesmos quadros pixel a pixel;
// exportar GIF e sequência PNG (e MP4 com áudio, com FFmpeg) dá arquivos válidos com o número certo de quadros.
// Os tempos são impressos (não são metas do teste).
#include <QBuffer>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <QtTest>

#include "app/AudioController.h"
#include "app/EditorController.h"
#include "app/EffectCatalog.h"
#include "app/FontLibrary.h"
#include "app/ImportController.h"
#include "app/MediaLayerController.h"
#include "app/SelectionController.h"
#include "app/StageController.h"
#include "app/TextController.h"
#include "app/TimelineController.h"
#include "domain/Effects.h"
#include "export/ExportPipeline.h"
#include "export/FrameExporter.h"
#include "history/Commands.h"
#include "media/GifImport.h"
#include "persistence/ProjectSerializer.h"
#if FLIPPAD_HAS_FFMPEG
#include "ffmpeg/FfmpegBackend.h"
#endif

using namespace flippad;

namespace {
constexpr int kFrames = 24;

AnimationSettings settings()
{
    AnimationSettings s;
    s.canvasWidth = 640;
    s.canvasHeight = 360;
    s.framesPerSecond = 24;
    return s;
}

QByteArray pngOf(const QImage& img)
{
    QByteArray out;
    QBuffer b(&out);
    b.open(QIODevice::WriteOnly);
    img.save(&b, "PNG");
    return out;
}

struct Studio {
    QTemporaryDir dir;
    EditorController editor{settings(), kFrames};
    StageController stage{&editor, dir.filePath(QStringLiteral("interface.ini"))};
    TimelineController timeline{&editor, dir.filePath(QStringLiteral("timeline.ini"))};
    SelectionController sel{&editor, &stage};
    FontLibrary fonts{dir.filePath(QStringLiteral("Fontes"))};
    TextController text{&editor, &stage, &fonts};
    AudioController audio{&editor};
    ImportController importer{&editor, &stage, &sel, &text, &audio};
    MediaLayerController media{&editor};
    Studio()
    {
        sel.setTimeline(&timeline);
        media.setAudio(&audio);
    }
    AnimationDocument* doc() { return editor.document(); }
    void stroke(const BrushSettings& b, QPointF a, QPointF c, int samples = 18)
    {
        editor.engine()->setBrush(b);
        InputSample s;
        s.position = a;
        s.pressure = 0.4f;
        s.hasPressure = true;
        s.device = InputDevice::Stylus;
        editor.engine()->beginStroke(s);
        for (int i = 1; i <= samples; ++i) {
            const double t = double(i) / samples;
            s.position = a + (c - a) * t + QPointF(0, 14 * std::sin(t * 6.28));
            s.pressure = float(0.3 + 0.7 * std::sin(t * 3.14));
            editor.engine()->addSample(s);
        }
        editor.engine()->endStroke();
    }
    QList<QImage> frames()
    {
        const OfflineRenderer r(doc()->settings(), doc()->scene());
        QList<QImage> out;
        for (int i = 0; i < r.frameCount(); ++i)
            out << r.render(i, true);
        return out;
    }
};

int differing(const QImage& a, const QImage& b)
{
    if (a.size() != b.size())
        return a.width() * a.height();
    int n = 0;
    for (int y = 0; y < a.height(); ++y)
        for (int x = 0; x < a.width(); ++x)
            n += a.pixel(x, y) != b.pixel(x, y);
    return n;
}
} // namespace

class TstProduction : public QObject {
    Q_OBJECT
private slots:
    void aRealProjectSurvivesUndoReopenAndExport()
    {
        QElapsedTimer clock;
        clock.start();
        Studio s;
        AnimationDocument* d = s.doc();
        while (d->layerCount() < 7)
            s.editor.addLayer();
        QCOMPARE(d->layerCount(), 7);

        // --- desenho: 3 camadas com pincéis diferentes em todos os quadros
        BrushSettings ink;
        ink.engine = BrushEngine::Dab;
        ink.width = 9;
        ink.color = QColor(30, 30, 60);
        ink.taperStart = 0.3f;
        ink.taperEnd = 0.4f;
        BrushSettings leaves = ink;
        leaves.width = 22;
        leaves.color = QColor(60, 150, 70);
        leaves.tip = QStringLiteral("flippad.tip.folha@1");
        leaves.scatter = 0.8f;
        leaves.sizeJitter = 0.4f;
        leaves.angleJitter = 0.6f;
        BrushSettings blob = ink;
        blob.width = 30;
        blob.color = QColor(240, 180, 60);
        blob.blob = true;
        BrushSettings boil = ink;
        boil.color = QColor(200, 40, 40);
        boil.animation = StrokeAnimation::preset(LineAnimation::LineBoil);
        for (int f = 0; f < kFrames; ++f) {
            s.editor.selectFrame(f);
            s.editor.selectLayer(d->layerAt(1).id);
            s.stroke(ink, QPointF(40 + f * 8, 60), QPointF(300 + f * 6, 200));
            s.stroke(boil, QPointF(80, 300), QPointF(560, 280 - f * 3));
            s.editor.selectLayer(d->layerAt(2).id);
            s.stroke(leaves, QPointF(400, 80 + f * 4), QPointF(600, 120));
            s.editor.selectLayer(d->layerAt(3).id);
            s.stroke(blob, QPointF(100 + f * 10, 180), QPointF(180 + f * 10, 230), 10);
        }
        // --- imagem como camada
        QImage photo(320, 180, QImage::Format_ARGB32);
        photo.fill(QColor(120, 170, 230));
        {
            QPainter p(&photo);
            p.fillRect(QRect(0, 120, 320, 60), QColor(90, 160, 90));
            p.setBrush(QColor(250, 220, 80));
            p.drawEllipse(QPoint(250, 50), 26, 26);
        }
        const QString photoPath = s.dir.filePath(QStringLiteral("paisagem.png"));
        {
            QFile f(photoPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(pngOf(photo));
        }
        s.editor.selectLayer(d->layerAt(0).id);
        QVERIFY(s.importer.openFile(photoPath, QStringLiteral("photo")));
        QVERIFY(s.importer.placeImage());
        QVERIFY(s.sel.confirmTransform());
        QCOMPARE(d->layerAt(d->currentLayerIndex()).content, LayerContent::Image);
        // --- vídeo como camada (só com FFmpeg)
#if FLIPPAD_HAS_FFMPEG
        QVERIFY(s.importer.openFile(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/video-frames.mp4"), QStringLiteral("video")));
        s.importer.setVideoAudio(false);
        QVERIFY(s.importer.placeVideo());
        QVERIFY(d->frameCount() >= kFrames);
#endif
        // --- áudio
        QVERIFY(s.audio.importAudio(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/tone24.wav")));
        QVERIFY(s.audio.hasAudio());
        // --- efeitos: com chaves numa camada, animado e artístico em outras
        const auto setEffects = [&](int layerIndex, const QList<LayerEffect>& effects) {
            const Layer before = d->layerAt(layerIndex);
            Layer after = before;
            after.effects = effects;
            s.editor.undoStack()->push(std::make_unique<UpdateLayerCommand>(d, before.id, before, after, QStringLiteral("efeitos")));
        };
        LayerEffect blur = effectui::defaults(EffectType::GaussianBlur);
        LayerEffect v0 = blur, v1 = blur;
        v0.radius = 1;
        v1.radius = 8;
        blur.keys = {EffectKey{0, v0.values(), EffectKey::Ease::Smooth}, EffectKey{kFrames - 1, v1.values(), EffectKey::Ease::Linear}};
        setEffects(2, {blur, effectui::defaults(EffectType::PaperTexture)});
        setEffects(3, {effectui::defaults(EffectType::Pulse), effectui::defaults(EffectType::CartoonOutline)});
        setEffects(1, {effectui::defaults(EffectType::FilmGrain)});
        const qint64 built = clock.restart();

        // --- desfazer tudo e refazer tudo: os quadros voltam iguais
        const QList<QImage> original = s.frames();
        const qint64 rendered = clock.restart();
        int steps = 0;
        while (s.editor.undoStack()->canUndo()) {
            s.editor.undoStack()->undo();
            ++steps;
        }
        QVERIFY(steps > kFrames * 4);
        while (s.editor.undoStack()->canRedo())
            s.editor.undoStack()->redo();
        const QList<QImage> redone = s.frames();
        QCOMPARE(redone.size(), original.size());
        for (int i = 0; i < original.size(); ++i)
            QVERIFY2(differing(redone[i], original[i]) == 0, qPrintable(QStringLiteral("quadro %1 depois de refazer").arg(i)));
        const qint64 undone = clock.restart();

        // --- salvar, fechar e reabrir: o mesmo projeto, quadro a quadro
        const QString path = s.dir.filePath(QStringLiteral("producao.flipad"));
        QVERIFY(s.editor.saveProject(path));
        const qint64 bytes = QFileInfo(path).size();
        LoadResult loaded = ProjectSerializer::load(path);
        QVERIFY2(loaded.ok(), qPrintable(loaded.error));
        QCOMPARE(loaded.document->layerCount(), d->layerCount());
        QCOMPARE(loaded.document->frameCount(), d->frameCount());
        QVERIFY(!d->scene().audio.isEmpty());
        QCOMPARE(loaded.document->scene().audio, d->scene().audio);
        const OfflineRenderer reopened(loaded.document->settings(), loaded.document->scene());
        for (int i = 0; i < original.size(); ++i)
            QVERIFY2(differing(reopened.render(i, true), original[i]) == 0, qPrintable(QStringLiteral("quadro %1 reaberto").arg(i)));
        const qint64 saved = clock.restart();

        // --- exportar: GIF e sequência PNG (e MP4 com áudio quando há FFmpeg)
        ExportJob job;
        job.snapshot.settings = d->settings();
        job.snapshot.scene = d->scene();
        std::atomic_bool cancel{false};
        job.settings.kind = ExportKind::Gif;
        job.settings.gif.colors = 64;
        job.target = s.dir.filePath(QStringLiteral("producao.gif"));
        ExportOutcome r = runExport(job, nullptr, cancel);
        QVERIFY2(r.ok, qPrintable(r.error));
        {
            QFile f(job.target);
            QVERIFY(f.open(QIODevice::ReadOnly));
            QCOMPARE(int(media::scanGif(f.readAll()).frames.size()), d->frameCount());
        }
        job.settings.kind = ExportKind::ImageSequence;
        job.settings.imageFormat = ImageFormat::Png;
        job.target = s.dir.filePath(QStringLiteral("quadros"));
        r = runExport(job, nullptr, cancel);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.files, d->frameCount());
        QCOMPARE(QImage(QDir(job.target).filePath(QStringLiteral("quadro-0001.png"))).size(), QSize(640, 360));
#if FLIPPAD_HAS_FFMPEG
        std::unique_ptr<MediaBackend> backend = createFfmpegBackend(true);
        job.settings.kind = ExportKind::Video;
        job.target = s.dir.filePath(QStringLiteral("producao.mp4"));
        r = runExport(job, backend.get(), cancel);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.probe.videoFrames, d->frameCount());
        QVERIFY(r.probe.audioSeconds > 0.2);
#endif
        const qint64 exported = clock.restart();
        qInfo().noquote() << QStringLiteral("produção: %1 quadros x %2 camadas, %3 traços | montar %4 ms | compor todos %5 ms | "
                                            "desfazer+refazer (%6 passos) %7 ms | salvar+reabrir %8 ms (%9 KB) | exportar %10 ms")
                                 .arg(d->frameCount()).arg(d->layerCount()).arg(kFrames * 4).arg(built).arg(rendered).arg(steps)
                                 .arg(undone).arg(saved).arg(bytes / 1024).arg(exported);
    }
};

QTEST_MAIN(TstProduction)
#include "tst_production.moc"
