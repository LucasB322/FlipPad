#include <cstring>
#include <limits>
#include <memory>
#include <utility>
#include <functional>

#include <QBuffer>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtTest>

#include "drawing/StrokeRasterizer.h"
#include "persistence/ProjectSerializer.h"

using namespace flippad;

namespace {

AnimationSettings settings()
{
    AnimationSettings s;
    s.canvasWidth = 200;
    s.canvasHeight = 100;
    s.framesPerSecond = 12;
    return s;
}

Stroke makeStroke(AnimationDocument& doc, int seed, ToolType tool = ToolType::Brush)
{
    QRandomGenerator rng{quint32(seed)};
    Stroke s;
    s.id = doc.allocateStrokeId();
    s.brush.tool = tool;
    s.brush.color = QColor::fromRgba(QColor::fromHsv(rng.bounded(360), 200, 220).rgba()); // 8 bits, como o motor guarda
    s.brush.width = float(2 + rng.bounded(20)) + 0.25f;
    s.brush.pressureSensitive = (seed % 2) == 0;
    double x = 20 + rng.bounded(150), y = 20 + rng.bounded(60);
    for (int i = 0; i < 30; ++i) {
        x += rng.bounded(15) - 7;
        y += rng.bounded(15) - 7;
        s.points.append(StrokePoint{float(x) + 0.1f, float(y) - 0.3f, float(rng.generateDouble()),
                                    float(rng.bounded(61)) - 30.f, float(rng.bounded(61)) - 30.f});
    }
    return s;
}

CelPtr makeContent(AnimationDocument& doc, int seed, int strokes)
{
    QList<Stroke> list;
    for (int i = 0; i < strokes; ++i)
        list.append(makeStroke(doc, seed * 10 + i, i == 2 ? ToolType::Eraser : ToolType::Brush));
    return CelContent::create(doc.allocateContentId(), std::move(list));
}

// Projeto rico: camadas com propriedades variadas (acentos, opacidade, bloqueio, oculta), uma camada
// extra no meio, vários quadros com conteúdos diferentes, um quadro duplicado (conteúdo compartilhado),
// duração de quadro e seleção diferentes do padrão.
std::unique_ptr<AnimationDocument> richDocument()
{
    auto doc = std::make_unique<AnimationDocument>(settings(), 4);

    Layer p = doc->layerAt(0);
    p.name = QStringLiteral("Fundo azul — ção");
    p.opacity = 0.35;
    p.locked = true;
    doc->updateLayer(p.id, p);
    p = doc->layerAt(3);
    p.visible = false;
    doc->updateLayer(p.id, p);

    Layer extra;
    extra.id = doc->allocateLayerId();
    extra.name = QStringLiteral("Extra");
    extra.kind = LayerKind::Scenery;
    doc->insertLayer(2, extra);

    int seed = 1;
    for (int f = 0; f < doc->frameCount(); ++f) {
        for (int l = 0; l < doc->layerCount(); ++l) {
            if ((f + l) % 3 == 0)
                continue; // algumas células ficam vazias
            doc->setCel(doc->frameAt(f).id(), doc->layerAt(l).id, makeContent(*doc, seed++, 1 + (f + l) % 3));
        }
    }
    // Quadro duplicado: as células dele apontam para o MESMO conteúdo do quadro 1.
    doc->insertFrame(2, doc->frameAt(1).duplicated(doc->allocateFrameId()));
    AnimationFrame slow(doc->allocateFrameId());
    slow.setHoldCount(3);
    doc->insertFrame(0, slow);

    doc->setCurrentIndex(2);
    doc->setCurrentLayerIndex(1);
    doc->setFramesPerSecond(15);
    return doc;
}

QImage render(const CelContent& c)
{
    QImage img(200, 100, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    StrokeRasterizer::replay(img, c.strokes());
    return img;
}

// Compara dois documentos em profundidade: configurações, seleção, camadas, quadros, traços,
// o padrão de compartilhamento de conteúdo e os pixels de cada célula.
void compareDocuments(const AnimationDocument& a, const AnimationDocument& b)
{
    QCOMPARE(a.settings().canvasWidth, b.settings().canvasWidth);
    QCOMPARE(a.settings().canvasHeight, b.settings().canvasHeight);
    QCOMPARE(a.settings().framesPerSecond, b.settings().framesPerSecond);
    QCOMPARE(a.scene().name, b.scene().name);
    QCOMPARE(a.currentIndex(), b.currentIndex());
    QCOMPARE(a.currentLayerId(), b.currentLayerId());

    QCOMPARE(a.layerCount(), b.layerCount());
    for (int i = 0; i < a.layerCount(); ++i)
        QVERIFY2(a.layerAt(i) == b.layerAt(i), qPrintable(QString("camada %1 diferente").arg(i)));

    QCOMPARE(a.frameCount(), b.frameCount());
    QHash<ContentId, const CelContent*> pointerOfId;
    for (int f = 0; f < a.frameCount(); ++f) {
        const AnimationFrame& fa = a.frameAt(f);
        const AnimationFrame& fb = b.frameAt(f);
        QCOMPARE(fa.id(), fb.id());
        QCOMPARE(fa.holdCount(), fb.holdCount());
        QCOMPARE(fa.cels().size(), fb.cels().size());
        for (int l = 0; l < a.layerCount(); ++l) {
            const LayerId layer = a.layerAt(l).id;
            const CelPtr ca = fa.cel(layer), cb = fb.cel(layer);
            QCOMPARE(bool(ca), bool(cb));
            if (!ca)
                continue;
            QCOMPARE(ca->id(), cb->id());
            QVERIFY(ca->strokes() == cb->strokes()); // traços idênticos, bit a bit
            QVERIFY(render(*ca) == render(*cb));     // e os mesmos pixels
            // o mesmo id de conteúdo tem de ser o MESMO objeto (compartilhamento restaurado)
            const CelContent* known = pointerOfId.value(cb->id(), nullptr);
            QVERIFY(!known || known == cb.get());
            pointerOfId.insert(cb->id(), cb.get());
        }
    }
}

QString pointsWith(std::initializer_list<float> floats)
{
    QByteArray bytes;
    for (float f : floats) {
        quint32 bits;
        std::memcpy(&bits, &f, 4);
        bits = qToLittleEndian(bits);
        bytes.append(reinterpret_cast<const char*>(&bits), 4);
    }
    return QString::fromLatin1(bytes.toBase64());
}

// ------- edição de partes do JSON (para fabricar arquivos inválidos) -------
using Edit = std::function<void(QJsonObject&)>;

void editScene(QJsonObject& root, const Edit& f)
{
    QJsonObject scene = root["scenes"].toArray().at(0).toObject();
    f(scene);
    root["scenes"] = QJsonArray{scene};
}

void editArrayItem(QJsonObject& parent, const char* key, int index, const Edit& f)
{
    QJsonArray array = parent[QLatin1String(key)].toArray();
    QJsonObject item = array.at(index).toObject();
    f(item);
    array.replace(index, item);
    parent[QLatin1String(key)] = array;
}

void editLayer(QJsonObject& root, int i, const Edit& f) { editScene(root, [&](QJsonObject& s) { editArrayItem(s, "layers", i, f); }); }
void editFrame(QJsonObject& root, int i, const Edit& f) { editScene(root, [&](QJsonObject& s) { editArrayItem(s, "frames", i, f); }); }
void editContent(QJsonObject& root, int i, const Edit& f) { editArrayItem(root, "contents", i, f); }
void editStroke(QJsonObject& root, const Edit& f)
{
    editContent(root, 0, [&](QJsonObject& c) { editArrayItem(c, "strokes", 0, f); });
}

} // namespace

class TstPersistence : public QObject {
    Q_OBJECT
private slots:
    void roundTripThroughJsonPreservesEverything()
    {
        const auto doc = richDocument();
        QVERIFY(doc->layerCount() == 5 && doc->frameCount() == 6);

        const LoadResult loaded = ProjectSerializer::fromJson(ProjectSerializer::toJson(*doc));
        QVERIFY2(loaded.ok(), qPrintable(loaded.error));
        compareDocuments(*doc, *loaded.document);
    }

    void roundTripThroughAFilePreservesEverything()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("projeto.flippad"));
        const auto doc = richDocument();
        QString error;
        QVERIFY2(ProjectSerializer::save(*doc, path, &error), qPrintable(error));

        const LoadResult loaded = ProjectSerializer::load(path);
        QVERIFY2(loaded.ok(), qPrintable(loaded.error));
        compareDocuments(*doc, *loaded.document);
    }

    void sharedContentIsWrittenOnceAndRestoredShared()
    {
        const auto doc = richDocument();
        int cels = 0;
        QSet<ContentId> unique;
        for (int f = 0; f < doc->frameCount(); ++f) {
            for (auto it = doc->frameAt(f).cels().constBegin(); it != doc->frameAt(f).cels().constEnd(); ++it) {
                ++cels;
                unique.insert(it.value()->id());
            }
        }
        QVERIFY(unique.size() < cels); // o quadro duplicado compartilha conteúdo

        const QJsonDocument json = ProjectSerializer::toJson(*doc);
        QCOMPARE(json.object()["contents"].toArray().size(), unique.size()); // gravado uma única vez

        // O quadro duplicado (índices 2 e 3 do documento) aponta para os mesmos objetos depois de abrir.
        const LoadResult loaded = ProjectSerializer::fromJson(json);
        QVERIFY(loaded.ok());
        for (int l = 0; l < loaded.document->layerCount(); ++l) {
            const LayerId layer = loaded.document->layerAt(l).id;
            const CelPtr a = loaded.document->frameAt(2).cel(layer), b = loaded.document->frameAt(3).cel(layer);
            QCOMPARE(bool(a), bool(b));
            if (a)
                QVERIFY(a.get() == b.get());
        }
    }

    void minimalAndEmptyDocumentsRoundTrip()
    {
        {
            AnimationDocument doc(settings(), 1, LayerPreset::Single);
            const LoadResult loaded = ProjectSerializer::fromJson(ProjectSerializer::toJson(doc));
            QVERIFY2(loaded.ok(), qPrintable(loaded.error));
            QCOMPARE(loaded.document->frameCount(), 1);
            QCOMPARE(loaded.document->layerCount(), 1);
            compareDocuments(doc, *loaded.document);
        }
        {
            AnimationDocument doc(settings(), 5); // várias camadas e quadros, nenhuma célula
            const LoadResult loaded = ProjectSerializer::fromJson(ProjectSerializer::toJson(doc));
            QVERIFY2(loaded.ok(), qPrintable(loaded.error));
            compareDocuments(doc, *loaded.document);
            QCOMPARE(ProjectSerializer::toJson(doc).object()["contents"].toArray().size(), 0);
        }
    }

    void aLoadedDocumentIsFullyUsableAndCanBeSavedAgain()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("a.flippad"));
        const auto doc = richDocument();
        QVERIFY(ProjectSerializer::save(*doc, path));
        LoadResult loaded = ProjectSerializer::load(path);
        QVERIFY(loaded.ok());
        AnimationDocument& d = *loaded.document;

        // Os alocadores de ids continuam além de tudo o que veio do arquivo.
        QSet<FrameId> frameIds;
        for (int i = 0; i < d.frameCount(); ++i)
            frameIds.insert(d.frameAt(i).id());
        QVERIFY(!frameIds.contains(d.allocateFrameId()));
        for (int l = 0; l < d.layerCount(); ++l)
            QVERIFY(d.allocateLayerId() != d.layerAt(l).id);

        const CelPtr edited = d.cel(d.currentFrameId(), d.currentLayerId());
        const CelPtr next = edited ? edited->withStroke(d.allocateContentId(), makeStroke(d, 99))
                                   : CelContent::create(d.allocateContentId(), {makeStroke(d, 99)});
        QVERIFY(d.setCel(d.currentFrameId(), d.currentLayerId(), next));

        const QString path2 = dir.filePath(QStringLiteral("b.flippad"));
        QVERIFY(ProjectSerializer::save(d, path2));
        const LoadResult again = ProjectSerializer::load(path2);
        QVERIFY(again.ok());
        compareDocuments(d, *again.document);
    }

    // Bug achado na auditoria da fase 3: o domínio aceitava larguras que o leitor recusava (o limite do leitor
    // era 500) e o projeto salvo não reabria. Agora gravador e leitor usam as mesmas constantes.
    void extremeButValidBrushWidthsRoundTrip()
    {
        auto doc = std::make_unique<AnimationDocument>(settings(), 1);
        QList<Stroke> list;
        for (float w : {BrushSettings::kMinWidth, 1.f, BrushSettings::kMaxUiWidth, 500.f, 501.f, BrushSettings::kMaxWidth}) {
            Stroke s = makeStroke(*doc, int(w * 3));
            s.brush.width = w;
            list.append(s);
        }
        doc->setCel(doc->frameAt(0).id(), doc->layerAt(1).id, CelContent::create(doc->allocateContentId(), list));
        QTemporaryDir dir;
        const QString path = dir.filePath("larguras.flippad.json");
        QString error;
        QVERIFY2(ProjectSerializer::save(*doc, path, &error), qPrintable(error));
        const LoadResult loaded = ProjectSerializer::load(path);
        QVERIFY2(loaded.ok(), qPrintable(loaded.error));
        const CelPtr back = loaded.document->frameAt(0).cel(loaded.document->layerAt(1).id);
        QVERIFY(back);
        QCOMPARE(back->strokes(), list);
    }

    void savingRefusesWhatWouldNotReopenAndKeepsThePreviousFile()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("p.flippad.json");
        auto good = std::make_unique<AnimationDocument>(settings(), 1);
        QString error;
        QVERIFY(ProjectSerializer::save(*good, path, &error));
        const QByteArray before = [&] { QFile f(path); f.open(QIODevice::ReadOnly); return f.readAll(); }();

        auto bad = std::make_unique<AnimationDocument>(settings(), 1);
        Stroke s = makeStroke(*bad, 1);
        s.brush.width = 5000.f; // além do que o arquivo aceita
        bad->setCel(bad->frameAt(0).id(), bad->layerAt(1).id, CelContent::create(bad->allocateContentId(), {s}));
        QVERIFY(!ProjectSerializer::save(*bad, path, &error));
        QVERIFY2(error.contains("largura"), qPrintable(error));
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), before); // o arquivo anterior continua exatamente como estava
        QVERIFY(ProjectSerializer::load(path).ok());

        auto nan = std::make_unique<AnimationDocument>(settings(), 1);
        Stroke t = makeStroke(*nan, 2);
        t.brush.width = std::numeric_limits<float>::quiet_NaN();
        nan->setCel(nan->frameAt(0).id(), nan->layerAt(1).id, CelContent::create(nan->allocateContentId(), {t}));
        QVERIFY(!ProjectSerializer::save(*nan, path, &error));
    }

    void savingReplacesAnExistingFileAtomically()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("p.flippad"));
        AnimationDocument first(settings(), 2);
        QVERIFY(ProjectSerializer::save(first, path));
        AnimationDocument second(settings(), 7);
        QVERIFY(ProjectSerializer::save(second, path));
        const LoadResult loaded = ProjectSerializer::load(path);
        QVERIFY(loaded.ok());
        QCOMPARE(loaded.document->frameCount(), 7);
        // só o arquivo e a cópia de segurança: nenhum temporário sobrando
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files).size(), 2);
        QVERIFY(QFileInfo::exists(ProjectSerializer::backupPath(path)));
    }

    // ---------------------------------------------------- escrita por fluxo, cópia de segurança e recuperação
    static std::unique_ptr<AnimationDocument> variedDocument()
    {
        auto doc = std::make_unique<AnimationDocument>(settings(), 5);
        Layer extra;
        extra.id = doc->allocateLayerId();
        extra.name = QStringLiteral("Aspas \" barra \\ nova\nlinha\ttab \u270F\uFE0F \u0001 fim");
        extra.opacity = 0.35;
        extra.locked = true;
        extra.visible = false;
        doc->insertLayer(doc->layerCount(), extra);
        const CelPtr shared = CelContent::create(doc->allocateContentId(),
                                                 {makeStroke(*doc, 1), makeStroke(*doc, 2, ToolType::Eraser)});
        doc->setCel(doc->frameAt(0).id(), doc->layerAt(1).id, shared);
        doc->setCel(doc->frameAt(3).id(), doc->layerAt(1).id, shared); // conteúdo compartilhado entre quadros
        doc->setCel(doc->frameAt(1).id(), extra.id, CelContent::create(doc->allocateContentId(), {makeStroke(*doc, 3)}));
        doc->setCurrentIndex(2);
        return doc;
    }

    void theStreamingWriterWritesTheSameDocumentAsTheJsonTree()
    {
        const auto doc = variedDocument();
        const ProjectSnapshot snap = ProjectSerializer::snapshot(*doc);
        QBuffer buffer;
        QVERIFY(buffer.open(QIODevice::WriteOnly));
        QVERIFY(ProjectSerializer::writeJson(snap, &buffer)); // o JSON que vai dentro do recipiente
        QJsonParseError parseError;
        const QJsonDocument streamed = QJsonDocument::fromJson(buffer.data(), &parseError);
        QCOMPARE(parseError.error, QJsonParseError::NoError);
        QVERIFY(streamed == ProjectSerializer::toJson(snap)); // mesmo conteúdo, número a número
        const LoadResult back = ProjectSerializer::fromJson(streamed);
        QVERIFY2(back.ok(), qPrintable(back.error));
        const int last = doc->layerCount() - 1;
        QCOMPARE(back.document->layerAt(last).name, doc->layerAt(last).name); // aspas, barras, quebra de linha, emoji
        QCOMPARE(back.document->layerAt(last).opacity, doc->layerAt(last).opacity);
        QCOMPARE(back.document->currentIndex(), 2);
    }

    void aSnapshotIsIndependentOfLaterEdits()
    {
        auto doc = variedDocument();
        const ProjectSnapshot snap = ProjectSerializer::snapshot(*doc);
        doc->setCel(doc->frameAt(4).id(), doc->layerAt(1).id, CelContent::create(doc->allocateContentId(), {makeStroke(*doc, 9)}));
        doc->setCel(doc->frameAt(0).id(), doc->layerAt(1).id, nullptr);
        QTemporaryDir dir;
        const QString path = dir.filePath("p.flippad.json");
        QVERIFY(ProjectSerializer::save(snap, path)); // grava o estado de quando a foto foi tirada
        const LoadResult back = ProjectSerializer::load(path);
        QVERIFY(back.ok());
        QVERIFY(!back.document->frameAt(4).cel(back.document->layerAt(1).id)); // a edição posterior não está no arquivo
        QVERIFY(back.document->frameAt(0).cel(back.document->layerAt(1).id));
    }

    void savingKeepsThePreviousVersionAsABackup()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("p.flippad.json");
        const QString bak = ProjectSerializer::backupPath(path);
        AnimationDocument first(settings(), 2);
        QVERIFY(ProjectSerializer::save(first, path));
        QVERIFY(!QFileInfo::exists(bak)); // na 1ª gravação não há o que guardar
        AnimationDocument second(settings(), 7);
        QVERIFY(ProjectSerializer::save(second, path));
        QVERIFY(QFileInfo::exists(bak));
        QCOMPARE(ProjectSerializer::parseFile(bak).scene.frames.size(), 2); // a cópia é a versão anterior
        QCOMPARE(ProjectSerializer::load(path).document->frameCount(), 7);
        QVERIFY(!ProjectSerializer::load(path).usedBackup);
    }

    void aDamagedMainFileOpensTheBackupInstead()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("p.flippad.json");
        AnimationDocument first(settings(), 2), second(settings(), 7);
        QVERIFY(ProjectSerializer::save(first, path));
        QVERIFY(ProjectSerializer::save(second, path));
        {
            QFile f(path);
            QVERIFY(f.open(QIODevice::ReadWrite));
            QVERIFY(f.resize(f.size() / 2)); // arquivo cortado ao meio (disco cheio, queda de energia...)
        }
        const LoadResult r = ProjectSerializer::load(path);
        QVERIFY2(r.ok(), qPrintable(r.error));
        QVERIFY(r.usedBackup);
        QVERIFY(!r.primaryError.isEmpty());
        QCOMPARE(r.document->frameCount(), 2); // a versão anterior, íntegra
        QVERIFY(ProjectSerializer::parseFileWithRecovery(path).usedBackup);
    }

    void whenBothFilesAreDamagedTheErrorSaysSo()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("p.flippad.json");
        AnimationDocument first(settings(), 2), second(settings(), 3);
        QVERIFY(ProjectSerializer::save(first, path));
        QVERIFY(ProjectSerializer::save(second, path));
        for (const QString& p : {path, ProjectSerializer::backupPath(path)}) {
            QFile f(p);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write("{ \"format\": ");
        }
        const LoadResult r = ProjectSerializer::load(path);
        QVERIFY(!r.ok());
        QVERIFY2(r.error.contains("cópia de segurança"), qPrintable(r.error));
    }

    void aMissingMainFileIsNotSilentlyReplacedByTheBackup()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("p.flippad.json");
        AnimationDocument first(settings(), 2), second(settings(), 3);
        QVERIFY(ProjectSerializer::save(first, path));
        QVERIFY(ProjectSerializer::save(second, path));
        QVERIFY(QFile::remove(path)); // sumiu (não está corrompido): não se abre outra coisa em silêncio
        const LoadResult r = ProjectSerializer::load(path);
        QVERIFY(!r.ok());
        QVERIFY(!r.usedBackup);
    }

    void aTruncatedMainFileNeverOverwritesAGoodBackup()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("p.flippad.json");
        AnimationDocument first(settings(), 2), second(settings(), 3), third(settings(), 9);
        QVERIFY(ProjectSerializer::save(first, path));
        QVERIFY(ProjectSerializer::save(second, path)); // .bak = 2 quadros
        {
            QFile f(path);
            QVERIFY(f.open(QIODevice::ReadWrite));
            QVERIFY(f.resize(f.size() / 3)); // principal visivelmente truncado
        }
        QVERIFY(ProjectSerializer::save(third, path)); // não pode copiar o truncado por cima da cópia boa
        QCOMPARE(ProjectSerializer::load(path).document->frameCount(), 9);
        QCOMPARE(ProjectSerializer::parseFile(ProjectSerializer::backupPath(path)).scene.frames.size(), 2);
    }

    void unreadableInputsAreReportedNotCrashed()
    {
        QTemporaryDir dir;
        const QString empty = dir.filePath("vazio.flippad.json");
        { QFile f(empty); QVERIFY(f.open(QIODevice::WriteOnly)); } // arquivo de 0 bytes
        QVERIFY(!ProjectSerializer::load(empty).ok());
        QVERIFY(!ProjectSerializer::load(dir.path()).ok());                    // uma pasta no lugar do arquivo
        QVERIFY(!ProjectSerializer::load(dir.filePath("nao-existe")).ok());    // não existe
        const QString junk = dir.filePath("lixo.flippad.json");
        { QFile f(junk); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(QByteArray(5000, '\xFF')); }
        QVERIFY(!ProjectSerializer::load(junk).ok());                           // bytes inválidos
    }

    void randomlyCorruptedFilesNeverCrashTheReader()
    {
        const auto doc = variedDocument();
        QBuffer buffer;
        QVERIFY(buffer.open(QIODevice::WriteOnly));
        QVERIFY(ProjectSerializer::write(ProjectSerializer::snapshot(*doc), &buffer));
        const QByteArray good = buffer.data();
        QRandomGenerator rng(2024);
        int rejected = 0, accepted = 0;
        for (int i = 0; i < 600; ++i) {
            QByteArray bad = good;
            switch (i % 5) {
            case 0: bad.truncate(int(rng.bounded(quint32(bad.size())))); break;
            case 1:
                for (int k = 0; k < 1 + int(rng.bounded(8u)); ++k)
                    bad[int(rng.bounded(quint32(bad.size())))] = char(rng.bounded(256u));
                break;
            case 2: bad.remove(int(rng.bounded(quint32(bad.size()))), 1 + int(rng.bounded(40u))); break;
            case 3: bad.insert(int(rng.bounded(quint32(bad.size()))), QByteArray(1 + int(rng.bounded(40u)), char(rng.bounded(256u)))); break;
            default: {
                const int at = int(rng.bounded(quint32(bad.size())));
                bad.replace(at, qMin(20, int(bad.size()) - at), "99999999999999999999999");
            } break;
            }
            QJsonParseError parseError;
            const QJsonDocument json = QJsonDocument::fromJson(bad, &parseError);
            if (parseError.error != QJsonParseError::NoError) {
                ++rejected;
                continue;
            }
            const LoadResult r = ProjectSerializer::fromJson(json); // nunca derruba o programa
            if (r.ok()) {
                ++accepted;
            } else {
                QVERIFY(!r.error.isEmpty());
                ++rejected;
            }
        }
        QVERIFY(rejected > 300);
        qInfo() << "arquivos adulterados: rejeitados" << rejected << "| aceitos (adulteração inofensiva)" << accepted;
    }

    void savingToAnInvalidLocationFailsWithAMessage()
    {
        QTemporaryDir dir;
        AnimationDocument doc(settings(), 1);
        QString error;
        QVERIFY(!ProjectSerializer::save(doc, dir.filePath(QStringLiteral("nao/existe/p.flippad")), &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!ProjectSerializer::save(doc, dir.path(), &error)); // um diretório não é um arquivo
    }

    void loadingMissingOrUnreadableFilesFailsCleanly()
    {
        QTemporaryDir dir;
        LoadResult r = ProjectSerializer::load(dir.filePath(QStringLiteral("nao-existe.flippad")));
        QVERIFY(!r.ok());
        QVERIFY(!r.error.isEmpty());
        r = ProjectSerializer::load(dir.path()); // diretório
        QVERIFY(!r.ok());

        QFile empty(dir.filePath(QStringLiteral("vazio.flippad")));
        QVERIFY(empty.open(QIODevice::WriteOnly));
        empty.close();
        r = ProjectSerializer::load(empty.fileName());
        QVERIFY(!r.ok());
        QVERIFY(r.error.contains(QStringLiteral("inválido")));
    }

    void rootThatIsNotAnObjectIsRejected()
    {
        QVERIFY(!ProjectSerializer::fromJson(QJsonDocument(QJsonArray{1, 2, 3})).ok());
        QVERIFY(!ProjectSerializer::fromJson(QJsonDocument()).ok());
    }

    void futureVersionsAreRejectedExplicitly()
    {
        const auto doc = richDocument();
        QJsonObject root = ProjectSerializer::toJson(*doc).object();
        root["version"] = ProjectSerializer::kNewestFormatVersion + 1;
        const LoadResult r = ProjectSerializer::fromJson(QJsonDocument(root));
        QVERIFY(!r.ok());
        QVERIFY2(r.error.contains(QStringLiteral("mais nova")), qPrintable(r.error));
    }

    void unknownExtraFieldsAreTolerated()
    {
        const auto doc = richDocument();
        QJsonObject root = ProjectSerializer::toJson(*doc).object();
        root["campoNovo"] = QStringLiteral("ignorado");
        editLayer(root, 0, [](QJsonObject& o) { o["extra"] = 1; });
        editStroke(root, [](QJsonObject& o) { o["extra"] = QJsonArray{1, 2}; });
        const LoadResult r = ProjectSerializer::fromJson(QJsonDocument(root));
        QVERIFY2(r.ok(), qPrintable(r.error));
        compareDocuments(*doc, *r.document);
    }

    void everyKindOfBrokenFileIsRejectedWithAMessage()
    {
        const auto doc = richDocument();
        const QJsonObject good = ProjectSerializer::toJson(*doc).object();
        QVERIFY(ProjectSerializer::fromJson(QJsonDocument(good)).ok());

        struct Case {
            const char* name;
            Edit edit;
        };
        const QString nan = pointsWith({std::numeric_limits<float>::quiet_NaN(), 0, 1, 0, 0});
        const QList<Case> cases = {
            {"format errado", [](QJsonObject& r) { r["format"] = QStringLiteral("outro"); }},
            {"sem version", [](QJsonObject& r) { r.remove("version"); }},
            {"version 0", [](QJsonObject& r) { r["version"] = 0; }},
            {"version negativa", [](QJsonObject& r) { r["version"] = -3; }},
            {"version fracionária", [](QJsonObject& r) { r["version"] = 1.5; }},
            {"version textual", [](QJsonObject& r) { r["version"] = QStringLiteral("1"); }},
            {"sem settings", [](QJsonObject& r) { r.remove("settings"); }},
            {"canvasWidth 0", [](QJsonObject& r) { QJsonObject s = r["settings"].toObject(); s["canvasWidth"] = 0; r["settings"] = s; }},
            {"canvasWidth enorme", [](QJsonObject& r) { QJsonObject s = r["settings"].toObject(); s["canvasWidth"] = 100000; r["settings"] = s; }},
            {"canvasHeight textual", [](QJsonObject& r) { QJsonObject s = r["settings"].toObject(); s["canvasHeight"] = QStringLiteral("x"); r["settings"] = s; }},
            {"fps 0", [](QJsonObject& r) { QJsonObject s = r["settings"].toObject(); s["framesPerSecond"] = 0; r["settings"] = s; }},
            {"fps 1000", [](QJsonObject& r) { QJsonObject s = r["settings"].toObject(); s["framesPerSecond"] = 1000; r["settings"] = s; }},
            {"sem scenes", [](QJsonObject& r) { r.remove("scenes"); }},
            {"scenes vazia", [](QJsonObject& r) { r["scenes"] = QJsonArray(); }},
            {"duas cenas", [](QJsonObject& r) { QJsonArray a = r["scenes"].toArray(); a.append(a.at(0)); r["scenes"] = a; }},
            {"cena sem layers", [](QJsonObject& r) { editScene(r, [](QJsonObject& s) { s["layers"] = QJsonArray(); }); }},
            {"layers não é lista", [](QJsonObject& r) { editScene(r, [](QJsonObject& s) { s["layers"] = 5; }); }},
            {"camadas demais", [](QJsonObject& r) { editScene(r, [](QJsonObject& s) { QJsonArray a; for (int i = 1; i <= 129; ++i) { QJsonObject l = s["layers"].toArray().at(0).toObject(); l["id"] = i; a.append(l); } s["layers"] = a; }); }},
            {"camada id 0", [](QJsonObject& r) { editLayer(r, 0, [](QJsonObject& o) { o["id"] = 0; }); }},
            {"camada id negativo", [](QJsonObject& r) { editLayer(r, 0, [](QJsonObject& o) { o["id"] = -4; }); }},
            {"camada id fracionário", [](QJsonObject& r) { editLayer(r, 0, [](QJsonObject& o) { o["id"] = 1.5; }); }},
            {"camada id repetido", [](QJsonObject& r) { const auto id = r["scenes"].toArray().at(0).toObject()["layers"].toArray().at(1).toObject()["id"]; editLayer(r, 0, [&](QJsonObject& o) { o["id"] = id; }); }},
            {"camada tipo desconhecido", [](QJsonObject& r) { editLayer(r, 0, [](QJsonObject& o) { o["kind"] = QStringLiteral("magica"); }); }},
            {"camada opacidade 2", [](QJsonObject& r) { editLayer(r, 0, [](QJsonObject& o) { o["opacity"] = 2.0; }); }},
            {"camada opacidade negativa", [](QJsonObject& r) { editLayer(r, 0, [](QJsonObject& o) { o["opacity"] = -0.1; }); }},
            {"camada opacidade textual", [](QJsonObject& r) { editLayer(r, 0, [](QJsonObject& o) { o["opacity"] = QStringLiteral("alta"); }); }},
            {"camada visible textual", [](QJsonObject& r) { editLayer(r, 0, [](QJsonObject& o) { o["visible"] = QStringLiteral("sim"); }); }},
            {"camada nome longo", [](QJsonObject& r) { editLayer(r, 0, [](QJsonObject& o) { o["name"] = QString(500, QLatin1Char('x')); }); }},
            {"camada nome não textual", [](QJsonObject& r) { editLayer(r, 0, [](QJsonObject& o) { o["name"] = 12; }); }},
            {"frames vazio", [](QJsonObject& r) { editScene(r, [](QJsonObject& s) { s["frames"] = QJsonArray(); }); }},
            {"quadro id 0", [](QJsonObject& r) { editFrame(r, 0, [](QJsonObject& o) { o["id"] = 0; }); }},
            {"quadro id repetido", [](QJsonObject& r) { const auto id = r["scenes"].toArray().at(0).toObject()["frames"].toArray().at(1).toObject()["id"]; editFrame(r, 0, [&](QJsonObject& o) { o["id"] = id; }); }},
            {"quadro hold 0", [](QJsonObject& r) { editFrame(r, 0, [](QJsonObject& o) { o["hold"] = 0; }); }},
            {"quadro hold 1001", [](QJsonObject& r) { editFrame(r, 0, [](QJsonObject& o) { o["hold"] = 1001; }); }},
            {"célula de camada inexistente", [](QJsonObject& r) { editFrame(r, 1, [](QJsonObject& o) { QJsonArray c = o["cels"].toArray(); QJsonObject x = c.at(0).toObject(); x["layer"] = 424242; c.replace(0, x); o["cels"] = c; }); }},
            {"célula de conteúdo inexistente", [](QJsonObject& r) { editFrame(r, 1, [](QJsonObject& o) { QJsonArray c = o["cels"].toArray(); QJsonObject x = c.at(0).toObject(); x["content"] = 424242; c.replace(0, x); o["cels"] = c; }); }},
            {"camada repetida no quadro", [](QJsonObject& r) { editFrame(r, 1, [](QJsonObject& o) { QJsonArray c = o["cels"].toArray(); c.append(c.at(0)); o["cels"] = c; }); }},
            {"sem contents", [](QJsonObject& r) { r.remove("contents"); }},
            {"conteúdo id repetido", [](QJsonObject& r) { const auto id = r["contents"].toArray().at(1).toObject()["id"]; editContent(r, 0, [&](QJsonObject& o) { o["id"] = id; }); }},
            {"conteúdo id 0", [](QJsonObject& r) { editContent(r, 0, [](QJsonObject& o) { o["id"] = 0; }); }},
            {"strokes não é lista", [](QJsonObject& r) { editContent(r, 0, [](QJsonObject& o) { o["strokes"] = QStringLiteral("x"); }); }},
            {"traço ferramenta desconhecida", [](QJsonObject& r) { editStroke(r, [](QJsonObject& o) { o["tool"] = QStringLiteral("laser"); }); }},
            {"traço cor inválida", [](QJsonObject& r) { editStroke(r, [](QJsonObject& o) { o["color"] = QStringLiteral("azulzinho"); }); }},
            {"traço largura 0", [](QJsonObject& r) { editStroke(r, [](QJsonObject& o) { o["width"] = 0; }); }},
            {"traço largura enorme", [](QJsonObject& r) { editStroke(r, [](QJsonObject& o) { o["width"] = 1e9; }); }},
            {"traço count negativo", [](QJsonObject& r) { editStroke(r, [](QJsonObject& o) { o["count"] = -1; }); }},
            {"traço count absurdo", [](QJsonObject& r) { editStroke(r, [](QJsonObject& o) { o["count"] = 2000000000; }); }},
            {"traço count não confere", [](QJsonObject& r) { editStroke(r, [](QJsonObject& o) { o["count"] = o["count"].toInt() + 1; }); }},
            {"pontos base64 inválido", [](QJsonObject& r) { editStroke(r, [](QJsonObject& o) { o["points"] = QStringLiteral("***não é base64***"); }); }},
            {"ponto com NaN", [nan](QJsonObject& r) { editStroke(r, [&](QJsonObject& o) { o["count"] = 1; o["points"] = nan; }); }},
            {"ponto com pressão 5", [](QJsonObject& r) { editStroke(r, [](QJsonObject& o) { o["count"] = 1; o["points"] = pointsWith({1, 1, 5.f, 0, 0}); }); }},
            {"ponto com coordenada absurda", [](QJsonObject& r) { editStroke(r, [](QJsonObject& o) { o["count"] = 1; o["points"] = pointsWith({1e9f, 1, 1, 0, 0}); }); }},
            {"currentFrame negativo", [](QJsonObject& r) { editScene(r, [](QJsonObject& s) { s["currentFrame"] = -2; }); }},
        };

        for (const Case& c : cases) {
            QJsonObject broken = good;
            c.edit(broken);
            const LoadResult r = ProjectSerializer::fromJson(QJsonDocument(broken));
            QVERIFY2(!r.ok(), c.name);
            QVERIFY2(!r.error.isEmpty(), c.name);
        }
        qInfo() << cases.size() << "variações de arquivo inválido rejeitadas com mensagem";
    }

    void aSelectionOutsideTheDocumentIsClampedNotFatal()
    {
        const auto doc = richDocument();
        QJsonObject root = ProjectSerializer::toJson(*doc).object();
        editScene(root, [](QJsonObject& s) { s["currentFrame"] = 9999; s["currentLayer"] = 777777; });
        const LoadResult r = ProjectSerializer::fromJson(QJsonDocument(root));
        QVERIFY2(r.ok(), qPrintable(r.error));
        QCOMPARE(r.document->currentIndex(), r.document->frameCount() - 1);
        QCOMPARE(r.document->currentLayerIndex(), r.document->layerCount() - 1);
    }

    // Corrompe um arquivo válido de todas as formas (truncar, trocar bytes, lixo, aninhamento
    // profundo): nada pode derrubar o programa; o resultado é um erro ou um documento válido.
    void corruptedFilesNeverCrash()
    {
        const auto doc = richDocument();
        const QByteArray valid = ProjectSerializer::toJson(*doc).toJson(QJsonDocument::Compact);
        QRandomGenerator rng(2026);
        int rejected = 0, accepted = 0;
        const auto probe = [&](const QByteArray& bytes) {
            QJsonParseError pe;
            const QJsonDocument json = QJsonDocument::fromJson(bytes, &pe);
            if (pe.error != QJsonParseError::NoError) {
                ++rejected;
                return;
            }
            const LoadResult r = ProjectSerializer::fromJson(json);
            if (r.ok()) {
                ++accepted;
                QVERIFY(r.document->frameCount() >= 1 && r.document->layerCount() >= 1);
            } else {
                ++rejected;
                QVERIFY(!r.error.isEmpty());
            }
        };
        for (int i = 0; i < 150; ++i)
            probe(valid.left(rng.bounded(int(valid.size())))); // truncado
        for (int i = 0; i < 150; ++i) {                        // bytes trocados
            QByteArray b = valid;
            for (int k = 0; k < 1 + rng.bounded(8); ++k)
                b[rng.bounded(int(b.size()))] = char(rng.bounded(256));
            probe(b);
        }
        QByteArray garbage(4096, '\0');
        for (char& c : garbage)
            c = char(rng.bounded(256));
        probe(garbage);
        probe(QByteArray(5000, '[') + QByteArray(5000, ']')); // aninhamento profundo
        probe(QByteArray("{\"format\":\"flippad-project\",\"version\":1,\"settings\":{},\"scenes\":[],\"contents\":[]}"));
        QVERIFY(rejected > 250);
        qInfo() << "arquivos corrompidos: rejeitados" << rejected << "| aceitos (ainda válidos)" << accepted;
    }
};

QTEST_MAIN(TstPersistence)
#include "tst_persistence.moc"
