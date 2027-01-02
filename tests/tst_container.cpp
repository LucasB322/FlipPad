// Mega Update — formato v6: o recipiente binário (JSON + mídia em bytes), os ativos de mídia, o áudio em faixas e
// clipes, as camadas de mídia, a migração do v5 (com o original preservado) e a recusa de arquivos estragados ou hostis.
#include <QBuffer>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include "AudioFixtures.h"
#include "media/AudioCodec.h"
#include "persistence/ProjectContainer.h"
#include "persistence/ProjectSerializer.h"

using namespace flippad;

namespace {

QByteArray readAll(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

void writeAll(const QString& path, const QByteArray& data)
{
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(data);
}

QByteArray tone(int rate, double seconds, int channels = 1)
{
    media::PcmAudio p;
    p.sampleRate = rate;
    p.channels = channels;
    for (qint64 i = 0; i < qint64(rate * seconds) * channels; ++i)
        p.samples.push_back(qint16((i * 97) % 20000 - 10000));
    return media::encodeWav(p);
}

MediaAsset audioAsset(const QByteArray& wav, const QString& name)
{
    QString error;
    const auto pcm = media::decodeWav(wav, MediaAsset::kMaxDurationUs, &error);
    MediaAsset a;
    a.id = mediaAssetId(wav);
    a.kind = MediaKind::Audio;
    a.name = name;
    a.format = QStringLiteral("wav");
    a.data = wav;
    a.durationUs = pcm->durationUs();
    a.peaks = media::computePeaks(*pcm, MediaAsset::kPeakIntervalUs);
    return a;
}

MediaAsset imageAsset()
{
    QImage img(40, 30, QImage::Format_ARGB32);
    img.fill(QColor(200, 40, 40, 180));
    QByteArray png;
    QBuffer b(&png);
    b.open(QIODevice::WriteOnly);
    img.save(&b, "PNG");
    MediaAsset a;
    a.id = mediaAssetId(png);
    a.kind = MediaKind::Image;
    a.name = QStringLiteral("selo");
    a.format = QStringLiteral("png");
    a.data = png;
    a.width = 40;
    a.height = 30;
    return a;
}

// Projeto com tudo do v6: dois sons (um usado em dois clipes), três faixas, keyframes com as três curvas, fades, grupo,
// faixa muda/solo/bloqueada/oculta com grupo de faixas, uma camada de imagem e um ativo SEM uso (não vai para o arquivo).
std::unique_ptr<AnimationDocument> mediaProject()
{
    AnimationSettings s;
    s.canvasWidth = 160;
    s.canvasHeight = 90;
    s.framesPerSecond = 12;
    auto doc = std::make_unique<AnimationDocument>(s, 6);
    const MediaAsset voz = audioAsset(tone(8000, 1.0), QStringLiteral("voz"));
    const MediaAsset musica = audioAsset(tone(22050, 2.0, 2), QStringLiteral("música"));
    const MediaAsset sobra = audioAsset(tone(8000, 0.5), QStringLiteral("sobra"));
    doc->addAsset(voz);
    doc->addAsset(musica);
    doc->addAsset(sobra);
    const MediaAsset img = imageAsset();
    doc->addAsset(img);
    AudioArrangement arr;
    AudioLane a;
    a.id = 10;
    a.name = QStringLiteral("Falas");
    a.volume = 1.5f;
    AudioLane b;
    b.id = 11;
    b.name = QStringLiteral("Música \"ambiente\"");
    b.muted = true;
    b.group = QStringLiteral("trilha");
    AudioLane c;
    c.id = 12;
    c.name = QStringLiteral("Efeitos");
    c.solo = true;
    c.locked = true;
    c.visible = false;
    c.group = QStringLiteral("trilha");
    arr.lanes << a << b << c;
    AudioClip v1;
    v1.id = 20;
    v1.laneId = 10;
    v1.assetId = voz.id;
    v1.name = QStringLiteral("olá");
    v1.startFrame = 1;
    v1.offsetUs = 12'345;
    v1.trimStartUs = 100'000;
    v1.trimEndUs = 900'000;
    v1.gain = 1.25f;
    v1.fadeInUs = 50'000;
    v1.fadeOutUs = 120'000;
    v1.keys = {{0, 0.2f, VolumeCurve::Smooth}, {300'000, 1.f, VolumeCurve::Hold}, {500'000, 0.6f, VolumeCurve::Linear},
               {800'000, 0.f, VolumeCurve::Linear}};
    v1.groupId = 30;
    AudioClip v2 = v1; // o mesmo som de novo: um ativo só no arquivo
    v2.id = 21;
    v2.name.clear();
    v2.startFrame = 4;
    v2.offsetUs = -40'000;
    v2.keys.clear();
    AudioClip m;
    m.id = 22;
    m.laneId = 11;
    m.assetId = musica.id;
    m.trimEndUs = musica.durationUs;
    arr.clips << v1 << v2 << m;
    doc->setAudio(arr);
    // camada de imagem por cima do desenho
    Layer l;
    l.id = doc->allocateLayerId();
    l.name = QStringLiteral("Selo");
    l.content = LayerContent::Image;
    l.media.assetId = img.id;
    l.media.startFrame = 2;
    l.media.frameCount = 3;
    l.media.x = 80.5;
    l.media.y = 40.25;
    l.media.scaleX = 1.5;
    l.media.scaleY = 0.75;
    l.media.flipH = true;
    l.media.rotation = -12.5;
    l.media.crop = QRectF(0.1, 0.2, 0.7, 0.5);
    l.opacity = 0.8f;
    doc->insertLayer(doc->layerCount(), l);
    return doc;
}

QJsonObject sceneOf(const QJsonObject& root)
{
    return root["scenes"].toArray()[0].toObject();
}

QJsonObject withScene(QJsonObject root, const std::function<void(QJsonObject&)>& edit)
{
    QJsonArray scenes = root["scenes"].toArray();
    QJsonObject scene = scenes[0].toObject();
    edit(scene);
    scenes[0] = scene;
    root["scenes"] = scenes;
    return root;
}

QJsonObject editArrayItem(QJsonObject scene, const char* key, int index, const std::function<void(QJsonObject&)>& edit)
{
    QJsonArray list = scene[QLatin1String(key)].toArray();
    if (index < 0 || index >= list.size())
        qFatal("editArrayItem: índice %d fora de %s", index, key);
    QJsonObject item = list[index].toObject();
    edit(item);
    list[index] = item;
    scene[QLatin1String(key)] = list;
    return scene;
}

} // namespace

class TstContainer : public QObject {
    Q_OBJECT
private slots:
    // ------------------------------------------------------------------------------------- o recipiente em si
    void theContainerKeepsTheJsonAndTheBlobsByteForByte()
    {
        QBuffer buffer;
        QVERIFY(buffer.open(QIODevice::ReadWrite));
        const QByteArray json = R"({"a": "ç", "b": [1, 2, 3]})";
        const QByteArray one = QByteArray(70000, 'x') + QByteArray("\0\x01\xFF", 3);
        const QByteArray two = QByteArray(); // um blob vazio também é um blob
        container::Writer w(&buffer);
        QVERIFY(w.begin());
        QVERIFY(w.beginChunk("JSON"));
        QCOMPARE(buffer.write(json), qint64(json.size()));
        QVERIFY(w.endChunk());
        QVERIFY(w.blob(mediaAssetId(one), one));
        QVERIFY(w.blob(mediaAssetId(two), two));
        QVERIFY(w.finish());
        QVERIFY(container::isContainer(buffer.data().left(8)));
        QVERIFY(!container::isContainer(QByteArray("{\"format\"")));
        buffer.seek(0);
        const container::Contents c = container::read(&buffer, 1 << 24);
        QVERIFY2(c.ok(), qPrintable(c.error));
        QCOMPARE(c.json, json);
        QCOMPARE(c.blobs.size(), 2);
        QCOMPARE(c.blobs.value(mediaAssetId(one)), one);
        QCOMPARE(c.blobs.value(mediaAssetId(two)), two);
    }

    void truncatedOrDamagedContainersAreRefused()
    {
        QBuffer buffer;
        QVERIFY(buffer.open(QIODevice::ReadWrite));
        const QByteArray blob(5000, 'm');
        container::Writer w(&buffer);
        QVERIFY(w.begin() && w.beginChunk("JSON"));
        buffer.write("{\"x\":1}");
        QVERIFY(w.endChunk() && w.blob(mediaAssetId(blob), blob) && w.finish());
        const QByteArray good = buffer.data();
        const auto readBytes = [](const QByteArray& bytes, qint64 max = 1 << 24) {
            QBuffer b;
            b.setData(bytes);
            b.open(QIODevice::ReadOnly);
            return container::read(&b, max);
        };
        QVERIFY(readBytes(good).ok());
        // cortado em qualquer ponto: recusado (o bloco final é obrigatório)
        for (int cut = 0; cut < good.size(); cut += (cut < 64 ? 1 : 97))
            QVERIFY2(!readBytes(good.left(cut)).ok(), qPrintable(QString::number(cut)));
        // um byte trocado dentro do som: o SHA-1 não confere
        QByteArray flipped = good;
        flipped[good.indexOf(blob) + 100] = 'n';
        QVERIFY(readBytes(flipped).error.contains(QStringLiteral("não confere")) || !readBytes(flipped).ok());
        // assinatura errada; bloco com tamanho além do arquivo; tamanho absurdo; total acima do limite
        QByteArray magic = good;
        magic[6] = 'X';
        QVERIFY(!readBytes(magic).ok());
        QByteArray huge = good;
        for (int i = 0; i < 8; ++i)
            huge[8 + 4 + i] = char(0xFF); // tamanho do bloco JSON = 2^64 - 1
        QVERIFY(!readBytes(huge).ok());
        QVERIFY(!readBytes(good, 1000).ok()); // o leitor recebe um teto (o salvo tem ~5 KB)
        // JSON que não é o primeiro bloco, ou repetido
        QByteArray noJson(container::kMagic, 8);
        noJson += QByteArray("END!", 4) + QByteArray(8, '\0');
        QVERIFY(!readBytes(noJson).ok());
        QByteArray twice = good.left(8 + 12 + 7) + good.mid(8, 12 + 7) + good.mid(8 + 12 + 7);
        QVERIFY(!readBytes(twice).ok());
        // etiqueta desconhecida no meio: pulada (bloco opcional de uma versão futura)
        QByteArray extra = good.left(8 + 12 + 7);
        extra += QByteArray("XTRA", 4);
        const quint64 n = 3;
        for (int i = 0; i < 8; ++i)
            extra += char((n >> (8 * i)) & 0xFF);
        extra += "abc";
        extra += good.mid(8 + 12 + 7);
        const container::Contents withExtra = readBytes(extra);
        QVERIFY2(withExtra.ok(), qPrintable(withExtra.error));
        QCOMPARE(withExtra.blobs.value(mediaAssetId(blob)), blob);
    }

    // ------------------------------------------------------------------------------------- projetos v6
    void aProjectWithMediaSurvivesSavingAndReopening()
    {
        const auto doc = mediaProject();
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("midia.flipad"));
        QString error;
        QVERIFY2(ProjectSerializer::save(*doc, path, &error), qPrintable(error));
        const LoadResult back = ProjectSerializer::load(path);
        QVERIFY2(back.ok(), qPrintable(back.error));
        const AnimationDocument& d = *back.document;
        QCOMPARE(d.audio(), doc->audio());
        // só os ativos em uso vão para o arquivo; cada um uma vez (o som da voz está em dois clipes)
        QCOMPARE(d.assets().size(), 3);
        for (const MediaAsset& a : d.assets())
            QCOMPARE(a, *doc->asset(a.id));
        QVERIFY(!d.asset(mediaAssetId(tone(8000, 0.5))));
        const Layer& img = d.layerAt(d.layerCount() - 1);
        QCOMPARE(img.content, LayerContent::Image);
        QCOMPARE(img.media, doc->layerAt(doc->layerCount() - 1).media);
        QCOMPARE(img.opacity, 0.8f);
        // o arquivo: o JSON em texto, a mídia em bytes depois dele (sem base64), cada ativo uma vez
        const QByteArray file = readAll(path);
        QVERIFY(container::isContainer(file.left(8)));
        const QByteArray voz = tone(8000, 1.0);
        QCOMPARE(file.count(voz), qsizetype(1));
        const QJsonObject json = QJsonDocument::fromJson(container::jsonOfFile(path)).object();
        QCOMPARE(json["version"].toInt(), 6);
        for (const QJsonValue& v : sceneOf(json)["assets"].toArray()) {
            QVERIFY(!v.toObject().contains("data"));
            QCOMPARE(v.toObject()["blob"].toString(), v.toObject()["id"].toString());
        }
        // e o JSON autossuficiente (toJson, com a mídia em base64) lê igual
        const LoadResult fromTree = ProjectSerializer::fromJson(ProjectSerializer::toJson(*doc));
        QVERIFY2(fromTree.ok(), qPrintable(fromTree.error));
        QCOMPARE(fromTree.document->audio(), doc->audio());
        // os ids continuam depois dos lidos (nada repetido ao editar)
        QVERIFY(back.document->allocateAudioId() > 30);
    }

    void damagedMediaInsideAProjectIsRefusedOrRecovered()
    {
        const auto doc = mediaProject();
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("p.flipad"));
        QVERIFY(ProjectSerializer::save(*doc, path));
        QVERIFY(ProjectSerializer::save(*doc, path)); // a segunda vez guarda a primeira em .bak
        QVERIFY(QFile::exists(path + QStringLiteral(".bak")));
        const QByteArray good = readAll(path);
        // um byte da música trocado: o arquivo principal é recusado; a cópia de segurança abre (e diz que foi ela)
        QByteArray bad = good;
        const QByteArray musica = tone(22050, 2.0, 2);
        bad[good.indexOf(musica.mid(1000, 64)) + 10] ^= 0x5A;
        writeAll(path, bad);
        const LoadResult r = ProjectSerializer::load(path);
        QVERIFY2(r.ok() && r.usedBackup, qPrintable(r.error));
        // sem cópia: erro com motivo
        QFile::remove(path + QStringLiteral(".bak"));
        const LoadResult r2 = ProjectSerializer::load(path);
        QVERIFY(!r2.ok());
        QVERIFY2(!r2.error.isEmpty(), "o erro precisa dizer o motivo");
        // cortado no meio da mídia
        writeAll(path, good.left(good.size() - 2000));
        QVERIFY(!ProjectSerializer::load(path).ok());
    }

    void aFutureVersionInsideTheContainerIsRefused()
    {
        const auto doc = mediaProject();
        QJsonObject root = ProjectSerializer::toJson(*doc).object();
        root["version"] = ProjectSerializer::kNewestFormatVersion + 1;
        QBuffer buffer;
        QVERIFY(buffer.open(QIODevice::ReadWrite));
        container::Writer w(&buffer);
        QVERIFY(w.begin() && w.beginChunk("JSON"));
        buffer.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
        QVERIFY(w.endChunk() && w.finish());
        QTemporaryDir dir;
        writeAll(dir.filePath("futuro.flipad"), buffer.data());
        const LoadResult r = ProjectSerializer::load(dir.filePath("futuro.flipad"));
        QVERIFY(!r.ok());
        QVERIFY2(r.error.contains(QStringLiteral("7")), qPrintable(r.error));
    }

    // ------------------------------------------------------------------------------------- migração
    void savingOverAnOldFileKeepsTheOriginalBesideIt()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("antigo.flipad"));
        const QByteArray original = readAll(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/v5/texto-audio.flippad.json"));
        QVERIFY(original.startsWith('{'));
        writeAll(path, original);
        const LoadResult r = ProjectSerializer::load(path);
        QVERIFY2(r.ok(), qPrintable(r.error));
        QString error;
        QVERIFY2(ProjectSerializer::save(*r.document, path, &error), qPrintable(error));
        // o arquivo virou v6; o original ficou intacto ao lado, e uma versão antiga o abre
        QVERIFY(container::isContainer(readAll(path).left(8)));
        QCOMPARE(readAll(path + QStringLiteral(".v5")), original);
        const LoadResult old = ProjectSerializer::load(path + QStringLiteral(".v5"));
        QVERIFY2(old.ok(), qPrintable(old.error));
        // salvar de novo não troca o original guardado
        QVERIFY(ProjectSerializer::save(*r.document, path, &error));
        QCOMPARE(readAll(path + QStringLiteral(".v5")), original);
        // um arquivo que já nasceu v6 não ganha ".v5"
        const QString fresh = dir.filePath(QStringLiteral("novo.flipad"));
        QVERIFY(ProjectSerializer::save(*mediaProject(), fresh, &error));
        QVERIFY(ProjectSerializer::save(*mediaProject(), fresh, &error));
        QVERIFY(!QFile::exists(fresh + QStringLiteral(".v5")));
    }

    // ------------------------------------------------------------------------------------- dados hostis
    void hostileMediaDataIsRefused()
    {
        const auto doc = mediaProject();
        const QJsonObject good = ProjectSerializer::toJson(*doc).object();
        QVERIFY(ProjectSerializer::fromJson(QJsonDocument(good)).ok());
        const auto asset = [&](int i, const std::function<void(QJsonObject&)>& f) {
            return withScene(good, [&](QJsonObject& s) { s = editArrayItem(s, "assets", i, f); });
        };
        const auto lane = [&](int i, const std::function<void(QJsonObject&)>& f) {
            return withScene(good, [&](QJsonObject& s) { s = editArrayItem(s, "audioLanes", i, f); });
        };
        const auto clip = [&](int i, const std::function<void(QJsonObject&)>& f) {
            return withScene(good, [&](QJsonObject& s) { s = editArrayItem(s, "audioClips", i, f); });
        };
        const auto mediaLayer = [&](const std::function<void(QJsonObject&)>& f) {
            return withScene(good, [&](QJsonObject& s) {
                s = editArrayItem(s, "layers", int(s["layers"].toArray().size()) - 1, f);
            });
        };
        const auto setIn = [](const char* key, const QJsonValue& v) {
            return [key, v](QJsonObject& o) { o[QLatin1String(key)] = v; };
        };
        const auto setMedia = [](const char* key, const QJsonValue& v) {
            return [key, v](QJsonObject& o) {
                QJsonObject m = o["media"].toObject();
                m[QLatin1String(key)] = v;
                o["media"] = m;
            };
        };
        int imageAt = -1; // os ativos saem na ordem do projeto, só os usados
        const QJsonArray assets = sceneOf(good)["assets"].toArray();
        for (int i = 0; i < assets.size(); ++i)
            if (assets[i].toObject()["kind"].toString() == QLatin1String("image"))
                imageAt = i;
        QVERIFY(imageAt >= 0);
        QCOMPARE(assets.size(), 3);
        QJsonArray tooManyLanes;
        for (int i = 0; i < AudioLane::kMaxLanes + 1; ++i)
            tooManyLanes.append(QJsonObject{{"id", 100 + i}, {"name", "x"}, {"volume", 1}, {"muted", false},
                                            {"solo", false}, {"locked", false}, {"visible", true}});
        const QList<QPair<QString, QJsonObject>> bad = {
            {"id que não é o SHA-1 do conteúdo", asset(0, setIn("id", "sha1-" + QString(40, '0')))},
            {"id fora do padrão", asset(0, setIn("id", "../../etc/passwd"))},
            {"tipo de mídia desconhecido", asset(0, setIn("kind", "holograma"))},
            {"formato com caracteres estranhos", asset(0, setIn("format", "wav/../x"))},
            {"duração negativa", asset(0, setIn("durationUs", -5))},
            {"duração acima de 15 min", asset(0, setIn("durationUs", MediaAsset::kMaxDurationUs + 1))},
            {"mídia em base64 quebrado", asset(0, setIn("data", "@@@@"))},
            {"sem a mídia", asset(0, [](QJsonObject& o) { o.remove("data"); })},
            {"blob que não existe", asset(0, [](QJsonObject& o) { o.remove("data"); o["blob"] = o["id"]; })},
            {"forma de onda maior que o áudio", asset(0, setIn("peaks", QString::fromLatin1(QByteArray(100000, 'x').toBase64())))},
            {"imagem sem largura", asset(imageAt, [](QJsonObject& o) { o.remove("width"); })},
            {"imagem gigante", asset(imageAt, setIn("width", MediaAsset::kMaxSide + 1))},
            {"faixa com id zero", lane(0, setIn("id", 0))},
            {"faixas com o mesmo id", lane(1, setIn("id", 10))},
            {"volume da faixa acima de 200%", lane(0, setIn("volume", 2.5))},
            {"faixas demais", withScene(good, [&](QJsonObject& s) { s["audioLanes"] = tooManyLanes; s.remove("audioClips"); })},
            {"clipe numa faixa que não existe", clip(0, setIn("lane", 999))},
            {"clipe de um som que não existe", clip(0, setIn("asset", "sha1-" + QString(40, 'a')))},
            {"clipe apontando para uma imagem", clip(0, [&](QJsonObject& o) { o["asset"] = assets[imageAt].toObject()["id"]; })},
            {"trecho além do arquivo", clip(0, setIn("trimEndUs", 5'000'000))},
            {"trecho invertido", clip(0, [](QJsonObject& o) { o["trimStartUs"] = o["trimEndUs"]; })},
            {"ganho acima de 200%", clip(0, setIn("gain", 3))},
            {"fades maiores que o clipe", clip(0, [](QJsonObject& o) { o["fadeInUs"] = 600'000; o["fadeOutUs"] = 600'000; })},
            {"ajuste fino absurdo", clip(0, setIn("offsetUs", AudioClip::kMaxOffsetUs + 1))},
            {"keyframes fora de ordem", clip(0, [](QJsonObject& o) {
                 QJsonArray k = o["keys"].toArray();
                 QJsonObject first = k[0].toObject();
                 first["t"] = 700'000;
                 k[0] = first;
                 o["keys"] = k;
             })},
            {"keyframe acima de 100%", clip(0, [](QJsonObject& o) {
                 QJsonArray k = o["keys"].toArray();
                 QJsonObject first = k[0].toObject();
                 first["gain"] = 1.5;
                 k[0] = first;
                 o["keys"] = k;
             })},
            {"curva desconhecida", clip(0, [](QJsonObject& o) {
                 QJsonArray k = o["keys"].toArray();
                 QJsonObject first = k[0].toObject();
                 first["curve"] = "quântica";
                 k[0] = first;
                 o["keys"] = k;
             })},
            {"clipes com o mesmo id", clip(1, setIn("id", 20))},
            {"id acima do limite", clip(2, setIn("id", qint64(kMaxAudioId) + 1))},
            {"camada de mídia sem a colocação", mediaLayer([](QJsonObject& o) { o.remove("media"); })},
            {"tipo de camada desconhecido", mediaLayer(setIn("content", "holograma"))},
            {"camada de imagem de um som", mediaLayer(setMedia("asset", sceneOf(good)["assets"].toArray()[0].toObject()["id"]))},
            {"escala zero", mediaLayer(setMedia("scaleX", 0))},
            {"escala absurda", mediaLayer(setMedia("scaleY", 1e9))},
            {"espelho que não é sim/não", mediaLayer(setMedia("flipH", "talvez"))},
            {"recorte fora da imagem", mediaLayer(setMedia("crop", QJsonArray{0.5, 0.5, 0.8, 0.8}))},
            {"recorte vazio", mediaLayer(setMedia("crop", QJsonArray{0, 0, 0, 1}))},
            {"posição com NaN", mediaLayer(setMedia("x", "x"))},
        };
        for (const auto& [why, root] : bad) {
            const LoadResult r = ProjectSerializer::fromJson(QJsonDocument(root));
            QVERIFY2(!r.ok(), qPrintable(QStringLiteral("deveria recusar: ") + why));
            QVERIFY2(!r.error.isEmpty(), qPrintable(why));
        }
        // num v5 (antes da mídia), os campos novos não valem: ignorados, como manda a regra de versões
        QJsonObject v5 = good;
        v5["version"] = 5;
        const LoadResult older = ProjectSerializer::fromJson(QJsonDocument(v5));
        if (older.ok()) {
            QVERIFY(older.document->audio().clips.isEmpty());
            QVERIFY(older.document->assets().isEmpty());
        }
    }
};

QTEST_MAIN(TstContainer)
#include "tst_container.moc"
