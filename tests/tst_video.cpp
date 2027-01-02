// Mega Update, Parte 1 — VÍDEO (MP4/MOV) como camada. Os arquivos de teste foram gerados com o ffmpeg (veja
// tests/data/import/LEIA-ME-video.txt): "video-frames.mp4" tem 20 quadros a 10 fps, cada um de um cinza diferente
// (Y = 20 + 10·n), e um áudio que fica mudo 0,5 s e depois toca 440 Hz; "video-rotated.mov" é 32 × 16 (esquerda vermelha,
// direita azul) com a rotação de celular "90°" gravada no arquivo.
//
// Confere: a leitura (tamanho, duração, fps, rotação, áudio), o quadro certo em cada instante (para a frente, para trás
// e pulando), a camada mostrando o quadro do vídeo em cada quadro do flipbook, a importação num passo só (camada, quadros
// novos e áudio), o áudio separado alinhado com a imagem, salvar/reabrir e a exportação igual à tela.
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

#include "app/AudioController.h"
#include "app/EditorController.h"
#include "app/FontLibrary.h"
#include "app/ImportController.h"
#include "app/MediaLayerController.h"
#include "app/SelectionController.h"
#include "app/StageController.h"
#include "app/TextController.h"
#include "app/TimelineController.h"
#include "drawing/MediaRasterizer.h"
#include "export/ExportPipeline.h"
#include "export/FrameExporter.h"
#include "media/AudioMixer.h"
#include "media/FileProbe.h"
#include "rendering/FrameRenderer.h"
#ifdef FLIPPAD_HAS_FFMPEG
#include "ffmpeg/FfmpegBackend.h"
#include "ffmpeg/FfmpegVideo.h"
#endif

using namespace flippad;

namespace {

const QString kFrames = QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/video-frames.mp4");
const QString kRotated = QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/video-rotated.mov");

QByteArray readAll(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

AnimationSettings canvas()
{
    AnimationSettings s;
    s.canvasWidth = 200;
    s.canvasHeight = 120;
    s.framesPerSecond = 10; // um quadro do flipbook = um quadro do vídeo de teste
    return s;
}

// o cinza do quadro n em RGB: o arquivo guarda Y = 20 + 10·n na faixa de vídeo (16..235), que vira 0..255 na tela
int levelOf(int n)
{
    return int(std::lround((20 + 10 * n - 16) * 255.0 / 219.0));
}

int grayOf(QRgb c)
{
    return (qRed(c) + qGreen(c) + qBlue(c)) / 3;
}
bool isGray(QRgb c, int level, int tolerance = 8)
{
    return std::abs(qRed(c) - level) <= tolerance && std::abs(qGreen(c) - level) <= tolerance
        && std::abs(qBlue(c) - level) <= tolerance;
}
[[maybe_unused]] bool isRed(QRgb c)
{
    return qRed(c) > 180 && qGreen(c) < 70 && qBlue(c) < 70;
}
[[maybe_unused]] bool isBlue(QRgb c)
{
    return qBlue(c) > 180 && qRed(c) < 70 && qGreen(c) < 70;
}

struct Rig {
    QTemporaryDir dir;
    EditorController editor{canvas(), 8};
    StageController stage{&editor, dir.filePath(QStringLiteral("interface.ini"))};
    TimelineController timeline{&editor, dir.filePath(QStringLiteral("timeline.ini"))};
    SelectionController sel{&editor, &stage};
    FontLibrary fonts{dir.filePath(QStringLiteral("Fontes"))};
    TextController text{&editor, &stage, &fonts};
    AudioController audio{&editor};
    ImportController importer{&editor, &stage, &sel, &text, &audio};
    MediaLayerController media{&editor};

    Rig()
    {
        sel.setTimeline(&timeline);
        media.setAudio(&audio);
    }
    AnimationDocument* doc() { return editor.document(); }
    QImage frame(int index) { return editor.renderer()->composeFrame(doc()->frameAt(index).id()); }
    QRgb center(int index) { return frame(index).pixel(100, 60); }
    LayerId importVideoAt(int frame, bool frames, bool audioToo)
    {
        editor.selectFrame(frame);
        if (!importer.openFile(kFrames, QStringLiteral("video")))
            return kInvalidLayerId;
        importer.setVideoFrames(frames);
        importer.setVideoAudio(audioToo);
        if (!importer.placeVideo())
            return kInvalidLayerId;
        return doc()->currentLayerId();
    }
    // a mistura (8 kHz mono) do instante `fromSec` do flipbook, por `seconds`
    std::vector<qint16> render(double fromSec, double seconds)
    {
        media::AudioMixer& m = audio.mixer();
        m.setOutputFormat(8000, 1);
        m.seek(qint64(std::llround(fromSec * 1e6)));
        std::vector<qint16> out(size_t(std::llround(seconds * 8000)));
        m.render(out.data(), qint64(out.size()));
        return out;
    }
};

} // namespace

class TstVideo : public QObject {
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QVERIFY2(QFile::exists(kFrames) && QFile::exists(kRotated), "faltam os vídeos de teste em tests/data/import");
    }

    // ------------------------------------------------------------------------------------------- arquivo
    void videosAreRecognizedByTheirContent()
    {
        // o tipo vem do conteúdo (a "ftyp" do MP4/MOV), não do nome; um M4A (só áudio) continua sendo áudio
        QCOMPARE(media::probeFile(kFrames).kind, media::FileKind::Video);
        QCOMPARE(media::probeFile(kRotated).kind, media::FileKind::Video);
        QCOMPARE(media::probeFile(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/tone.m4a")).kind, media::FileKind::Audio);
        QTemporaryDir dir;
        const QString renamed = dir.filePath(QStringLiteral("na-verdade-video.png"));
        QVERIFY(QFile::copy(kFrames, renamed));
        QCOMPARE(media::probeFile(renamed).kind, media::FileKind::Video);
    }

    void probeReadsSizeDurationRateRotationAndAudio()
    {
#ifndef FLIPPAD_HAS_FFMPEG
        QSKIP("compilado sem FFmpeg: vídeo não funciona nesta versão (a interface diz isso)");
#else
        const VideoProbe p = probeVideoData(readAll(kFrames));
        QVERIFY2(p.ok, qPrintable(p.error));
        QCOMPARE(p.format, QStringLiteral("mp4"));
        QCOMPARE(p.videoCodec, QStringLiteral("mpeg4"));
        QCOMPARE(QSize(p.width, p.height), QSize(64, 48));
        QVERIFY2(std::abs(p.durationUs - 2'000'000) <= 30'000, qPrintable(QString::number(p.durationUs)));
        QVERIFY(std::abs(p.frameRate - 10.0) < 0.01);
        QVERIFY(p.hasAudio);
        // vídeo "em pé" de celular: o tamanho já vem girado
        const VideoProbe r = probeVideoData(readAll(kRotated));
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.format, QStringLiteral("mov"));
        QCOMPARE(QSize(r.width, r.height), QSize(16, 32));
        QVERIFY(!r.hasAudio);
        // lixo e arquivo cortado: recusados com motivo, sem travar
        const VideoProbe junk = probeVideoData(QByteArray("isto não é um vídeo"));
        QVERIFY(!junk.ok);
        QVERIFY(!junk.error.isEmpty());
        const VideoProbe cut = probeVideoData(readAll(kFrames).left(200));
        QVERIFY(!cut.ok);
        QVERIFY(!cut.error.isEmpty());
#endif
    }

    void theReaderGivesTheRightFrameForwardBackwardAndJumping()
    {
#ifndef FLIPPAD_HAS_FFMPEG
        QSKIP("compilado sem FFmpeg");
#else
        FfmpegVideoReader reader(readAll(kFrames));
        QVERIFY2(reader.ok(), qPrintable(reader.error()));
        const auto levelAt = [&](qint64 us) {
            const QImage img = reader.frameAt(us, 4096);
            return img.isNull() ? -1 : grayOf(img.pixel(img.width() / 2, img.height() / 2));
        };
        // para a frente, quadro a quadro (o que tocar faz): uma busca só, no começo
        for (int n = 0; n < 20; ++n) {
            const int got = levelAt(qint64(n) * 100'000 + 50'000);
            QVERIFY2(std::abs(got - levelOf(n)) <= 6, qPrintable(QStringLiteral("quadro %1: %2").arg(n).arg(got)));
        }
        QCOMPARE(reader.seekCount(), 1);
        // para trás, quadro a quadro (a rotoscopia): os quadros recentes estão guardados, nenhuma busca nova
        for (int n = 19; n >= 0; --n) {
            const int got = levelAt(qint64(n) * 100'000 + 50'000);
            QVERIFY2(std::abs(got - levelOf(n)) <= 6, qPrintable(QStringLiteral("quadro %1: %2").arg(n).arg(got)));
        }
        QCOMPARE(reader.seekCount(), 1);
        // o instante em que um quadro começa já é dele (arredondado à precisão do arquivo: 1 µs antes conta como o
        // começo, para um quadro do flipbook que caiu em microssegundos quebrados mostrar o quadro certo); 1 ms antes, não
        QVERIFY(std::abs(levelAt(700'000) - levelOf(7)) <= 6);
        QVERIFY(std::abs(levelAt(699'999) - levelOf(7)) <= 6);
        QVERIFY(std::abs(levelAt(699'000) - levelOf(6)) <= 6);
        // para trás e pulando (a timeline arrastada)
        for (int n : {15, 3, 18, 0, 9, 9, 1, 19}) {
            const int got = levelAt(qint64(n) * 100'000 + 10'000);
            QVERIFY2(std::abs(got - levelOf(n)) <= 6, qPrintable(QStringLiteral("quadro %1: %2").arg(n).arg(got)));
        }
        // depois do fim: fica o último quadro
        QVERIFY(std::abs(levelAt(5'000'000) - levelOf(19)) <= 6);
        // o lado máximo reduz a imagem mantendo a proporção
        QCOMPARE(reader.frameAt(0, 32).size(), QSize(32, 24));
        // girado: o vídeo de celular aparece em pé, do mesmo jeito que o ffmpeg mostra (azul em cima, vermelho embaixo)
        FfmpegVideoReader rotated(readAll(kRotated));
        QVERIFY2(rotated.ok(), qPrintable(rotated.error()));
        const QImage up = rotated.frameAt(0, 4096);
        QCOMPARE(up.size(), QSize(16, 32));
        QVERIFY(isBlue(up.pixel(8, 3)));
        QVERIFY(isRed(up.pixel(8, 28)));
#endif
    }

    // ------------------------------------------------------------------------------------------- camada
    void importingAVideoIsOneStepWithFramesLayerAndAudio()
    {
        Rig r;
        if (!MediaRasterizer::videoSupported()) { // sem FFmpeg: o pedido é recusado com o motivo, nada muda
            QVERIFY(!r.importer.openFile(kFrames, QStringLiteral("video")));
            QVERIFY2(r.importer.status().contains(QStringLiteral("FFmpeg")), qPrintable(r.importer.status()));
            QSKIP("compilado sem FFmpeg");
        }
        QCOMPARE(r.doc()->frameCount(), 8);
        const int layers = r.doc()->layerCount();
        const LayerId id = r.importVideoAt(5, true, true);
        QVERIFY2(id != kInvalidLayerId, qPrintable(r.importer.status()));
        QCOMPARE(r.editor.undoText(), QStringLiteral("Importar vídeo"));
        const Layer* l = r.doc()->layerById(id);
        QCOMPARE(l->content, LayerContent::Video);
        QCOMPARE(l->media.startFrame, 5);
        const MediaAsset* a = r.doc()->asset(l->media.assetId);
        QVERIFY(a);
        QCOMPARE(a->data, readAll(kFrames)); // o arquivo original, byte a byte
        QCOMPARE(a->kind, MediaKind::Video);
        // 2 s a 10 fps a partir do quadro 5: 20 quadros (havia 3 depois da agulha)
        QCOMPARE(r.doc()->frameCount(), 25);
        // o áudio do vídeo numa faixa, no mesmo quadro, apontando para o MESMO ativo (nada duplicado)
        QCOMPARE(r.doc()->audio().clips.size(), 1);
        const AudioClip& c = r.doc()->audio().clips.first();
        QCOMPARE(c.assetId, a->id);
        QCOMPARE(c.startFrame, 5);
        QCOMPARE(c.offsetUs, qint64(0));
        QCOMPARE(r.doc()->assets().size(), 1);
        // desfazer tira tudo de uma vez
        r.editor.undo();
        QCOMPARE(r.doc()->layerCount(), layers);
        QCOMPARE(r.doc()->frameCount(), 8);
        QVERIFY(r.doc()->audio().clips.isEmpty());
        r.editor.redo();
        QCOMPARE(r.doc()->frameCount(), 25);
        QCOMPARE(r.doc()->audio().clips.size(), 1);
        // sem as opções: só a camada
        Rig plain;
        QVERIFY(plain.importVideoAt(2, false, false) != kInvalidLayerId);
        QCOMPARE(plain.doc()->frameCount(), 8);
        QVERIFY(plain.doc()->audio().clips.isEmpty());
    }

    void eachFlipbookFrameShowsTheMatchingVideoFrame()
    {
        Rig r;
        if (!MediaRasterizer::videoSupported())
            QSKIP("compilado sem FFmpeg");
        const LayerId id = r.importVideoAt(5, true, false);
        QVERIFY(id != kInvalidLayerId);
        // antes da agulha: papel
        QVERIFY(r.center(4) != r.center(5));
        QVERIFY(qRed(r.center(4)) > 200 && qGreen(r.center(4)) > 200);
        // do quadro 5 em diante: o quadro n do vídeo (fora de ordem também)
        for (int n : {0, 1, 2, 10, 19, 7, 3}) {
            const QRgb got = r.center(5 + n);
            QVERIFY2(isGray(got, levelOf(n)), qPrintable(QStringLiteral("quadro %1: %2").arg(n).arg(grayOf(got))));
        }
        // o vídeo de 64 × 48 cabe no Stage de 200 × 120: 160 × 120, centrado (as bordas ficam com o papel)
        QVERIFY(isGray(r.frame(6).pixel(25, 60), levelOf(1)));
        QVERIFY(qRed(r.frame(6).pixel(15, 60)) > 200);
        // a posição no vídeo aparece no painel
        r.editor.selectFrame(7);
        QVERIFY2(r.media.videoTime().startsWith(QStringLiteral("0:00.2")), qPrintable(r.media.videoTime()));
        r.editor.selectFrame(4);
        QVERIFY(r.media.videoTime().isEmpty());
        // trecho: começar 1 s depois mostra o quadro 10 no quadro 5
        r.editor.selectFrame(5);
        r.editor.selectLayer(id);
        QVERIFY(r.media.setTrim(1.0, 2.0));
        QVERIFY(isGray(r.center(5), levelOf(10)));
        // salvar e reabrir: igual
        const QString path = r.dir.filePath(QStringLiteral("video.flipad"));
        QVERIFY(r.editor.saveProject(path));
        QVERIFY(r.editor.newProject());
        QVERIFY(r.editor.openProject(path));
        QVERIFY(isGray(r.center(5), levelOf(10)));
        QVERIFY(isGray(r.center(9), levelOf(14)));
        // a exportação vê o mesmo que a tela
        OfflineRenderer offline(canvas(), r.doc()->scene());
        for (int f : {5, 9, 12}) {
            const QRgb screen = r.center(f), exported = offline.render(f, true).pixel(100, 60);
            QVERIFY2(isGray(exported, grayOf(screen), 3), qPrintable(QStringLiteral("quadro %1").arg(f)));
        }
    }

    void separatedAudioStaysAlignedWithThePicture()
    {
        Rig r;
        if (!MediaRasterizer::videoSupported())
            QSKIP("compilado sem FFmpeg");
        const LayerId id = r.importVideoAt(5, true, false);
        QVERIFY(id != kInvalidLayerId);
        QVERIFY(r.doc()->audio().clips.isEmpty());
        r.editor.selectLayer(id);
        QVERIFY(r.media.separateAudio());
        QCOMPARE(r.editor.undoText(), QStringLiteral("Separar áudio do vídeo"));
        QTRY_VERIFY_WITH_TIMEOUT(r.audio.decoded(), 15000);
        // o vídeo começa no quadro 5 (0,5 s) e o som dele começa 0,5 s depois: 1,0 s no flipbook
        const std::vector<qint16> mix = r.render(0.0, 2.6);
        int onset = -1;
        for (size_t i = 0; i < mix.size() && onset < 0; ++i)
            if (std::abs(mix[i]) > 2000)
                onset = int(i);
        QVERIFY(onset >= 0);
        const double onsetSec = onset / 8000.0;
        QVERIFY2(std::abs(onsetSec - 1.0) <= 0.03, qPrintable(QString::number(onsetSec, 'f', 4)));
        // e acaba junto com o vídeo (2,5 s)
        const std::vector<qint16> after = r.render(2.53, 0.05);
        QVERIFY(std::all_of(after.begin(), after.end(), [](qint16 s) { return std::abs(s) < 50; }));
#ifdef FLIPPAD_HAS_FFMPEG
        // a exportação mistura o mesmo som, no mesmo lugar (decodificado à parte, do arquivo guardado no projeto)
        ExportSnapshot snap;
        snap.settings = r.doc()->settings();
        snap.scene = r.doc()->scene();
        const std::unique_ptr<MediaBackend> backend = createFfmpegBackend(false);
        QString error;
        const auto exported = prepareExportAudio(snap, backend.get(), &error);
        QVERIFY2(exported, qPrintable(error));
        const std::vector<qint16> stereo = renderExportAudio(*exported, buildPlan(snap.holds(), ExportPlayback::OneShot, false),
                                                             snap.holds(), snap.settings.framesPerSecond, 8000);
        int exportedOnset = -1;
        for (size_t i = 0; i + 1 < stereo.size() && exportedOnset < 0; i += 2)
            if (std::abs(stereo[i]) > 2000)
                exportedOnset = int(i / 2);
        QVERIFY2(std::abs(exportedOnset / 8000.0 - 1.0) <= 0.03, qPrintable(QString::number(exportedOnset / 8000.0, 'f', 4)));
#endif
        // separar de novo tocaria em dobro: recusado com o motivo
        QVERIFY(!r.media.separateAudio());
        QCOMPARE(r.doc()->audio().clips.size(), 1);
        QVERIFY2(r.media.status().contains(QStringLiteral("já está")), qPrintable(r.media.status()));
        // um vídeo sem áudio diz por quê
        Rig mute;
        mute.editor.selectFrame(0);
        QVERIFY(mute.importer.openFile(kRotated, QStringLiteral("video")));
        QVERIFY(!mute.importer.videoHasAudio());
        QVERIFY(mute.importer.placeVideo());
        QVERIFY(!mute.media.separateAudio());
        QVERIFY2(mute.media.status().contains(QStringLiteral("não tem áudio")), qPrintable(mute.media.status()));
    }

    void rotoscopeSetupDimsAndLocksTheVideoUnderANewDrawingLayer()
    {
        Rig r;
        if (!MediaRasterizer::videoSupported())
            QSKIP("compilado sem FFmpeg");
        const LayerId id = r.importVideoAt(0, true, false);
        QVERIFY(id != kInvalidLayerId);
        const int layers = r.doc()->layerCount();
        QVERIFY(r.media.prepareRotoscope());
        QCOMPARE(r.editor.undoText(), QStringLiteral("Preparar rotoscopia"));
        QCOMPARE(r.doc()->layerCount(), layers + 1);
        const Layer* video = r.doc()->layerById(id);
        QCOMPARE(video->opacity, 0.5);
        QVERIFY(video->locked);
        const Layer& drawing = r.doc()->layerAt(r.doc()->currentLayerIndex());
        QCOMPARE(drawing.content, LayerContent::Drawing);
        QVERIFY(r.doc()->indexOfLayer(drawing.id) > r.doc()->indexOfLayer(id)); // por cima
        QCOMPARE(r.editor.drawBlockReason(), QString()); // dá para desenhar já
        // meio-transparente: o cinza do quadro 10 (120) sobre o papel fica mais claro
        const int g = grayOf(r.center(10));
        QVERIFY2(g > 150 && g < 225, qPrintable(QString::number(g)));
        r.editor.undo();
        QCOMPARE(r.doc()->layerCount(), layers);
        QCOMPARE(r.doc()->layerById(id)->opacity, 1.0);
    }
};

QTEST_MAIN(TstVideo)
#include "tst_video.moc"
