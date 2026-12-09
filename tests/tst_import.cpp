// V.3 fase 7 — importação, texto e áudio no editor (sem interface): imagens com transparência na caixa de transformação
// (camada atual ou camada nova em todos os quadros), GIF animado (durações -> exposições, camada, ponto de inserção,
// confirmação antes de substituir, cancelar, orçamento de memória), ferramenta de texto (criar, editar, mover, cópias na
// camada, converter em desenho, fontes importadas e licença), faixa de áudio (importar, trecho, quadro inicial, volume,
// sincronia com a reprodução, gravação) e salvar/reabrir com tudo.
#include <QDir>
#include <QFontDatabase>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

#include "app/AudioController.h"
#include "app/EditorController.h"
#include "app/FontLibrary.h"
#include "app/ImportController.h"
#include "app/SelectionController.h"
#include "app/StageController.h"
#include "app/TextController.h"
#include "app/TimelineController.h"
#include "drawing/TextLayout.h"
#include "media/AudioCodec.h"
#include "persistence/ProjectSerializer.h"
#include "rendering/FrameRenderer.h"

using namespace flippad;

namespace {

QString fx(const char* name)
{
    return QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/") + QString::fromLatin1(name);
}

AnimationSettings canvas(int w = 320, int h = 200, int fps = 12)
{
    AnimationSettings s;
    s.canvasWidth = w;
    s.canvasHeight = h;
    s.framesPerSecond = fps;
    return s;
}

// --- áudio falso: relógio e amostras controlados pelo teste ----------------------------------------------------------
struct FakeAudio {
    bool outputAvailable = true;
    bool inputAvailable = true;
    bool decoderAvailable = true;
    // saída
    bool running = false;
    int starts = 0;
    qint64 played = 0;          // o teste avança
    qint64 seekAtStart = -1;    // posição do mixer no último start
    media::AudioMixer* mixer = nullptr;
    // entrada
    bool recording = false;
    media::PcmAudio captured;
    // decodificador (assíncrono como o de verdade: entrega no próximo ciclo de eventos)
    int decodes = 0;
};

class FakeOutput : public AudioOutput {
public:
    explicit FakeOutput(FakeAudio* a) : a_(a) {}
    bool available() const override { return a_->outputAvailable; }
    QString unavailableReason() const override { return QStringLiteral("sem saída (teste)"); }
    bool start(media::AudioMixer* m) override
    {
        a_->running = true;
        ++a_->starts;
        a_->played = 0;
        a_->mixer = m;
        m->setOutputFormat(8000, 2);
        a_->seekAtStart = m->position();
        return true;
    }
    void stop() override { a_->running = false; }
    bool running() const override { return a_->running; }
    qint64 playedUs() const override { return a_->played; }
    int sampleRate() const override { return 8000; }
    int channels() const override { return 2; }

private:
    FakeAudio* a_;
};

class FakeInput : public AudioInput {
public:
    explicit FakeInput(FakeAudio* a) : a_(a) {}
    bool available() const override { return a_->inputAvailable; }
    QString unavailableReason() const override { return QStringLiteral("sem microfone (teste)"); }
    bool start(QString*) override { a_->recording = true; a_->captured = media::PcmAudio(); return true; }
    void stop() override { a_->recording = false; }
    bool running() const override { return a_->recording; }
    media::PcmAudio take() override { media::PcmAudio p = std::move(a_->captured); a_->captured = media::PcmAudio(); return p; }
    qint64 recordedUs() const override { return a_->captured.durationUs(); }
    float level() const override { return 0.5f; }

private:
    FakeAudio* a_;
};

class FakeDecoder : public AudioDecoder {
public:
    explicit FakeDecoder(FakeAudio* a) : a_(a) {}
    bool available() const override { return a_->decoderAvailable; }
    void decode(const QByteArray& data, const QString& format, qint64 max, Done done) override
    {
        ++a_->decodes;
        QTimer::singleShot(0, [data, format, max, done] {
            if (format == QLatin1String("mp3")) { // "decodifica" um MP3 como 0,5 s de silêncio estéreo a 44,1 kHz
                media::PcmAudio p;
                p.sampleRate = 44100;
                p.channels = 2;
                p.samples.assign(44100, qint16(1000));
                done(std::move(p), QString());
                return;
            }
            QString error;
            auto pcm = media::decodeOwn(format, data, max, &error);
            done(pcm ? std::optional<media::PcmAudio>(std::move(*pcm)) : std::nullopt, error);
        });
    }
    void cancel() override {}

private:
    FakeAudio* a_;
};

AudioBackend fakeBackend(FakeAudio* a)
{
    AudioBackend b;
    b.output = std::make_unique<FakeOutput>(a);
    b.input = std::make_unique<FakeInput>(a);
    b.decoder = std::make_unique<FakeDecoder>(a);
    return b;
}

media::PcmAudio ramp(int rate, double seconds)
{
    media::PcmAudio p;
    p.sampleRate = rate;
    p.channels = 1;
    for (qint64 i = 0; i < qint64(rate * seconds); ++i)
        p.samples.push_back(qint16(i % 30000));
    return p;
}

QString writeWav(const QTemporaryDir& dir, const QString& name, const media::PcmAudio& pcm)
{
    const QString path = dir.filePath(name);
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write(media::encodeWav(pcm));
    return path;
}

struct Rig {
    QTemporaryDir dir;
    FakeAudio fake;
    EditorController editor;
    StageController stage;
    TimelineController timeline;
    SelectionController sel;
    FontLibrary fonts;
    TextController text;
    AudioController audio;
    ImportController importer;
    explicit Rig(AnimationSettings s = canvas(), int frames = 3)
        : editor(s, frames)
        , stage(&editor, dir.filePath(QStringLiteral("interface.ini")))
        , timeline(&editor, dir.filePath(QStringLiteral("timeline.ini")))
        , sel(&editor, &stage)
        , fonts(dir.filePath(QStringLiteral("Fontes")))
        , text(&editor, &stage, &fonts)
        , audio(&editor, fakeBackend(&fake))
        , importer(&editor, &stage, &sel, &text, &audio)
    {
        sel.setTimeline(&timeline);
    }
    AnimationDocument* doc() { return editor.document(); }
    QImage frame(int index = -1)
    {
        return editor.renderer()->composeFrame(doc()->frameAt(index < 0 ? doc()->currentIndex() : index).id());
    }
    QImage celImage(int frameIndex, LayerId layer)
    {
        QImage img(doc()->settings().canvasWidth, doc()->settings().canvasHeight, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        const CelRaster r = editor.engine()->celRaster(doc()->frameAt(frameIndex).id(), layer);
        if (!r.isNull()) {
            QPainter p(&img);
            p.drawImage(r.origin, r.image);
        }
        return img;
    }
    int textStrokes(int frameIndex, LayerId layer)
    {
        const CelPtr c = doc()->frameAt(frameIndex).cel(layer);
        int n = 0;
        if (c)
            for (const Stroke& s : c->strokes())
                n += s.isText();
        return n;
    }
};

QRgb unpremul(QRgb p)
{
    return qUnpremultiply(p);
}

} // namespace

class TstImport : public QObject {
    Q_OBJECT
private slots:
    // ------------------------------------------------------------------------------------------ menu Adicionar
    void theAddMenuOffersTheFiveOptionsAdaptedToThePlatform()
    {
        Rig r;
        const QVariantList options = r.importer.addOptions();
        QStringList ids;
        for (const QVariant& v : options)
            ids << v.toMap().value("id").toString();
        QCOMPARE(ids, (QStringList{"photo", "file", "gif", "text", "audio"}));
        for (const QVariant& v : options)
            QVERIFY(v.toMap().value("available").toBool());
        QVERIFY(options[0].toMap().value("note").toString().contains("TGA")); // formatos reais desta plataforma
        QVERIFY(r.importer.filtersFor("photo").first().contains("*.tga"));
        QVERIFY(r.importer.filtersFor("audio").first().contains("*.flac"));
        QVERIFY(r.importer.filtersFor("file").first().contains("*.ttc"));
        // sem saída de som: a opção continua, com o aviso
        r.fake.outputAvailable = false;
        QVERIFY(r.importer.addOptions().last().toMap().value("note").toString().contains("sem saída"));
    }

    // ------------------------------------------------------------------------------------------ imagens
    void anImageIsPlacedOnTheCurrentCelWithTransparencyPreserved()
    {
        Rig r;
        const LayerId layer = r.doc()->currentLayerId();
        QVERIFY(r.importer.openFile(QUrl::fromLocalFile(fx("alpha.png")).toString(), "photo"));
        QCOMPARE(r.importer.mode(), QStringLiteral("image"));
        QVERIFY(r.importer.summary().contains("64"));
        QVERIFY(r.importer.placeImage());
        QVERIFY(r.sel.placing());
        QCOMPARE(r.stage.tool(), QStringLiteral("transform"));
        // começa no tamanho real, centralizada (64 x 48 cabe no Stage de 320 x 200)
        QCOMPARE(r.sel.transformState().boundingRect(), QRectF(128, 76, 64, 48));
        QVERIFY(r.editor.undoStack()->count() == 0); // nada gravado antes de confirmar
        r.sel.nudge(10, 0);
        QVERIFY(r.sel.confirmTransform());
        QVERIFY(!r.sel.placing());
        QCOMPARE(r.editor.undoStack()->count(), 1);
        QCOMPARE(r.editor.undoText(), QStringLiteral("Importar imagem"));
        const QImage cel = r.celImage(r.doc()->currentIndex(), layer);
        QCOMPARE(unpremul(cel.pixel(138 + 16, 76 + 16)), qRgba(255, 0, 0, 255)); // vermelho opaco
        QCOMPARE(qAlpha(cel.pixel(138 + 2, 76 + 2)), 0);                         // fundo do PNG: transparente
        QCOMPARE(qAlpha(cel.pixel(138 + 40, 76 + 20)), 128);                     // azul com alfa 128
        r.editor.undo();
        QVERIFY(!r.doc()->cel(r.doc()->currentFrameId(), layer));
    }

    void theImageGoesOverTheExistingDrawingWithoutErasingIt()
    {
        Rig r;
        const LayerId layer = r.doc()->currentLayerId();
        Stroke s;
        s.id = r.doc()->allocateStrokeId();
        s.brush.color = QColor(0, 200, 0);
        s.brush.width = 30;
        s.points = {StrokePoint{140, 100}, StrokePoint{230, 100}};
        r.doc()->setCel(r.doc()->currentFrameId(), layer, CelContent::create(r.doc()->allocateContentId(), {s}));
        QVERIFY(r.importer.openFile(fx("alpha.png"), "photo"));
        QVERIFY(r.importer.placeImage());
        QVERIFY(r.sel.confirmTransform());
        const QImage cel = r.celImage(r.doc()->currentIndex(), layer);
        QCOMPARE(qGreen(unpremul(cel.pixel(128 + 2, 100))), 200);       // o traço verde continua onde a imagem é transparente
        QCOMPARE(unpremul(cel.pixel(128 + 16, 76 + 16)), qRgba(255, 0, 0, 255));
        QCOMPARE(qGreen(unpremul(cel.pixel(215, 100))), 200);           // e fora da imagem também
    }

    void anImageCanGoToANewLayerInEveryFrameSharingOneContent()
    {
        Rig r(canvas(), 4);
        const int layers = r.doc()->layerCount();
        QVERIFY(r.importer.openFile(fx("photo.jpg"), "photo"));
        r.importer.setAllFrames(true);
        QVERIFY(r.importer.newLayer());
        QVERIFY(r.importer.placeImage());
        r.sel.flushPreview();
        // a camada ainda não existe: a imagem é pré-visualizada por cima do quadro
        QVERIFY(!r.stage.viewport()->placementImage().isNull());
        QCOMPARE(r.doc()->layerCount(), layers);
        r.sel.rotateBy(90);
        QVERIFY(r.sel.confirmTransform());
        QVERIFY(r.stage.viewport()->placementImage().isNull());
        QCOMPARE(r.doc()->layerCount(), layers + 1);
        const Layer& added = r.doc()->layerAt(r.doc()->currentLayerIndex());
        QCOMPARE(added.name, QStringLiteral("photo"));
        const CelPtr first = r.doc()->frameAt(0).cel(added.id);
        QVERIFY(first);
        for (int i = 1; i < 4; ++i)
            QCOMPARE(r.doc()->frameAt(i).cel(added.id), first); // o MESMO conteúdo: nenhuma cópia de pixels
        // girada 90°: 48 de largura x 64 de altura (+1 px de folga de cada lado para a suavização da reamostragem)
        QCOMPARE(first->bounds().size(), QSize(50, 66));
        QCOMPARE(r.editor.undoStack()->count(), 1);
        r.editor.undo();
        QCOMPARE(r.doc()->layerCount(), layers);
        r.editor.redo();
        QCOMPARE(r.doc()->layerCount(), layers + 1);
    }

    void bigImagesStartFittedAndAreDecodedReduced()
    {
        Rig r;
        QImage big(2000, 1000, QImage::Format_ARGB32);
        big.fill(QColor(10, 120, 200, 200));
        const QString path = r.dir.filePath("grande.png");
        QVERIFY(big.save(path));
        QVERIFY(r.importer.openFile(path, "photo"));
        QVERIFY(r.importer.fitToStage());
        QVERIFY(r.importer.placeImage());
        QVERIFY(r.importer.status().contains("reduzida"));
        // decodificada a no máximo 2x o Stage (640 x 320), colocada para caber no Stage: 320 x 160
        const QRectF box = r.sel.transformState().boundingRect();
        QCOMPARE(box.size(), QSizeF(320, 160));
        QCOMPARE(r.sel.transformState().source.size(), QSizeF(640, 320));
        r.sel.cancelTransform();
        QCOMPARE(r.editor.undoStack()->count(), 0);
        QVERIFY(r.sel.status().contains("cancelada"));
        // tamanho original: 1 pixel da imagem = 1 pixel do quadro (sai do Stage e vai para o Backstage)
        QVERIFY(r.importer.openFile(path, "photo"));
        r.importer.setFitToStage(false);
        QVERIFY(r.importer.placeImage());
        QCOMPARE(r.sel.transformState().boundingRect().size(), QSizeF(2000, 1000));
    }

    void lockedLayersAndBadFilesAreRefusedWithClearMessages()
    {
        Rig r;
        r.editor.setLayerLocked(r.doc()->currentLayerId(), true);
        const int steps = r.editor.undoStack()->count(); // bloquear é um passo
        QVERIFY(r.importer.openFile(fx("alpha.png"), "photo"));
        QVERIFY(!r.importer.placeImage());
        QVERIFY2(r.importer.status().contains("bloqueada"), qPrintable(r.importer.status()));
        r.importer.setNewLayer(true); // numa camada nova pode
        QVERIFY(r.importer.placeImage());
        r.sel.cancelTransform();
        for (const char* bad : {"huge-header.png", "not-an-image.png", "corrupt.ttf"}) {
            QVERIFY(!r.importer.openFile(fx(bad), "file"));
            QVERIFY2(!r.importer.status().isEmpty(), bad);
        }
        if (!media::imageFormatSupported("heic")) {
            QVERIFY(!r.importer.openFile(fx("fake.heic"), "photo"));
            QVERIFY(r.importer.status().contains("HEIC"));
        }
        QVERIFY(!r.importer.openFile(fx("tone.mp3"), "photo"));
        QVERIFY(r.importer.status().contains("áudio"));
        QVERIFY(!r.importer.openFile(fx("alpha.png"), "audio"));
        QVERIFY(r.importer.openFile(fx("corrupt.png"), "photo")); // o cabeçalho é bom...
        QVERIFY(!r.importer.placeImage());                        // ...a decodificação falha com mensagem
        QVERIFY(r.importer.status().contains("decodificada"));
        QCOMPARE(r.editor.undoStack()->count(), steps);
    }

    // ------------------------------------------------------------------------------------------ GIF
    void anAnimatedGifBecomesFramesWithItsDurations()
    {
        Rig r(canvas(), 3);
        const int layers = r.doc()->layerCount();
        r.editor.selectFrame(1);
        QVERIFY(r.importer.openFile(fx("durations.gif"), "gif"));
        QCOMPARE(r.importer.mode(), QStringLiteral("gif"));
        QCOMPARE(r.importer.gifAt(), 3);           // depois do quadro atual (quadro 2 -> entra como 3)
        QCOMPARE(r.importer.gifLayer(), 0ULL);     // camada nova
        QVERIFY(r.importer.gifInfo().contains("4 quadros"));
        QVERIFY(r.importer.startGif());
        QVERIFY(r.importer.waitForGif());
        QCOMPARE(r.importer.mode(), QString());
        QCOMPARE(r.doc()->frameCount(), 7);
        QCOMPARE(r.doc()->layerCount(), layers + 1);
        QList<int> holds;
        for (int i = 2; i < 6; ++i)
            holds << r.doc()->frameAt(i).holdCount();
        QCOMPARE(holds, (QList<int>{1, 3, 1, 6})); // 100, 250, 40, 500 ms a 12 fps (pelo tempo acumulado)
        QCOMPARE(r.doc()->currentIndex(), 2);      // o primeiro quadro importado
        const LayerId gifLayer = r.doc()->layerAt(r.doc()->currentLayerIndex()).id;
        QCOMPARE(r.doc()->layerById(gifLayer)->name, QStringLiteral("durations"));
        // centralizado no Stage (40 x 30 em 320 x 200 -> canto em 140, 85) e transparente fora dos retângulos
        const QImage f0 = r.celImage(2, gifLayer);
        QCOMPARE(qAlpha(f0.pixel(140 + 6, 85 + 12)), 255);
        QCOMPARE(qAlpha(f0.pixel(140 + 1, 85 + 1)), 0);
        QVERIFY2(r.importer.status().contains("4 quadro"), qPrintable(r.importer.status()));
        QCOMPARE(r.editor.undoStack()->count(), 1); // UM passo
        r.editor.undo();
        QCOMPARE(r.doc()->frameCount(), 3);
        QCOMPARE(r.doc()->layerCount(), layers);
        r.editor.redo();
        QCOMPARE(r.doc()->frameCount(), 7);
    }

    void fastGifsCanAdjustTheProjectFps()
    {
        Rig r(canvas(), 1);
        QVERIFY(r.importer.openFile(fx("fast.gif"), "gif"));
        QCOMPARE(r.importer.gifSuggestedFps(), 50);
        QVERIFY(r.importer.gifWarning().contains("mais longa"));
        r.importer.setGifAdjustFps(true);
        QVERIFY(!r.importer.gifWarning().contains("mais longa"));
        QVERIFY(r.importer.startGif());
        QVERIFY(r.importer.waitForGif());
        QCOMPARE(r.doc()->framesPerSecond(), 50);
        QCOMPARE(r.doc()->frameCount(), 11);
        for (int i = 1; i < 11; ++i)
            QCOMPARE(r.doc()->frameAt(i).holdCount(), 1); // 20 ms a 50 fps = 1 tick: durações exatas
    }

    void identicalGifFramesShareOneContent()
    {
        Rig r(canvas(), 1);
        QVERIFY(r.importer.openFile(fx("zero-delay.gif"), "gif"));
        QVERIFY(r.importer.startGif());
        QVERIFY(r.importer.waitForGif());
        QCOMPARE(r.doc()->frameCount(), 4);
        QList<int> holds;
        for (int i = 1; i < 4; ++i)
            holds << r.doc()->frameAt(i).holdCount();
        QCOMPARE(holds, (QList<int>{1, 1, 2})); // 0 -> 100 ms cada; a 12 fps as fronteiras caem em 1,2 / 2,4 / 3,6 ticks
        // GIF com o primeiro quadro repetido (bloco duplicado à mão): os dois quadros apontam para o MESMO conteúdo
        QFile in(fx("durations.gif"));
        QVERIFY(in.open(QIODevice::ReadOnly));
        QByteArray data = in.readAll();
        const qsizetype g0 = data.indexOf("\x21\xF9"), g1 = data.indexOf("\x21\xF9", g0 + 1);
        QVERIFY(g0 > 0 && g1 > g0);
        data.insert(g1, data.mid(g0, g1 - g0));
        const QString repeated = r.dir.filePath("repetido.gif");
        QFile out(repeated);
        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write(data);
        out.close();
        Rig d(canvas(), 1);
        QVERIFY(d.importer.openFile(repeated, "gif"));
        QVERIFY(d.importer.startGif());
        QVERIFY(d.importer.waitForGif());
        QCOMPARE(d.doc()->frameCount(), 6);
        const LayerId gl = d.doc()->layerAt(d.doc()->currentLayerIndex()).id;
        QCOMPARE(d.doc()->frameAt(1).cel(gl), d.doc()->frameAt(2).cel(gl));
        QVERIFY(d.doc()->frameAt(2).cel(gl) != d.doc()->frameAt(3).cel(gl));
        // partial.gif: os quadros compostos são diferentes; nenhum compartilhado
        Rig p(canvas(), 1);
        QVERIFY(p.importer.openFile(fx("partial.gif"), "gif"));
        QVERIFY(p.importer.startGif());
        QVERIFY(p.importer.waitForGif());
        const LayerId l = p.doc()->layerAt(p.doc()->currentLayerIndex()).id;
        QVERIFY(p.doc()->frameAt(1).cel(l) != p.doc()->frameAt(2).cel(l));
    }

    void replacingFramesThatHaveDrawingNeedsConfirmation()
    {
        Rig r(canvas(), 3);
        const LayerId layer = r.doc()->currentLayerId();
        Stroke s;
        s.id = r.doc()->allocateStrokeId();
        s.points = {StrokePoint{10, 10}, StrokePoint{30, 30}};
        const CelPtr drawing = CelContent::create(r.doc()->allocateContentId(), {s});
        r.doc()->setCel(r.doc()->frameAt(1).id(), layer, drawing);
        r.doc()->setFrameHold(1, 2);
        QVERIFY(r.importer.openFile(fx("durations.gif"), "gif"));
        r.importer.setGifLayer(layer);
        r.importer.setGifReplace(true);
        r.importer.setGifAt(1);
        QVERIFY(r.importer.gifWarning().contains("mantêm a duração"));
        QVERIFY(r.importer.startGif());
        QVERIFY(r.importer.waitForGif());
        QCOMPARE(r.importer.mode(), QStringLiteral("confirm"));
        QVERIFY2(r.importer.confirmText().contains("1 quadro"), qPrintable(r.importer.confirmText()));
        QCOMPARE(r.doc()->frameAt(1).cel(layer), drawing); // nada mudou ainda
        r.importer.cancel();
        QCOMPARE(r.importer.mode(), QString());
        QCOMPARE(r.doc()->frameCount(), 3);
        QCOMPARE(r.editor.undoStack()->count(), 0);
        // de novo, agora confirmando
        QVERIFY(r.importer.openFile(fx("durations.gif"), "gif"));
        r.importer.setGifLayer(layer);
        r.importer.setGifReplace(true);
        r.importer.setGifAt(1);
        QVERIFY(r.importer.startGif());
        QVERIFY(r.importer.waitForGif());
        QVERIFY(r.importer.confirmReplace());
        QCOMPARE(r.doc()->frameCount(), 4); // 3 existentes substituídos + 1 novo no fim
        QVERIFY(r.doc()->frameAt(1).cel(layer) != drawing);
        QCOMPARE(r.doc()->frameAt(1).holdCount(), 2); // o quadro existente mantém a exposição
        QCOMPARE(r.doc()->frameAt(3).holdCount(), 6); // o novo segue o GIF
        r.editor.undo();
        QCOMPARE(r.doc()->frameAt(1).cel(layer), drawing);
        QCOMPARE(r.doc()->frameCount(), 3);
    }

    void gifImportCanBeCancelledWhileDecoding()
    {
        Rig r(canvas(), 2);
        QVERIFY(r.importer.openFile(fx("long.gif"), "gif"));
        QVERIFY(r.importer.startGif());
        QCOMPARE(r.importer.mode(), QStringLiteral("decoding"));
        r.importer.cancel();
        QVERIFY(r.importer.waitForGif());
        QCOMPARE(r.importer.mode(), QString());
        QVERIFY(r.importer.status().contains("cancelada"));
        QCOMPARE(r.doc()->frameCount(), 2);
        QCOMPARE(r.editor.undoStack()->count(), 0);
        // sem cancelar: 240 quadros
        QVERIFY(r.importer.openFile(fx("long.gif"), "gif"));
        QSignalSpy progress(&r.importer, &ImportController::progressChanged);
        QVERIFY(r.importer.startGif());
        QVERIFY(r.importer.waitForGif());
        QCOMPARE(r.doc()->frameCount(), 242);
        QVERIFY(progress.count() > 0);
    }

    void hugeGifsAreRefusedBeforeDecoding()
    {
        Rig r(canvas(4000, 4000), 1);
        QVERIFY(r.importer.openFile(fx("big.gif"), "gif"));
        r.importer.setGifFit(false);
        QVERIFY(r.importer.gifEstimatedBytes() > ImportController::kGifMemoryBudget);
        QVERIFY(r.importer.gifWarning().contains("reduza a escala"));
        QVERIFY(!r.importer.startGif());
        QVERIFY2(r.importer.status().contains("Reduza a escala"), qPrintable(r.importer.status()));
        QCOMPARE(r.importer.mode(), QStringLiteral("gif")); // continua aberto para ajustar
        r.importer.setGifScale(50);
        QVERIFY(r.importer.gifEstimatedBytes() < ImportController::kGifMemoryBudget);
        QVERIFY(r.importer.startGif());
        QVERIFY(r.importer.waitForGif());
        QCOMPARE(r.doc()->frameCount(), 21);
    }

    void gifIntoALockedLayerIsRefused()
    {
        Rig r(canvas(), 2);
        const LayerId layer = r.doc()->currentLayerId();
        r.editor.setLayerLocked(layer, true);
        QVERIFY(r.importer.openFile(fx("durations.gif"), "gif"));
        r.importer.setGifLayer(layer);
        QVERIFY(!r.importer.startGif());
        QVERIFY(r.importer.status().contains("bloqueada"));
    }

    // ------------------------------------------------------------------------------------------ texto
    void textIsTypedPreviewedAndConfirmedAsOneStep()
    {
        Rig r;
        const LayerId layer = r.doc()->currentLayerId();
        r.stage.selectTool("text");
        QCOMPARE(r.stage.tool(), QStringLiteral("text"));
        QVERIFY(r.text.beginAt(40, 50));
        QVERIFY(r.text.editing());
        QVERIFY(r.text.isNew());
        r.text.setContent(QStringLiteral("Olá\nFlipPad"));
        r.text.setSize(32);
        r.text.setColor(QColor(200, 0, 0));
        r.text.setAlign("center");
        r.text.flushPreview();
        QVERIFY(r.editor.renderer()->hasPreviewOverride()); // prévia exata, nada gravado
        QCOMPARE(r.editor.undoStack()->count(), 0);
        QCOMPARE(r.stage.viewport()->guide().size(), 4);
        QVERIFY(r.text.confirm());
        QVERIFY(!r.text.editing());
        QVERIFY(!r.editor.renderer()->hasPreviewOverride());
        QCOMPARE(r.editor.undoStack()->count(), 1);
        QCOMPARE(r.editor.undoText(), QStringLiteral("Texto"));
        const CelPtr cel = r.doc()->cel(r.doc()->currentFrameId(), layer);
        QVERIFY(cel && cel->strokeCount() == 1);
        const Stroke& s = cel->strokes().first();
        QVERIFY(s.isText());
        QCOMPARE(s.text.content, QStringLiteral("Olá\nFlipPad"));
        QCOMPARE(s.text.align, TextAlign::Center);
        QVERIFY(s.text.box.height() > 60); // duas linhas
        // pintado no quadro, em vermelho, dentro da caixa
        const QImage img = r.celImage(r.doc()->currentIndex(), layer);
        int red = 0;
        const QRect b = CelContent::strokeBounds(s);
        for (int y = b.top(); y <= b.bottom(); ++y)
            for (int x = b.left(); x <= b.right(); ++x)
                if (img.rect().contains(x, y) && qAlpha(img.pixel(x, y)) > 200 && qRed(unpremul(img.pixel(x, y))) > 150)
                    ++red;
        QVERIFY2(red > 50, qPrintable(QString::number(red)));
        QCOMPARE(qAlpha(img.pixel(5, 5)), 0);
        r.editor.undo();
        QVERIFY(!r.doc()->cel(r.doc()->currentFrameId(), layer));
    }

    void tappingATextOpensItForEditingInItsPlace()
    {
        Rig r;
        const LayerId layer = r.doc()->currentLayerId();
        r.stage.selectTool("text");
        QVERIFY(r.text.beginAt(20, 20));
        r.text.setContent("A");
        QVERIFY(r.text.confirm());
        // um traço DEPOIS do texto (a ordem precisa ficar)
        const CelPtr withText = r.doc()->cel(r.doc()->currentFrameId(), layer);
        Stroke after;
        after.id = r.doc()->allocateStrokeId();
        after.points = {StrokePoint{200, 150}, StrokePoint{220, 160}};
        r.doc()->setCel(r.doc()->currentFrameId(), layer, withText->withStroke(r.doc()->allocateContentId(), after));
        // tocar com a ferramenta: abre o texto (pelo canvas)
        r.stage.viewport()->editPointer(StageViewport::EditPress, QPointF(25, 30), 0);
        r.stage.viewport()->editPointer(StageViewport::EditRelease, QPointF(25, 30), 0);
        QVERIFY(r.text.editing());
        QVERIFY(!r.text.isNew());
        QCOMPARE(r.text.content(), QStringLiteral("A"));
        r.text.setContent("AB");
        r.text.setBold(true);
        // arrastar dentro da caixa move
        r.stage.viewport()->editPointer(StageViewport::EditPress, QPointF(25, 30), 0);
        r.stage.viewport()->editPointer(StageViewport::EditDrag, QPointF(35, 40), 0);
        r.stage.viewport()->editPointer(StageViewport::EditRelease, QPointF(35, 40), 0);
        // tocar fora confirma
        r.stage.viewport()->editPointer(StageViewport::EditPress, QPointF(300, 10), 0);
        r.stage.viewport()->editPointer(StageViewport::EditRelease, QPointF(300, 10), 0);
        QVERIFY(!r.text.editing());
        const QList<Stroke> strokes = r.doc()->cel(r.doc()->currentFrameId(), layer)->strokes();
        QCOMPARE(strokes.size(), 2);
        QVERIFY(strokes[0].isText());               // continua ANTES do traço
        QCOMPARE(strokes[0].text.content, QStringLiteral("AB"));
        QVERIFY(strokes[0].text.bold);
        QCOMPARE(strokes[0].text.transform.dx(), 30.0); // 20 + 10 do arraste
        QCOMPARE(strokes[1].id, after.id);
        QCOMPARE(r.editor.undoText(), QStringLiteral("Editar texto"));
        // abrir e apagar o conteúdo = excluir
        QVERIFY(r.text.editAt(35, 30));
        r.text.setContent(QString());
        QVERIFY(r.text.confirm());
        QCOMPARE(r.textStrokes(r.doc()->currentIndex(), layer), 0);
    }

    void textInTheLayerIsLinkedAcrossFrames()
    {
        Rig r(canvas(), 4);
        const LayerId layer = r.doc()->currentLayerId();
        r.stage.selectTool("text");
        QVERIFY(r.text.beginAt(10, 10));
        r.text.setContent("Título");
        r.text.setScope("layer");
        QCOMPARE(r.text.copies(), 4);
        QVERIFY(r.text.confirm());
        QCOMPARE(r.editor.undoStack()->count(), 1);
        quint64 group = 0;
        for (int i = 0; i < 4; ++i) {
            QCOMPARE(r.textStrokes(i, layer), 1);
            const Stroke s = r.doc()->frameAt(i).cel(layer)->strokes().first();
            if (i == 0)
                group = s.text.group;
            QVERIFY(group != 0);
            QCOMPARE(s.text.group, group);
        }
        // no quadro 3, mover a cópia dele e mudar o conteúdo: o conteúdo muda em todos; a posição só nele
        r.editor.selectFrame(2);
        QVERIFY(r.text.editAt(15, 20));
        QCOMPARE(r.text.scope(), QStringLiteral("layer"));
        QCOMPARE(r.text.copies(), 4);
        r.text.moveBy(50, 0);
        r.text.setContent("Fim");
        QVERIFY(r.text.confirm());
        for (int i = 0; i < 4; ++i) {
            const Stroke s = r.doc()->frameAt(i).cel(layer)->strokes().first();
            QCOMPARE(s.text.content, QStringLiteral("Fim"));
            QCOMPARE(s.text.transform.dx(), i == 2 ? 60.0 : 10.0);
        }
        // excluir com "na camada" tira todas as cópias, num passo
        QVERIFY(r.text.editAt(65, 20));
        QVERIFY(r.text.remove());
        for (int i = 0; i < 4; ++i)
            QCOMPARE(r.textStrokes(i, layer), 0);
        r.editor.undo();
        QCOMPARE(r.textStrokes(3, layer), 1);
    }

    void textCanBeConvertedIntoDrawingWithoutChangingItsLook()
    {
        Rig r;
        const LayerId layer = r.doc()->currentLayerId();
        r.stage.selectTool("text");
        QVERIFY(r.text.beginAt(30, 40));
        r.text.setContent("Pixels");
        r.text.setSize(40);
        r.text.setRotation(15);
        QVERIFY(r.text.confirm());
        const QImage before = r.frame();
        QVERIFY(r.text.editAt(60, 60));
        QVERIFY(r.text.convertToDrawing());
        QVERIFY(r.text.status().contains("convertido"));
        QCOMPARE(r.textStrokes(r.doc()->currentIndex(), layer), 0);
        const CelPtr cel = r.doc()->cel(r.doc()->currentFrameId(), layer);
        QVERIFY(cel && !cel->strokes().last().patch.isEmpty());
        QCOMPARE(r.frame(), before); // os mesmos pixels
        // a borracha agora apaga pixels
        r.editor.undo();
        QCOMPARE(r.textStrokes(r.doc()->currentIndex(), layer), 1);
    }

    void theTransformToolMovesTextWithoutBakingIt()
    {
        Rig r;
        const LayerId layer = r.doc()->currentLayerId();
        r.stage.selectTool("text");
        QVERIFY(r.text.beginAt(30, 40));
        r.text.setContent("Mover");
        QVERIFY(r.text.confirm());
        QVERIFY(r.sel.beginTransform()); // todo o desenho da camada
        r.sel.nudge(20, 10);
        r.sel.scaleBy(2.0);
        QVERIFY(r.sel.confirmTransform());
        const Stroke s = r.doc()->cel(r.doc()->currentFrameId(), layer)->strokes().first();
        QVERIFY(s.isText()); // continua texto (caminho vetorial)
        QCOMPARE(s.text.content, QStringLiteral("Mover"));
        QVERIFY(std::abs(std::hypot(s.text.transform.m11(), s.text.transform.m12()) - 2.0) < 1e-6);
    }

    void switchingFrameOrToolConfirmsAndLockedLayersRefuse()
    {
        Rig r(canvas(), 2);
        const LayerId layer = r.doc()->currentLayerId();
        r.stage.selectTool("text");
        QVERIFY(r.text.beginAt(10, 10));
        r.text.setContent("auto");
        r.editor.selectFrame(1); // trocar de quadro não perde o texto
        QVERIFY(!r.text.editing());
        QCOMPARE(r.textStrokes(0, layer), 1);
        QVERIFY(r.text.beginAt(10, 10));
        r.text.setContent("ferramenta");
        r.stage.selectTool("pencil");
        QVERIFY(!r.text.editing());
        QCOMPARE(r.textStrokes(1, layer), 1);
        r.editor.setLayerLocked(layer, true);
        r.stage.selectTool("text");
        QVERIFY(!r.text.beginAt(10, 10));
        QVERIFY(r.text.status().contains("bloqueada"));
        // o desenho mudou por baixo enquanto edita (desfazer, outra ferramenta): a edição é cancelada, nada gravado
        r.editor.setLayerLocked(layer, false);
        QVERIFY(r.text.beginAt(100, 100));
        r.text.setContent("x");
        const int steps = r.editor.undoStack()->count();
        r.doc()->setCel(r.doc()->currentFrameId(), layer, CelPtr());
        QVERIFY(!r.text.editing());
        QVERIFY(r.text.status().contains("cancelada"));
        QCOMPARE(r.editor.undoStack()->count(), steps);
    }

    void systemAndImportedFontsRespectTheLicense()
    {
        Rig r;
        QVERIFY(r.text.families().size() > 0);
        QVERIFY(!r.fonts.hasFamily("FlipPad Restrita"));
        // instalável: importa, vira família, e vai para o projeto ao ser usada
        QVERIFY(r.text.importFont(QUrl::fromLocalFile(fx("FlipPadTeste-Regular.ttf")).toString()));
        QVERIFY2(r.text.status().contains("vai junto no projeto"), qPrintable(r.text.status()));
        QVERIFY(r.fonts.hasFamily("FlipPad Teste"));
        QVERIFY(QFile::exists(r.dir.filePath("Fontes/FlipPadTeste-Regular.ttf")));
        QVERIFY(!r.text.importFont(fx("FlipPadTeste-Regular.ttf"))); // duas vezes, não
        // restrita: importa (o usuário instala), mas nunca vai para o projeto
        QVERIFY(r.text.importFont(fx("FlipPadRestrita.ttf")));
        QVERIFY(r.text.status().contains("não permite"));
        QVERIFY(r.text.importFont(fx("FlipPadVisualizar.otf")));
        QVERIFY(r.text.importFont(fx("FlipPadEditavel.otf")));
        QVERIFY(!r.text.importFont(fx("corrupt.ttf")));
        QVERIFY(r.text.status().contains("inválida"));
        QVariantList model = r.text.importedFonts();
        QCOMPARE(model.size(), 4);
        QVERIFY(!model[1].toMap().value("canEmbed").toBool());
        QCOMPARE(model[1].toMap().value("embedding").toString(), QStringLiteral("restrita"));
        r.text.setFontFilter("flippad");
        QVERIFY(r.text.families().contains("FlipPad Teste"));
        QVERIFY(!r.text.families().contains("DejaVu Sans"));
        // usar as quatro em textos
        r.stage.selectTool("text");
        int y = 10;
        for (const char* family : {"FlipPad Teste", "FlipPad Restrita", "FlipPad Visualizar", "FlipPad Editavel"}) {
            QVERIFY(r.text.beginAt(10, y));
            r.text.setFamily(family);
            r.text.setContent("ABC");
            QVERIFY(r.text.confirm());
            y += 45;
        }
        QStringList embedded;
        for (const EmbeddedFont& f : r.doc()->fonts())
            embedded << f.family;
        embedded.sort();
        QCOMPARE(embedded, (QStringList{"FlipPad Editavel", "FlipPad Teste"}));
        // o arquivo salvo leva só as incorporáveis
        const QString path = r.dir.filePath("fontes.flippad.json");
        QVERIFY(r.editor.saveProject(path));
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QJsonArray fonts = QJsonDocument::fromJson(f.readAll()).object().value("fonts").toArray();
        QCOMPARE(fonts.size(), 2);
        // remover a importada: some da pasta
        QVERIFY(r.text.removeFont("FlipPad Restrita"));
        QVERIFY(!QFile::exists(r.dir.filePath("Fontes/FlipPadRestrita.ttf")));
    }

    void boldAndItalicOnlyWhenTheFontHasThem()
    {
        Rig r;
        QVERIFY(r.text.importFont(fx("FlipPadTeste.ttc"))); // coleção: Regular + Bold
        r.stage.selectTool("text");
        QVERIFY(r.text.beginAt(10, 10));
        r.text.setFamily("FlipPad Teste");
        QVERIFY(r.text.boldAvailable());
        QVERIFY(!r.text.italicAvailable());
        r.text.setItalic(true);
        QVERIFY(!r.text.italic());
        QVERIFY(r.text.status().contains("itálico"));
        r.text.setBold(true);
        QVERIFY(r.text.bold());
        // espaçamento: mais espaço entre letras = caixa mais larga; entre linhas = mais alta
        r.text.setContent("ABC\nABC");
        const double w = r.text.draft().box.width(), h = r.text.draft().box.height();
        r.text.setLetterSpacing(20);
        QVERIFY(r.text.draft().box.width() > w + 30);
        r.text.setLineHeight(2.5);
        QVERIFY(r.text.draft().box.height() > h + 20);
        r.text.setSize(10000); // limitado
        QCOMPARE(r.text.size(), qreal(TextElement::kMaxSize));
        r.text.cancel();
        QCOMPARE(r.editor.undoStack()->count(), 0);
    }

    // ------------------------------------------------------------------------------------------ áudio
    void audioIsImportedTrimmedPlacedAndUndone()
    {
        Rig r(canvas(), 10);
        const QString wav = writeWav(r.dir, "voz.wav", ramp(8000, 2.0));
        QVERIFY(r.audio.importAudio(wav));
        QVERIFY(r.audio.hasAudio());
        QCOMPARE(r.audio.name(), QStringLiteral("voz"));
        QCOMPARE(r.audio.formatLabel(), QStringLiteral("WAV"));
        QCOMPARE(r.audio.duration(), 2.0);
        QVERIFY(r.audio.decoded());
        QCOMPARE(r.audio.peaks().size(), 200);
        QCOMPARE(r.editor.undoText(), QStringLiteral("Importar áudio"));
        r.audio.setTrim(0.5, 1.5);
        QCOMPARE(r.audio.trimStart(), 0.5);
        QCOMPARE(r.audio.trimEnd(), 1.5);
        r.audio.setStartFrame(4); // quadro 4 = índice 3 = 0,25 s a 12 fps
        QCOMPARE(r.audio.startTime(), 0.25);
        QCOMPARE(r.audio.window(), (media::AudioWindow{250'000, 500'000, 1'000'000}));
        // arrastar o volume = UM passo
        const int steps = r.editor.undoStack()->count();
        r.audio.setVolume(0.8, true);
        r.audio.setVolume(0.5, true);
        r.audio.setVolume(0.3, true);
        r.audio.endDrag();
        QCOMPARE(r.editor.undoStack()->count(), steps + 1);
        QVERIFY(std::abs(r.audio.volume() - 0.3) < 1e-6);
        // trecho mínimo: não inverte
        r.audio.setTrim(1.4, 1.41);
        QVERIFY(r.audio.trimEnd() - r.audio.trimStart() >= 0.05 - 1e-9);
        // substituir e remover: um passo cada; desfazer volta a faixa anterior sem decodificar de novo
        const QString other = writeWav(r.dir, "musica.wav", ramp(8000, 1.0));
        QVERIFY(r.audio.importAudio(other));
        QCOMPARE(r.editor.undoText(), QStringLiteral("Substituir áudio"));
        QCOMPARE(r.audio.duration(), 1.0);
        r.editor.undo();
        QCOMPARE(r.audio.name(), QStringLiteral("voz"));
        QVERIFY(r.audio.decoded());
        QVERIFY(r.audio.removeAudio());
        QVERIFY(!r.audio.hasAudio());
        QVERIFY(!r.audio.decoded());
        r.editor.undo();
        QVERIFY(r.audio.hasAudio());
        QVERIFY(r.audio.decoded());
        QCOMPARE(r.fake.decodes, 0); // tudo WAV: decodificador próprio, sem a plataforma
    }

    void platformFormatsUseTheAsyncDecoder()
    {
        Rig r(canvas(), 3);
        QVERIFY(r.audio.importAudio(fx("tone.mp3")));
        QVERIFY(r.audio.decoding());
        QVERIFY(!r.audio.hasAudio()); // só entra quando termina
        QVERIFY(r.audio.waitDecoded());
        QVERIFY(r.audio.hasAudio());
        QCOMPARE(r.audio.formatLabel(), QStringLiteral("MP3"));
        QCOMPARE(r.fake.decodes, 1);
        QCOMPARE(r.doc()->audio()->data.size(), QFileInfo(fx("tone.mp3")).size()); // o arquivo ORIGINAL fica no projeto
        // sem decodificador: MP3 recusado com mensagem; WAV/AIFF continuam
        r.fake.decoderAvailable = false;
        QVERIFY(!r.audio.importAudio(fx("tone.flac")));
        QVERIFY(r.audio.status().contains("WAV ou AIFF"));
        QVERIFY(r.audio.importAudio(fx("tone.aiff")));
        QVERIFY(!r.audio.importAudio(fx("tone.ogg")));
        QVERIFY(r.audio.status().contains("Ogg"));
        QVERIFY(!r.audio.importAudio(fx("alpha.png")));
    }

    void realPlatformDecoderReadsEveryFormat_data()
    {
        QTest::addColumn<QString>("file");
        for (const char* f : {"tone.mp3", "tone.flac", "tone.m4a", "tone.aac"})
            QTest::newRow(f) << fx(f);
    }
    void realPlatformDecoderReadsEveryFormat()
    {
        QFETCH(QString, file);
        if (!platformHasMultimedia())
            QSKIP("compilado sem Qt Multimedia");
        QTemporaryDir dir;
        EditorController editor(canvas(), 3);
        AudioController audio(&editor); // o da plataforma
        QVERIFY(audio.importAudio(file));
        QVERIFY(audio.waitDecoded(30000));
        if (!audio.hasAudio())
            QSKIP(qPrintable(QStringLiteral("o decodificador desta plataforma recusou: ") + audio.status()));
        QVERIFY2(std::abs(audio.duration() - 0.25) < 0.08, qPrintable(QString::number(audio.duration())));
        QVERIFY(audio.decoded());
        int loud = 0;
        for (char p : audio.peaks())
            loud += uchar(p) > 20;
        QVERIFY(loud > 10);
    }

    void playbackStartsAtTheCurrentFrameAndStaysInSync()
    {
        Rig r(canvas(160, 100, 10), 10); // 10 fps, 10 quadros de 100 ms
        QVERIFY(r.audio.importAudio(writeWav(r.dir, "a.wav", ramp(8000, 3.0))));
        r.audio.setStartFrame(3); // começa em 200 ms
        r.editor.selectFrame(5);
        r.editor.play();
        QVERIFY(r.fake.running);
        QCOMPARE(r.fake.mixer->position(), qint64(500'000)); // a posição do quadro 6
        QCOMPARE(r.audio.heardUs(), qint64(500'000));
        // o mixer entrega o trecho certo: 500 ms na animação = 300 ms no arquivo (começa no quadro 3)
        std::vector<qint16> out(2);
        r.fake.mixer->seek(500'000);
        r.fake.mixer->render(out.data(), 1);
        QCOMPARE(out[0], qint16(2400)); // amostra 2400 da rampa (300 ms a 8 kHz)
        // quadros andando no ritmo: sem reposicionar
        r.fake.played = 100'000;
        r.doc()->setCurrentIndex(6);
        QCOMPARE(r.audio.resyncCount(), 0);
        // o áudio escorregou 150 ms: reposiciona no quadro
        r.fake.played = 350'000;
        r.doc()->setCurrentIndex(7);
        QCOMPARE(r.audio.resyncCount(), 1);
        QCOMPARE(r.fake.mixer->position(), qint64(700'000));
        // laço: voltou ao primeiro quadro -> recomeça do início da animação
        const int starts = r.fake.starts;
        r.doc()->setCurrentIndex(0);
        QCOMPARE(r.fake.starts, starts + 1);
        QCOMPARE(r.fake.mixer->position(), qint64(0));
        // pausar desliga
        r.editor.pause();
        QVERIFY(!r.fake.running);
    }

    void pingPongIsSilentOnTheWayBack()
    {
        Rig r(canvas(160, 100, 10), 6);
        r.doc()->setPlaybackMode(PlaybackMode::PingPong);
        QVERIFY(r.audio.importAudio(writeWav(r.dir, "a.wav", ramp(8000, 3.0))));
        r.editor.selectFrame(4);
        r.editor.play();
        QVERIFY(r.fake.running);
        r.fake.played = 100'000;
        r.doc()->setCurrentIndex(5);
        QVERIFY(r.fake.running);
        r.doc()->setCurrentIndex(4); // voltando
        QVERIFY(!r.fake.running);
        r.doc()->setCurrentIndex(3);
        QVERIFY(!r.fake.running);
        r.doc()->setCurrentIndex(0);
        r.doc()->setCurrentIndex(1); // indo de novo
        QVERIFY(r.fake.running);
        QCOMPARE(r.fake.mixer->position(), qint64(100'000));
        r.editor.pause();
    }

    void timingChangesMoveTheAudioWindow()
    {
        Rig r(canvas(160, 100, 10), 6);
        QVERIFY(r.audio.importAudio(writeWav(r.dir, "a.wav", ramp(8000, 1.0))));
        r.audio.setStartFrame(3);
        QCOMPARE(r.audio.window().startUs, qint64(200'000));
        r.doc()->setFrameHold(0, 4); // o primeiro quadro passa a durar 400 ms
        QCOMPARE(r.audio.window().startUs, qint64(500'000));
        r.editor.setFps(20);
        QCOMPARE(r.audio.window().startUs, qint64(250'000));
        QCOMPARE(r.audio.animationDuration(), (4 + 5) / 20.0);
    }

    void withoutOutputTheAudioIsKeptButDoesNotPlay()
    {
        Rig r(canvas(), 3);
        r.fake.outputAvailable = false;
        QVERIFY(!r.audio.canPlay());
        QVERIFY(r.audio.playbackNote().contains("sem saída"));
        QVERIFY(r.audio.importAudio(writeWav(r.dir, "a.wav", ramp(8000, 1.0))));
        r.editor.play();
        QVERIFY(!r.fake.running);
        r.editor.pause();
    }

    void recordingWithTheAnimationBecomesTheTrack()
    {
        Rig r(canvas(160, 100, 10), 8);
        QVERIFY(r.audio.canRecord());
        QVERIFY(r.audio.importAudio(writeWav(r.dir, "antes.wav", ramp(8000, 1.0))));
        r.editor.selectFrame(2);
        QVERIFY(r.audio.startRecording(true));
        QVERIFY(r.audio.recording());
        QVERIFY(r.editor.isPlaying());
        QVERIFY(!r.fake.running); // a faixa anterior fica muda durante a gravação (não vaza para o microfone)
        r.fake.captured = ramp(16000, 1.5);
        QCOMPARE(r.audio.recordSeconds(), 1.5);
        QVERIFY(r.audio.stopRecording());
        QVERIFY(!r.editor.isPlaying());
        QVERIFY(r.audio.hasAudio());
        QCOMPARE(r.audio.formatLabel(), QStringLiteral("WAV"));
        QCOMPARE(r.audio.duration(), 1.5);
        QCOMPARE(r.audio.startFrameNumber(), 3); // começa onde a gravação começou
        QCOMPARE(r.editor.undoText(), QStringLiteral("Substituir áudio pela gravação"));
        r.editor.undo();
        QCOMPARE(r.audio.name(), QStringLiteral("antes"));
        // curta demais / cancelar / sem microfone
        QVERIFY(r.audio.startRecording(false));
        r.fake.captured = ramp(8000, 0.01);
        QVERIFY(!r.audio.stopRecording());
        QVERIFY(r.audio.status().contains("curta"));
        QVERIFY(r.audio.startRecording(false));
        r.audio.cancelRecording();
        QCOMPARE(r.audio.name(), QStringLiteral("antes"));
        r.fake.inputAvailable = false;
        QVERIFY(!r.audio.startRecording(false));
        QVERIFY(r.audio.status().contains("microfone"));
    }

    // Com um dispositivo de som do SISTEMA (aqui: PulseAudio com saída nula e o "monitor" dela como microfone; sem servidor
    // de som o teste é pulado). Confere a ligação com o Qt Multimedia: a saída começa e é alimentada pelo mixer, para ao
    // pausar e a gravação produz uma faixa. O RITMO não é avaliado: a saída nula deste ambiente não consome em tempo real
    // (até o pacat leva 3 s para tocar 2 s), então a sincronia com um alto-falante de verdade fica para teste em aparelho.
    void systemAudioDevicesAreWiredUp()
    {
        if (!platformHasMultimedia())
            QSKIP("compilado sem Qt Multimedia");
        QTemporaryDir dir;
        EditorController editor(canvas(160, 100, 10), 30); // 30 quadros de 100 ms
        AudioController audio(&editor);
        if (!audio.canPlay())
            QSKIP("nenhuma saída de som neste computador");
        QVERIFY(audio.importAudio(writeWav(dir, "a.wav", ramp(44100, 4.0))));
        const qint64 startPos = 80'000; // o mixer começa adiantado pelo buffer do dispositivo (quadro 0 + 80 ms)
        editor.play();
        QTRY_VERIFY(audio.playingAudio());
        QTest::qWait(800);
        const qint64 fed = audio.mixer().position() - startPos;
        const qint64 heard = audio.heardUs();
        editor.pause();
        QVERIFY(!audio.playingAudio());
        qInfo() << "em 0,8 s: mixer entregou" << fed << "µs; dispositivo diz ter tocado" << heard << "µs; reposicionamentos"
                << audio.resyncCount() << (audio.driftCorrection() ? "(correção ligada)" : "(correção desligada: relógio instável)");
        QVERIFY(fed > 0);                 // o dispositivo pediu amostras
        QVERIFY(audio.resyncCount() <= 3); // nunca recomeça sem parar (no máximo 3 antes de desligar a correção)
        if (!audio.canRecord())
            QSKIP("nenhum microfone neste computador");
        QVERIFY(audio.startRecording(false));
        QTest::qWait(600);
        QVERIFY(audio.stopRecording() || audio.status().contains("curta"));
    }

    // ------------------------------------------------------------------------------------------ salvar e reabrir
    void everythingSurvivesSavingAndReopening()
    {
        Rig r(canvas(), 3);
        QVERIFY(r.text.importFont(fx("FlipPadEditavel.otf")));
        // imagem com transparência numa camada nova em todos os quadros
        QVERIFY(r.importer.openFile(fx("alpha.tga"), "photo"));
        r.importer.setAllFrames(true);
        QVERIFY(r.importer.placeImage());
        QVERIFY(r.sel.confirmTransform());
        // GIF
        QVERIFY(r.importer.openFile(fx("durations.gif"), "gif"));
        QVERIFY(r.importer.startGif());
        QVERIFY(r.importer.waitForGif());
        // texto com fonte importada, girado, em duas linhas
        r.editor.selectFrame(0);
        r.stage.selectTool("text");
        QVERIFY(r.text.beginAt(20, 20));
        r.text.setFamily("FlipPad Editavel");
        r.text.setContent("Linha 1\nLinha 2");
        r.text.setRotation(-12);
        r.text.setLetterSpacing(3);
        QVERIFY(r.text.confirm());
        // áudio (MP3: o original vai no projeto) com trecho e volume
        QVERIFY(r.audio.importAudio(fx("tone.mp3")));
        QVERIFY(r.audio.waitDecoded());
        r.audio.setTrim(0.05, 0.2);
        r.audio.setVolume(1.5);
        r.audio.setStartFrame(2);
        QList<QImage> frames;
        for (int i = 0; i < r.doc()->frameCount(); ++i)
            frames << r.frame(i);
        const QString path = r.dir.filePath("tudo.flippad.json");
        QVERIFY(r.editor.saveProject(path));
        const LoadResult back = ProjectSerializer::load(path);
        QVERIFY2(back.ok(), qPrintable(back.error));
        const AnimationDocument& d = *back.document;
        QCOMPARE(d.frameCount(), r.doc()->frameCount());
        QCOMPARE(d.layerCount(), r.doc()->layerCount());
        QCOMPARE(*d.audio(), *r.doc()->audio());
        QCOMPARE(d.fonts(), r.doc()->fonts());
        for (int i = 0; i < d.frameCount(); ++i) {
            QCOMPARE(d.frameAt(i).holdCount(), r.doc()->frameAt(i).holdCount());
            for (const Layer& l : d.scene().layers) {
                const CelPtr a = d.frameAt(i).cel(l.id), b = r.doc()->frameAt(i).cel(l.id);
                QCOMPARE(bool(a), bool(b));
                if (a)
                    QCOMPARE(a->strokes(), b->strokes());
            }
        }
        // abrir no editor: os mesmos pixels em todos os quadros e o áudio decodificado de novo
        QVERIFY(r.editor.openProject(path));
        QVERIFY(r.audio.waitDecoded());
        QVERIFY(r.audio.decoded());
        QCOMPARE(r.audio.volume(), 1.5);
        for (int i = 0; i < r.doc()->frameCount(); ++i)
            QCOMPARE(r.frame(i), frames[i]);
    }

    void projectFontsAreRegisteredAndMissingOnesReported()
    {
        // projeto com um texto numa família que não existe aqui: aviso claro, o projeto abre
        Rig r;
        TextElement t;
        t.content = "x";
        t.family = "Fonte Que Nao Existe";
        t.box = text::measure(t);
        Stroke s;
        s.id = r.doc()->allocateStrokeId();
        s.brush.tool = ToolType::Text;
        s.text = t;
        r.doc()->setCel(r.doc()->currentFrameId(), r.doc()->currentLayerId(), CelContent::create(r.doc()->allocateContentId(), {s}));
        const QString path = r.dir.filePath("sem-fonte.flippad.json");
        QVERIFY(r.editor.saveProject(path));
        QVERIFY(r.editor.openProject(path));
        QVERIFY2(r.text.status().contains("Fonte Que Nao Existe"), qPrintable(r.text.status()));
    }
};

QTEST_MAIN(TstImport)
#include "tst_import.moc"
