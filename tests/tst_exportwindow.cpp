// V.3 fase 8 — controlador da JANELA DE EXPORTAÇÃO (sem QML): só opções reais, correções automáticas, prévia gerada
// pela mesma conta da exportação (nunca uma captura da tela) e que muda com as escolhas, miniaturas, durações
// personalizadas, nomes de destino, exportação sem travar a interface e cancelamento.
#include <QDir>
#include <algorithm>
#include <QElapsedTimer>
#include <QSet>
#include <QTemporaryDir>
#include <QtTest>

#include "ExportFixtures.h"
#include "app/ExportController.h"
#include "drawing/Paper.h"

using namespace flippad;
using namespace flippad::testing;

namespace {

AnimationSettings small(int fps = 12)
{
    AnimationSettings s;
    s.canvasWidth = 200;
    s.canvasHeight = 100;
    s.framesPerSecond = fps;
    return s;
}

struct Rig {
    QTemporaryDir dir;
    EditorController editor{small(), 4};
    std::unique_ptr<ExportController> exporter;
    Rig()
    {
        editor.setProjectsFolder(dir.filePath(QStringLiteral("projetos")));
        markFrames(*editor.document());
        exporter = std::make_unique<ExportController>(&editor);
        exporter->setExportFolder(dir.filePath(QStringLiteral("saida")));
        exporter->waitForCapabilities();
    }
    QVariant info(const char* key) const { return exporter->info().value(QLatin1String(key)); }
    QVariant option(const char* key) const { return exporter->options().value(QLatin1String(key)); }
    QImage preview()
    {
        if (!exporter->waitForPreview())
            return {};
        return exporter->previewImage();
    }
};

int distinctOpaqueColors(const QImage& img)
{
    QSet<QRgb> colors;
    const QImage i = img.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < i.height(); ++y)
        for (int x = 0; x < i.width(); ++x)
            if (qAlpha(i.pixel(x, y)) == 255)
                colors.insert(i.pixel(x, y));
    return int(colors.size());
}

QStringList ids(const QVariant& list, bool onlyEnabled = false)
{
    QStringList out;
    for (const QVariant& v : list.toList())
        if (!onlyEnabled || v.toMap().value("enabled").toBool())
            out << v.toMap().value("id").toString();
    return out;
}

} // namespace

class TstExportWindow : public QObject {
    Q_OBJECT
private slots:
    void onlyRealOptionsAreOfferedAndImpossibleOnesAreSwitchedOff()
    {
        Rig r;
        if (!r.exporter->mediaBackend())
            QSKIP("compilação sem FFmpeg");
        QCOMPARE(r.option("kind").toString(), QStringLiteral("video"));
        const MediaCapabilities& caps = r.exporter->mediaBackend()->capabilities();
        // a lista de codecs é exatamente a dos encoders que abriram; ProRes aparece, mas só habilitado no MOV
        QStringList expected;
        for (const VideoEncoderInfo& e : caps.video)
            expected << (e.codec == VideoCodec::H264 ? "h264" : e.codec == VideoCodec::Hevc ? "hevc" : "prores");
        QCOMPARE(ids(r.info("codecs")), expected);
        if (caps.encoderFor(VideoCodec::ProRes)) {
            QVERIFY(!ids(r.info("codecs"), true).contains("prores"));
            r.exporter->set("codec", "prores");
            QCOMPARE(r.option("codec").toString(), QStringLiteral("h264")); // no MP4 não vale: continua no H.264
            r.exporter->set("container", "mov");
            r.exporter->set("codec", "prores");
            QCOMPARE(r.option("codec").toString(), QStringLiteral("prores"));
            // voltar para MP4 com ProRes: o codec passa a ser um que vai no MP4
            r.exporter->set("container", "mp4");
            QVERIFY(r.option("codec").toString() != QLatin1String("prores"));
            r.exporter->set("container", "mov");
            r.exporter->set("codec", "prores");
            r.exporter->set("proresProfile", "4444");
            r.exporter->set("transparent", true);
            QVERIFY(r.option("transparent").toBool());
            r.exporter->set("proresProfile", "hq"); // sem alfa: a transparência se desliga e o motivo aparece
            QVERIFY(!r.option("transparent").toBool());
            QVERIFY(r.info("transparencyReason").toString().contains(QStringLiteral("4444")));
        }
        // PCM só no MOV; no MP4 ele aparece desabilitado e a escolha cai para AAC
        r.exporter->set("container", "mov");
        r.exporter->set("audioCodec", "pcm");
        QCOMPARE(r.option("audioCodec").toString(), QStringLiteral("pcm"));
        r.exporter->set("container", "mp4");
        QCOMPARE(r.option("audioCodec").toString(), QStringLiteral("aac"));
        QVERIFY(!ids(r.info("audioCodecs"), true).contains("pcm"));
        // H.264 nunca oferece transparência
        r.exporter->set("codec", "h264");
        QVERIFY(!r.info("transparencyAvailable").toBool());
    }

    void capabilitiesAreDetectedOffTheInterfaceThread()
    {
        QTemporaryDir dir;
        EditorController editor{small(), 2};
        QElapsedTimer t;
        t.start();
        ExportController exporter(&editor);
        QVERIFY2(t.elapsed() < 100, qPrintable(QStringLiteral("o construtor levou %1 ms").arg(t.elapsed())));
        if (!exporter.mediaBackend())
            QSKIP("compilação sem FFmpeg");
        QTRY_VERIFY_WITH_TIMEOUT(exporter.capabilitiesReady(), 10000); // chega sozinho, pelo laço de eventos
        QCOMPARE(exporter.options().value("kind").toString(), exporter.mediaBackend()->capabilities().video.isEmpty() ? QStringLiteral("gif") : QStringLiteral("video"));
    }

    void withoutAVideoBackendTheWindowOffersGifAndImagesOnly()
    {
        Rig r;
        r.exporter->setMediaBackend(nullptr);
        QVERIFY(!r.info("videoAvailable").toBool());
        QVERIFY(r.info("videoReason").toString().contains(QStringLiteral("FFmpeg")));
        QCOMPARE(r.option("kind").toString(), QStringLiteral("gif"));
        r.exporter->set("kind", "video");
        QCOMPARE(r.option("kind").toString(), QStringLiteral("gif"));
        QVERIFY(r.info("codecs").toList().isEmpty());
        QVERIFY(r.info("canExport").toBool());
    }

    void thePreviewIsTheExportRenderingAndFollowsTheSettings()
    {
        Rig r;
        r.exporter->set("kind", "gif");
        r.exporter->open();
        r.exporter->setPreviewStep(2);
        QImage p = r.preview();
        QCOMPARE(p.size(), QSize(200, 100));
        // pixel a pixel igual ao que a exportação produz (mesma conta; nada da tela do editor)
        ExportSnapshot snap;
        snap.settings = r.editor.document()->settings();
        snap.scene = r.editor.document()->scene();
        ExportFrameSource source(snap, r.exporter->settings());
        QCOMPARE(p.convertToFormat(QImage::Format_ARGB32_Premultiplied), source.preview(2));
        // paleta: 3 cores e sem dithering -> no máximo 3 cores na prévia
        r.exporter->set("gifColors", 3);
        r.exporter->set("gifDither", "none");
        p = r.preview();
        QVERIFY2(distinctOpaqueColors(p) <= 3, qPrintable(QString::number(distinctOpaqueColors(p))));
        // dithering ordenado muda a prévia; intensidade 0 = igual a sem dithering
        r.exporter->set("gifDither", "ordered");
        r.exporter->set("gifDitherStrength", 0);
        const QImage noDither = r.preview();
        QCOMPARE(noDither, p);
        r.exporter->set("gifDitherStrength", 100);
        QVERIFY(r.preview() != p);
        // transparência: o fundo some da prévia (o xadrez é só da interface: a imagem tem alfa 0 ali)
        r.exporter->set("transparent", true);
        p = r.preview();
        QCOMPARE(qAlpha(p.pixel(150, 80)), 0);
        // resolução: a prévia tem o tamanho de saída
        r.exporter->set("resolution", "480p");
        QCOMPARE(r.preview().size(), QSize(960, 480));
        r.exporter->set("customWidth", 300);
        QCOMPARE(r.preview().size(), QSize(300, 150));
        QCOMPARE(r.info("outputWidth").toInt(), 300);
        // JPG mostra a compressão: com qualidade 5 a prévia difere do PNG
        r.exporter->set("kind", "image");
        r.exporter->set("imageFormat", "png");
        const QImage png = r.preview();
        r.exporter->set("imageFormat", "jpg");
        QVERIFY(!r.option("transparent").toBool()); // JPG não tem alfa
        r.exporter->set("jpegQuality", 5);
        const QImage jpg = r.preview();
        QCOMPARE(jpg.size(), png.size());
        QVERIFY(jpg != png);
        QCOMPARE(qAlpha(jpg.pixel(150, 80)), 255); // o papel por baixo, nunca transparente
    }

    void thumbnailsFollowThePlaybackOrder()
    {
        Rig r;
        r.exporter->set("kind", "video");
        r.exporter->set("playback", "pingpong");
        r.exporter->open();
        QCOMPARE(r.info("stepCount").toInt(), 7); // 0 1 2 3 2 1 0
        QTRY_VERIFY(!r.exporter->thumbnailForStep(6).isNull());
        QVERIFY(r.exporter->stepReversed(4));
        QCOMPARE(r.exporter->thumbnailForStep(4), r.exporter->thumbnailForStep(2)); // a volta mostra o mesmo quadro
        QCOMPARE(r.exporter->thumbnailForStep(6), r.exporter->thumbnailForStep(0));
        QVERIFY(r.exporter->thumbnailForStep(1) != r.exporter->thumbnailForStep(0));
        QCOMPARE(r.exporter->thumbnailForStep(0).height(), 72);
        r.exporter->set("kind", "gif"); // GIF repetindo: a volta não repete o quadro 0
        QCOMPARE(r.info("stepCount").toInt(), 6);
    }

    void customGifDurationsAreSetPerFrameAndShownOnTheThumbnails()
    {
        Rig r;
        r.exporter->set("kind", "gif");
        r.exporter->set("playback", "pingpong");
        r.exporter->open();
        QCOMPARE(r.exporter->stepLabel(1), QStringLiteral("2 · 90 ms")); // 12 fps: 80/90 ms pelo tempo acumulado
        r.exporter->setPreviewStep(1);
        r.exporter->setStepDelay(500);
        QCOMPARE(r.option("gifTiming").toString(), QStringLiteral("custom"));
        QCOMPARE(r.exporter->stepLabel(1), QStringLiteral("2 · 500 ms"));
        QCOMPARE(r.exporter->stepLabel(5), QStringLiteral("2 · 500 ms")); // a volta do mesmo quadro
        QCOMPARE(r.info("stepDelayMs").toInt(), 500);
        r.exporter->setAllDelays(200);
        QCOMPARE(r.exporter->stepLabel(1), QStringLiteral("2 · 200 ms"));
        r.exporter->resetDelays();
        QCOMPARE(r.option("gifTiming").toString(), QStringLiteral("auto"));
        QCOMPARE(r.exporter->stepLabel(1), QStringLiteral("2 · 90 ms"));
    }

    void exportingKeepsTheInterfaceRespondingAndCanBeCancelled()
    {
        Rig r;
        if (!r.exporter->mediaBackend() || !r.exporter->mediaBackend()->capabilities().encoderFor(VideoCodec::H264))
            QSKIP("sem H.264");
        // trabalho grande: 4 quadros de 40 ticks em 1080p
        for (int i = 0; i < 4; ++i)
            r.editor.document()->setFrameHold(i, 40);
        r.exporter->set("kind", "video");
        r.exporter->set("resolution", "1080p");
        QSignalSpy finished(r.exporter.get(), &ExportController::finished);
        QElapsedTimer clock;
        clock.start();
        QVERIFY(r.exporter->startExport());
        QVERIFY2(clock.elapsed() < 200, "startExport bloqueou a interface");
        QVERIFY(r.exporter->isBusy());
        QVERIFY(!r.exporter->startExport()); // uma por vez
        // o laço de eventos continua girando: um temporizador de 16 ms nunca atrasa mais que 100 ms
        QTimer tick;
        qint64 last = clock.elapsed(), worst = 0;
        int ticks = 0;
        connect(&tick, &QTimer::timeout, this, [&] {
            worst = std::max(worst, clock.elapsed() - last);
            last = clock.elapsed();
            ++ticks;
        });
        tick.start(16);
        QTRY_VERIFY_WITH_TIMEOUT(r.exporter->progress() > 0.2, 30000);
        qInfo("interface: %d ticks, pior intervalo %lld ms, progresso %.0f%%", ticks, worst, r.exporter->progress() * 100);
        QVERIFY2(worst < 100, qPrintable(QStringLiteral("o laço de eventos parou %1 ms").arg(worst)));
        r.exporter->cancel();
        QVERIFY(finished.wait(30000));
        QVERIFY(!finished.first().at(0).toBool());
        QVERIFY(r.exporter->status().contains(QStringLiteral("cancelada")));
        QVERIFY(QDir(r.dir.filePath("saida")).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty());
        // e uma nova exportação depois do cancelamento conclui
        for (int i = 0; i < 4; ++i)
            r.editor.document()->setFrameHold(i, 1);
        r.exporter->set("resolution", "document");
        finished.clear();
        QVERIFY(r.exporter->startExport());
        QVERIFY(finished.wait(30000));
        QVERIFY2(finished.first().at(0).toBool(), qPrintable(finished.first().at(1).toString()));
        QVERIFY(r.exporter->status().startsWith(QStringLiteral("Vídeo salvo em")));
        QVERIFY(QFileInfo::exists(r.exporter->lastPath()));
    }

    void destinationsNeverOverwriteAnEarlierExport()
    {
        Rig r;
        r.exporter->set("kind", "gif");
        r.exporter->set("fileName", "Minha animação: teste/1");
        const QString first = r.exporter->targetPath();
        QCOMPARE(QFileInfo(first).fileName(), QStringLiteral("Minha animação_ teste_1.gif"));
        QSignalSpy finished(r.exporter.get(), &ExportController::finished);
        QVERIFY(r.exporter->startExport());
        QVERIFY(finished.wait(10000));
        QVERIFY(finished.first().at(0).toBool());
        QCOMPARE(QFileInfo(r.exporter->targetPath()).fileName(), QStringLiteral("Minha animação_ teste_1 (2).gif"));
        r.exporter->set("kind", "sequence");
        QVERIFY(r.exporter->targetPath().endsWith(QStringLiteral(" - quadros")));
    }
};

QTEST_MAIN(TstExportWindow)
#include "tst_exportwindow.moc"
