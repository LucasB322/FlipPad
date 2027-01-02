// Mega Update, Parte 1 — camadas de IMAGEM: o arquivo original fica no projeto e a colocação (posição, escala, giro,
// espelho, recorte, quadros) é aplicada na composição. Confere pixel a pixel: a tela, a miniatura e a exportação mostram
// a mesma coisa; a caixa de transformação mexe só na colocação; desenhar numa camada de mídia é recusado; copiar e colar
// leva o arquivo para outro projeto; o quadro exporta em WebP com transparência.
#include <QBuffer>
#include <QImageReader>
#include <QImageWriter>
#include <QPainter>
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
#include "export/ExportSettings.h"
#include "export/FrameExporter.h"
#include "export/ImageEncoders.h"
#include "rendering/FrameRenderer.h"

using namespace flippad;

namespace {

AnimationSettings canvas()
{
    AnimationSettings s;
    s.canvasWidth = 200;
    s.canvasHeight = 120;
    s.framesPerSecond = 12;
    return s;
}

// 40 x 20: metade esquerda vermelha, metade direita azul, com uma faixa verde no topo (dá para saber giro e espelho)
QByteArray quadrantPng()
{
    QImage img(40, 20, QImage::Format_ARGB32);
    img.fill(QColor(220, 20, 20));
    QPainter p(&img);
    p.fillRect(20, 0, 20, 20, QColor(20, 40, 220));
    p.fillRect(0, 0, 40, 4, QColor(20, 200, 40));
    p.end();
    QByteArray png;
    QBuffer b(&png);
    b.open(QIODevice::WriteOnly);
    img.save(&b, "PNG");
    return png;
}

enum class Tone { Paper, Red, Blue, Green, Other };
Tone toneOf(QRgb c)
{
    const int r = qRed(c), g = qGreen(c), b = qBlue(c);
    if (r > 180 && g < 70 && b < 70)
        return Tone::Red;
    if (b > 180 && r < 70 && g < 90)
        return Tone::Blue;
    if (g > 160 && r < 70 && b < 90)
        return Tone::Green;
    if (r > 200 && g > 200 && b > 180)
        return Tone::Paper;
    return Tone::Other;
}

struct Rig {
    QTemporaryDir dir;
    EditorController editor{canvas(), 4};
    StageController stage{&editor, dir.filePath(QStringLiteral("interface.ini"))};
    TimelineController timeline{&editor, dir.filePath(QStringLiteral("timeline.ini"))};
    SelectionController sel{&editor, &stage};
    FontLibrary fonts{dir.filePath(QStringLiteral("Fontes"))};
    TextController text{&editor, &stage, &fonts};
    AudioController audio{&editor};
    ImportController importer{&editor, &stage, &sel, &text, &audio};
    MediaLayerController media{&editor};

    Rig() { sel.setTimeline(&timeline); }
    AnimationDocument* doc() { return editor.document(); }
    // importa o PNG como camada de imagem, no tamanho original, centrada em (100, 60)
    LayerId importQuadrants()
    {
        const QString path = dir.filePath(QStringLiteral("quadrantes.png"));
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly))
            return kInvalidLayerId;
        f.write(quadrantPng());
        f.close();
        if (!importer.openFile(path, QStringLiteral("photo")))
            return kInvalidLayerId;
        importer.setFitToStage(false);
        if (!importer.placeImage() || !sel.confirmTransform())
            return kInvalidLayerId;
        return doc()->currentLayerId();
    }
    QImage frame(int index) { return editor.renderer()->composeFrame(doc()->frameAt(index).id()); }
    Tone at(int index, int x, int y) { return toneOf(frame(index).pixel(x, y)); }
};

} // namespace

class TstMediaLayers : public QObject {
    Q_OBJECT
private slots:
    void anImportedImageIsALayerWithTheOriginalFile()
    {
        Rig r;
        r.editor.selectFrame(1);
        const int layersBefore = r.doc()->layerCount();
        const LayerId id = r.importQuadrants();
        QVERIFY(id != kInvalidLayerId);
        QCOMPARE(r.doc()->layerCount(), layersBefore + 1);
        const Layer* l = r.doc()->layerById(id);
        QCOMPARE(l->content, LayerContent::Image);
        QCOMPARE(r.editor.undoText(), QStringLiteral("Importar imagem"));
        const MediaAsset* a = r.doc()->asset(l->media.assetId);
        QVERIFY(a);
        QCOMPARE(a->data, quadrantPng()); // o arquivo original, byte a byte
        QCOMPARE(QSize(a->width, a->height), QSize(40, 20));
        QCOMPARE(l->media.startFrame, 1); // na agulha
        QCOMPARE(l->media.frameCount, 0); // até o fim
        // nenhuma célula de desenho mudou: a imagem não virou pixel de desenho
        for (int f = 0; f < r.doc()->frameCount(); ++f)
            QVERIFY(!r.doc()->frameAt(f).cel(id));
        // na tela: centrada no Stage, tamanho original
        QCOMPARE(r.at(1, 90, 62), Tone::Red);
        QCOMPARE(r.at(1, 110, 62), Tone::Blue);
        QCOMPARE(r.at(1, 100, 51), Tone::Green);
        QCOMPARE(r.at(1, 70, 62), Tone::Paper);
        QCOMPARE(r.at(0, 90, 62), Tone::Paper); // antes da agulha não aparece
        QCOMPARE(r.at(3, 90, 62), Tone::Red);   // e vai até o fim
        // desenhar nela é recusado com o motivo
        QCOMPARE(r.editor.drawBlockReason(), QStringLiteral("media"));
        QVERIFY(!r.doc()->setCel(r.doc()->frameAt(1).id(), id, CelContent::create(r.doc()->allocateContentId(), {})));
        r.editor.undo();
        QCOMPARE(r.doc()->layerCount(), layersBefore);
        QCOMPARE(r.at(1, 90, 62), Tone::Paper);
    }

    void placementRotatesFlipsScalesAndCropsWithoutTouchingTheFile()
    {
        Rig r;
        r.editor.selectFrame(0);
        const LayerId id = r.importQuadrants();
        QVERIFY(id != kInvalidLayerId);
        const QByteArray original = r.doc()->asset(r.doc()->layerById(id)->media.assetId)->data;
        // 90° no sentido horário: o topo verde vai para a direita; o vermelho (esquerda) vai para cima
        QVERIFY(r.media.setRotation(90));
        QCOMPARE(r.at(0, 100, 48), Tone::Red);
        QCOMPARE(r.at(0, 100, 72), Tone::Blue);
        QCOMPARE(r.at(0, 108, 60), Tone::Green);
        QVERIFY(r.media.setRotation(0));
        // espelho horizontal: azul à esquerda
        QVERIFY(r.media.flipHorizontal());
        QCOMPARE(r.at(0, 90, 62), Tone::Blue);
        QCOMPARE(r.at(0, 110, 62), Tone::Red);
        QVERIFY(r.media.flipHorizontal());
        // escala 2x pelo tamanho (mantendo a proporção)
        QVERIFY(r.media.setSize(80, 0, true));
        QCOMPARE(r.media.widthPx(), 80.0);
        QCOMPARE(r.media.heightPx(), 40.0);
        QCOMPARE(r.at(0, 65, 62), Tone::Red);
        QCOMPARE(r.at(0, 135, 62), Tone::Blue);
        QVERIFY(r.media.setSize(40, 0, true));
        // recortar a metade direita: o vermelho fica onde estava, o azul some
        QVERIFY(r.media.setCrop(0, 0, 0.5, 0));
        QCOMPARE(r.at(0, 90, 62), Tone::Red);
        QCOMPARE(r.at(0, 110, 62), Tone::Paper);
        QCOMPARE(r.media.widthPx(), 20.0);
        // posição
        QVERIFY(r.media.setPosition(30, 30));
        QCOMPARE(r.at(0, 30, 32), Tone::Red);
        QCOMPARE(r.at(0, 90, 62), Tone::Paper);
        // tamanho original e caber no Stage
        QVERIFY(r.media.resetPlacement());
        QCOMPARE(r.at(0, 110, 62), Tone::Blue);
        QVERIFY(r.media.fitToStage()); // 40x20 -> 200x100
        QCOMPARE(r.at(0, 10, 60), Tone::Red);
        QCOMPARE(r.at(0, 190, 60), Tone::Blue);
        // o arquivo nunca mudou; desfazer tudo volta à colocação de antes, passo a passo
        QCOMPARE(r.doc()->asset(r.doc()->layerById(id)->media.assetId)->data, original);
        r.editor.undo();
        r.editor.undo();
        QCOMPARE(r.at(0, 30, 32), Tone::Red);
        // quadros: só no quadro 2
        QVERIFY(r.media.setFrames(2, 1));
        QCOMPARE(r.at(0, 30, 32), Tone::Paper);
        QCOMPARE(r.at(1, 30, 32), Tone::Red);
        QCOMPARE(r.at(2, 30, 32), Tone::Paper);
        // visibilidade e bloqueio são os da camada
        Layer hidden = *r.doc()->layerById(id);
        hidden.visible = false;
        QVERIFY(r.doc()->updateLayer(id, hidden));
        QCOMPARE(r.at(1, 30, 32), Tone::Paper);
        hidden.visible = true;
        hidden.locked = true;
        QVERIFY(r.doc()->updateLayer(id, hidden));
        QVERIFY(!r.media.setPosition(50, 50)); // bloqueada: nada muda
        QVERIFY(r.media.status().contains(QStringLiteral("bloqueada")));
    }

    void theTransformBoxMovesThePlacementInOneStep()
    {
        Rig r;
        r.editor.selectFrame(0);
        const LayerId id = r.importQuadrants();
        QVERIFY(id != kInvalidLayerId);
        const int steps = r.editor.undoStack()->count();
        QVERIFY(r.sel.beginTransform()); // a camada atual é de imagem: a caixa mexe na colocação
        QVERIFY(r.sel.transforming());
        TransformState s = r.sel.transformState();
        s.translate += QPointF(-60, -30);
        s.rotation = 180;
        r.sel.setTransformState(s);
        QVERIFY(r.sel.confirmTransform());
        QCOMPARE(r.editor.undoStack()->count(), steps + 1);
        QCOMPARE(r.editor.undoText(), QStringLiteral("Transformar imagem"));
        const MediaPlacement& m = r.doc()->layerById(id)->media;
        QVERIFY(std::abs(m.x - 40) < 0.01 && std::abs(m.y - 30) < 0.01);
        QVERIFY(std::abs(std::fmod(m.rotation + 360, 360) - 180) < 0.01);
        QVERIFY(std::abs(m.scaleX - 1.0) < 1e-6 && std::abs(m.scaleY - 1.0) < 1e-6);
        QCOMPARE(r.at(0, 30, 32), Tone::Blue); // girada 180°: o azul vai para a esquerda
        QCOMPARE(r.at(0, 50, 32), Tone::Red);
        QVERIFY(r.doc()->frameAt(0).cel(id) == nullptr); // continua sem pixels de desenho
        r.editor.undo();
        QCOMPARE(r.at(0, 90, 62), Tone::Red);
    }

    void exportThumbnailsAndCanvasShowTheSameImage()
    {
        Rig r;
        r.editor.selectFrame(0);
        const LayerId id = r.importQuadrants();
        QVERIFY(id != kInvalidLayerId);
        QVERIFY(r.media.setRotation(30));
        QVERIFY(r.media.setCrop(0.1, 0, 0.2, 0.1));
        const QImage screen = r.frame(0);
        OfflineRenderer offline(canvas(), r.doc()->scene());
        const QImage exported = offline.render(0, true);
        QCOMPARE(exported.size(), screen.size());
        int worst = 0;
        for (int y = 0; y < screen.height(); ++y)
            for (int x = 0; x < screen.width(); ++x) {
                const QRgb a = screen.pixel(x, y), b = exported.pixel(x, y);
                worst = std::max({worst, std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)), std::abs(qBlue(a) - qBlue(b))});
            }
        QVERIFY2(worst <= 2, qPrintable(QString::number(worst)));
        // miniatura da camada: só a imagem, em escala
        const QImage thumb = r.editor.renderer()->layerThumbnail(r.doc()->frameAt(0).id(), id, 100);
        QCOMPARE(thumb.width(), 100);
        bool red = false;
        for (int y = 0; y < thumb.height(); ++y)
            for (int x = 0; x < thumb.width(); ++x)
                red = red || toneOf(thumb.pixel(x, y)) == Tone::Red;
        QVERIFY(red);
        // o quadro atual exportado como imagem WebP (com transparência e qualidade)
        if (!imageFormatAvailable(ImageFormat::Webp))
            QSKIP("o plugin WebP do Qt não está instalado aqui");
        const QImage transparent = offline.render(0, false);
        QString error;
        const QByteArray webp = encodeImage(transparent, ImageFormat::Webp, 100, true, &error);
        QVERIFY2(!webp.isEmpty(), qPrintable(error));
        QVERIFY(webp.startsWith("RIFF") && webp.mid(8, 4) == "WEBP");
        QImage back;
        QVERIFY(back.loadFromData(webp, "WEBP"));
        QCOMPARE(back.size(), transparent.size());
        QCOMPARE(qAlpha(back.pixel(2, 2)), 0);                    // fora da imagem: transparente
        QCOMPARE(toneOf(back.pixel(90, 62) | 0xFF000000), Tone::Red); // sem perdas (qualidade 100)
        const QByteArray lossy = encodeImage(transparent, ImageFormat::Webp, 20, true, &error);
        QVERIFY(!lossy.isEmpty() && lossy.size() < webp.size());
    }

    void copyPasteCarriesTheFileToAnotherProject()
    {
        Rig r;
        r.editor.selectFrame(0);
        const LayerId id = r.importQuadrants();
        QVERIFY(id != kInvalidLayerId);
        QVERIFY(r.media.setPosition(40, 40));
        QVERIFY(r.media.copyLayer());
        QVERIFY(r.media.canPaste());
        // duplicar a camada copia a colocação (o arquivo é o mesmo ativo)
        r.timeline.duplicateLayer(id);
        const Layer* dup = r.doc()->layerById(r.doc()->currentLayerId());
        QVERIFY(dup && dup->id != id && dup->content == LayerContent::Image);
        QCOMPARE(dup->media.assetId, r.doc()->layerById(id)->media.assetId);
        QCOMPARE(r.doc()->assets().size(), 1);
        // outro projeto: colar traz o arquivo junto, a partir do quadro atual
        QVERIFY(r.editor.newProject());
        QVERIFY(r.doc()->assets().isEmpty());
        r.editor.selectFrame(0);
        QVERIFY(r.media.pasteLayer());
        QCOMPARE(r.editor.undoText(), QStringLiteral("Colar camada de mídia"));
        QCOMPARE(r.doc()->assets().size(), 1);
        QCOMPARE(r.at(0, 30, 42), Tone::Red);
        // salvar e reabrir: continua igual
        const QString path = r.dir.filePath(QStringLiteral("colada.flipad"));
        QVERIFY(r.editor.saveProject(path));
        QVERIFY(r.editor.newProject());
        QVERIFY(r.editor.openProject(path));
        QCOMPARE(r.at(0, 30, 42), Tone::Red);
    }

    void unsupportedFilesFallBackToDrawingWithAMessage()
    {
        Rig r;
        // TGA: o FlipPad decodifica, mas o leitor de imagens do Qt pode não ter o plugin: se não der para guardar como
        // camada de imagem, entra desenhada numa camada nova (com aviso), em vez de falhar
        QVERIFY(r.importer.openFile(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/alpha.tga"), QStringLiteral("photo")));
        const int layers = r.doc()->layerCount();
        QVERIFY(r.importer.placeImage());
        QVERIFY(r.sel.confirmTransform());
        QCOMPARE(r.doc()->layerCount(), layers + 1);
        const Layer& made = r.doc()->layerAt(r.doc()->currentLayerIndex());
        // o leitor do Qt só reconhece TGA pelo nome do arquivo (o formato não tem assinatura): pelo conteúdo, não
        QFile tga(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/alpha.tga"));
        QVERIFY(tga.open(QIODevice::ReadOnly));
        QBuffer buffer;
        buffer.setData(tga.readAll());
        buffer.open(QIODevice::ReadOnly);
        const bool qtReadsTga = !QImageReader::imageFormat(&buffer).isEmpty();
        QCOMPARE(made.content, qtReadsTga ? LayerContent::Image : LayerContent::Drawing);
        if (!qtReadsTga)
            QVERIFY2(r.importer.status().contains(QStringLiteral("desenho")), qPrintable(r.importer.status()));
    }
};

QTEST_MAIN(TstMediaLayers)
#include "tst_medialayers.moc"
