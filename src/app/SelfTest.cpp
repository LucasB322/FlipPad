#include "app/SelfTest.h"

#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QEventLoop>
#include <QImage>
#include <QPainter>
#include <QTimer>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QQuickItem>

#include "brand/SplashScenes.h"
#include "brand/SvgArt.h"
#include <cstdio>

#include <QQmlComponent>
#include <QQmlEngine>

#include "app/AudioBackend.h"
#include "app/EditorController.h"
#include "app/ExportController.h"
#include "media/GifImport.h"
#include "drawing/StrokeRenderer.h"
#include "drawing/TextLayout.h"
#include "drawing/MediaRasterizer.h"
#include "media/AudioCodec.h"
#include "media/FileProbe.h"
#ifdef FLIPPAD_HAS_FFMPEG
#include "ffmpeg/FfmpegVideo.h"
#endif

namespace flippad {
namespace {

bool g_allOk = true;

void check(bool ok, const char* what)
{
    std::printf("SELFTEST %s: %s\n", ok ? "ok   " : "FALHOU", what);
    std::fflush(stdout);
    g_allOk = g_allOk && ok;
}

void waitMs(int ms) // espera processando eventos (a janela precisa desenhar)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

int countCloseTo(const QImage& img, const QColor& color, int tolerance)
{
    int n = 0;
    for (int y = 0; y < img.height(); ++y) {
        for (int x = 0; x < img.width(); ++x) {
            const QColor c = img.pixelColor(x, y);
            if (qAbs(c.red() - color.red()) <= tolerance && qAbs(c.green() - color.green()) <= tolerance &&
                qAbs(c.blue() - color.blue()) <= tolerance)
                ++n;
        }
    }
    return n;
}

} // namespace

int runSelfTest(QQuickWindow* window, EditorController& editor, const QString& outputPng)
{
    g_allOk = true;
    check(window != nullptr, "a janela principal foi criada");
    check(editor.layerCount() == 4 && editor.frameCount() == 3, "projeto novo com 4 camadas e 3 quadros");

    // 1) desenhar como o usuário: um traço vermelho largo pelo motor de desenho
    const QColor red("#E8453C");
    editor.setBrushColor(red);
    editor.setBrushWidth(30);
    InputSample sample;
    sample.position = QPointF(180, 270);
    editor.engine()->beginStroke(sample);
    for (int i = 1; i <= 40; ++i) {
        sample.position = QPointF(180 + i * 15, 270 + (i % 2 ? 6 : -6));
        editor.engine()->addSample(sample);
    }
    editor.engine()->endStroke();
    check(!editor.currentCelEmpty() && editor.canUndo(), "o traço foi desenhado e entrou no histórico");

    // 2) camadas, quadros, desfazer e refazer
    editor.addLayer();
    check(editor.layerCount() == 5, "camada adicionada");
    editor.addFrame();
    check(editor.frameCount() == 4, "quadro adicionado");
    editor.undo();
    editor.undo();
    check(editor.layerCount() == 4 && editor.frameCount() == 3, "desfazer reverte quadro e camada");
    editor.redo();
    editor.redo();
    check(editor.layerCount() == 5 && editor.frameCount() == 4, "refazer reaplica quadro e camada");
    editor.selectFrame(0);
    editor.selectLayer(editor.document()->layerAt(2).id);

    // 3) salvar e reabrir um projeto
    QTemporaryDir dir;
    editor.setProjectsFolder(dir.path());
    const bool saved = editor.saveProject();
    check(saved, "projeto salvo em disco");
    const QString path = editor.projectPath();
    check(editor.newProject(), "projeto novo criado");
    check(editor.openProject(path) && editor.layerCount() == 5 && editor.frameCount() == 4, "projeto reaberto com as camadas e quadros");
    editor.selectFrame(0);
    editor.selectLayer(editor.document()->layerAt(2).id);
    check(!editor.currentCelEmpty(), "o desenho voltou intacto depois de reabrir");

    // 4) importação, texto e áudio (V.3 fase 7): o pacote leva os decodificadores, as fontes e o seletor de arquivos?
    const QStringList formats = media::supportedImageFormats();
    check(formats.contains(QStringLiteral("png")) && formats.contains(QStringLiteral("jpeg")) && formats.contains(QStringLiteral("gif")) &&
              formats.contains(QStringLiteral("tiff")) && formats.contains(QStringLiteral("tga")),
          "decodificadores de imagem presentes (PNG, JPG, GIF, TIFF, TGA)");
    std::printf("SELFTEST info : formatos de imagem: %s; Qt Multimedia: %s\n", qPrintable(formats.join(QStringLiteral(", "))),
                platformHasMultimedia() ? "sim" : "não");
    // V.3.1: qual backend de áudio do Qt carregou NESTE pacote (no Windows, o plugin ffmpeg do Qt pode não achar as DLLs
    // dele). Só informação: o MP3 é do próprio FlipPad e funciona mesmo sem o som do Qt.
    std::printf("SELFTEST info : áudio do Qt: %s\n", qPrintable(audioBackendNote()));
    std::printf("SELFTEST info : decodificador de áudio: %s\n", qPrintable(audioDecoderNote()));
    {
        TextElement t;
        t.content = QStringLiteral("FlipPad");
        t.pixelSize = 40.f;
        t.color = QColor(0, 0, 0);
        t.box = text::measure(t);
        Stroke s;
        s.brush.tool = ToolType::Text;
        s.text = t;
        QImage img(240, 80, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        StrokeRenderer::apply(img, QPoint(0, 0), s);
        int ink = 0;
        for (int y = 0; y < img.height(); ++y)
            for (int x = 0; x < img.width(); ++x)
                ink += qAlpha(img.pixel(x, y)) > 128;
        check(t.box.width() > 40 && ink > 200, "texto medido e desenhado com as fontes do pacote");
    }
    {
        media::PcmAudio pcm;
        pcm.sampleRate = 8000;
        pcm.channels = 1;
        for (int i = 0; i < 800; ++i)
            pcm.samples.push_back(qint16((i % 20 - 10) * 1000));
        QString error;
        const auto back = media::decodeWav(media::encodeWav(pcm), 60'000'000, &error);
        check(back && back->samples == pcm.samples, "áudio WAV gravado e lido de volta");
    }
    // 5) exportação (V.3 fase 8): GIF (codificador próprio, existe sempre) e vídeo com o primeiro encoder que abriu
    {
        QTemporaryDir out;
        ExportJob job;
        job.snapshot.settings = editor.document()->settings();
        job.snapshot.scene = editor.document()->scene();
        job.settings.kind = ExportKind::Gif;
        job.settings.gif.colors = 32;
        job.target = out.filePath(QStringLiteral("teste.gif"));
        std::atomic_bool cancel{false};
        ExportOutcome r = runExport(job, nullptr, cancel);
        QFile gif(job.target);
        // quadros seguidos iguais viram um só no GIF: confere a duração total (ticks / FPS) em vez da contagem
        const int fps = editor.document()->settings().framesPerSecond;
        check(r.ok && gif.open(QIODevice::ReadOnly) &&
                  std::abs(media::scanGif(gif.readAll()).totalMs() - editor.document()->totalHoldCount() * 1000 / fps) <= 10,
              "GIF exportado e relido");
        const std::shared_ptr<MediaBackend> backend = createPlatformMediaBackend();
        std::printf("SELFTEST info : camadas de vídeo: %s\n",
                    MediaRasterizer::videoSupported() ? "sim (FFmpeg)" : "não nesta versão (sem FFmpeg): a opção aparece apagada");
        if (!backend) {
            std::printf("SELFTEST info : vídeo: indisponível nesta compilação (sem FFmpeg)\n");
        } else {
            const MediaCapabilities& caps = backend->capabilities();
            QStringList encoders;
            for (const VideoEncoderInfo& e : caps.video)
                encoders << e.encoder;
            std::printf("SELFTEST info : %s; vídeo: %s; AAC: %s\n", qPrintable(caps.backend),
                        encoders.isEmpty() ? "nenhum encoder" : qPrintable(encoders.join(QStringLiteral(", "))),
                        caps.aac ? qPrintable(caps.aacEncoder) : "não");
            if (!caps.video.isEmpty()) {
                job.settings.kind = ExportKind::Video;
                job.settings.video.codec = caps.video.first().codec;
                job.settings.video.container = caps.supports(VideoContainer::Mp4, job.settings.video.codec) ? VideoContainer::Mp4 : VideoContainer::Mov;
                job.target = out.filePath(QStringLiteral("teste.") + videoContainerSuffix(job.settings.video.container));
                r = runExport(job, backend.get(), cancel);
                check(r.ok && r.probe.videoFrames == editor.document()->totalHoldCount(), "vídeo exportado e relido pelo FFmpeg");
#ifdef FLIPPAD_HAS_FFMPEG
                // Mega Update: o mesmo vídeo lido de volta como camada de vídeo (cabeçalho e um quadro)
                QFile video(job.target);
                const QByteArray bytes = video.open(QIODevice::ReadOnly) ? video.readAll() : QByteArray();
                const VideoProbe probe = probeVideoData(bytes);
                FfmpegVideoReader reader(bytes);
                const QImage first = reader.frameAt(0, 4096);
                check(probe.ok && probe.width > 0 && !first.isNull() && first.size() == QSize(probe.width, probe.height),
                      "vídeo importável como camada (MP4/MOV lido quadro a quadro)");
#endif
            }
        }
    }
    if (window) {
        if (QQmlEngine* engine = qmlEngine(window)) {
            QQmlComponent dialogs(engine);
            dialogs.setData("import QtQuick\nimport QtQuick.Dialogs\nItem { FileDialog { } }", QUrl());
            check(dialogs.isReady(), "seletor de arquivos do sistema disponível (QtQuick.Dialogs)");
        }
    }

    // 4b) V.3 redesign: a marca vai dentro do executável e as telas novas existem (Teatro e abertura)
    {
        QString why;
        const flippad::brand::SvgArt logo = flippad::brand::SvgArt::load(QStringLiteral(":/branding/logo-vertical.svg"), &why);
        check(!logo.isNull() && logo.warnings().isEmpty(), "a logo da marca está no pacote e é lida sem avisos");
        check(!flippad::brand::SvgArt::load(QStringLiteral(":/branding/icone-app.svg")).isNull(), "o ícone da marca está no pacote");
        QImage splash(360, 640, QImage::Format_ARGB32_Premultiplied);
        QPainter p(&splash);
        flippad::brand::paintSplash(p, QSizeF(360, 640), 0, 2.9, 0.5);
        p.end();
        check(splash.pixelColor(180, 320) != QColor(0, 0, 0, 0), "a abertura é desenhada");
        check(window && window->findChild<QQuickItem*>(QStringLiteral("theaterView")) != nullptr, "o Teatro (projetos) foi carregado");
        check(window && window->findChild<QQuickItem*>(QStringLiteral("splashScene")) != nullptr, "a tela de abertura foi carregada");
    }

    // 5) reprodução breve
    editor.play();
    check(editor.isPlaying(), "reprodução iniciada");
    editor.pause();
    editor.selectFrame(0);

    // 6) captura da janela: o traço vermelho e o fundo da interface (a mesa do ateliê) precisam estar na imagem
    QImage shot;
    for (int attempt = 0; attempt < 25 && window; ++attempt) { // algumas versões do Qt só entregam a captura depois do 1º quadro
        window->update();
        waitMs(120);
        shot = window->grabWindow();
        if (!shot.isNull())
            break;
    }
    check(!shot.isNull(), "captura da janela obtida");
    if (!shot.isNull()) {
        check(countCloseTo(shot, red, 12) > 500, "o traço vermelho aparece na tela");
        const QColor corner = shot.pixelColor(2, 2); // dez/2026: a mesa do ateliê é papelão kraft com fibras (#D8BC93)
        check(qAbs(corner.red() - 0xD8) < 40 && qAbs(corner.green() - 0xBC) < 40 && qAbs(corner.blue() - 0x93) < 45,
              "o fundo do ateliê (mesa de papelão kraft) aparece");
        if (!outputPng.isEmpty())
            check(shot.save(outputPng), "captura gravada em PNG");
    }
    std::printf("SELFTEST %s\n", g_allOk ? "RESULTADO: APROVADO" : "RESULTADO: REPROVADO");
    std::fflush(stdout);
    return g_allOk ? 0 : 1;
}

} // namespace flippad
