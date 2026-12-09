// COMPATIBILIDADE do formato v1 (.flippad.json). As fixtures em tests/data/v1 foram geradas UMA vez pelo gravador da
// versão 0.2 e estão CONGELADAS (SHA-256 conferido abaixo). Elas garantem, para sempre, que:
//   - todo projeto salvo hoje continua abrindo igual (estrutura, ids, conteúdos compartilhados, ordem das camadas...);
//   - o gravador v1 não muda de forma (qualquer mudança de forma no arquivo exige subir a versão do formato);
//   - versões futuras são recusadas com mensagem clara (nada de perder dados em silêncio);
//   - os alocadores de ids continuam depois do maior id carregado (conteúdo novo nunca colide com o antigo).
// Quando existir a v2, ela ganha a sua pasta (tests/data/v2) e a v1 permanece intocada: a migração v1 -> v2 é testada
// contra estes mesmos arquivos.
#include <QCryptographicHash>
#include <functional>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

#include <QFontDatabase>

#include "media/AudioCodec.h"
#include "persistence/ProjectSerializer.h"
#include "rendering/FrameRenderer.h"

using namespace flippad;

namespace {

QString fixturePath(const QString& name)
{
    return QStringLiteral(FLIPPAD_TEST_DATA_DIR "/v1/") + name;
}

QString fixtureV2Path(const QString& name)
{
    return QStringLiteral(FLIPPAD_TEST_DATA_DIR "/v2/") + name;
}

QByteArray readAll(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QByteArray sha256(const QString& path)
{
    return QCryptographicHash::hash(readAll(path), QCryptographicHash::Sha256).toHex();
}

// SHA-256 das fixtures congeladas. Se um destes falhar, alguém mexeu nos arquivos: NÃO atualize o valor; restaure o
// arquivo (a v1 nunca muda) ou crie uma nova fixture para a nova versão.
const QByteArray kMinimoSha = "e928bda87c7e351ad6105935ad6b7722e18399482673e6698743c14678e76af1";
const QByteArray kTipicoSha = "0be432774c5b1f11f0afed5ebba32b3ddaa10c82ed7969e78fd371f354f7a1ef";
const QByteArray kPinturaSha = "57be08e545a2b810119d1c76025a492fc6c26090c366b7a0163e80be00148d84"; // v2 (V.3 fase 3)
const QByteArray kTimelineSha = "71f72da8f1d4f7cf3ccfdb1538afddb3f3d43bf84ffbfcf2fd0742fcaa89fc3b"; // v3 (V.3 fase 4)
const QByteArray kEfeitosSha = "e9989fcd97977346894870856e6a8690878c43c9ea71e945b52dc7b24038fec5"; // v4 (V.3 fase 5)
const QByteArray kTextoAudioSha = "09388ce9ed57102e0e55fd2d760f52edb32d8580e3ad4a546411bb7f02e7a625"; // v5 (V.3 fase 7)

QString fixtureV3Path(const QString& name)
{
    return QStringLiteral(FLIPPAD_TEST_DATA_DIR "/v3/") + name;
}

QString fixtureV4Path(const QString& name)
{
    return QStringLiteral(FLIPPAD_TEST_DATA_DIR "/v4/") + name;
}

QString fixtureV5Path(const QString& name)
{
    return QStringLiteral(FLIPPAD_TEST_DATA_DIR "/v5/") + name;
}

QList<StrokePoint> points(int n, float x0, float y0)
{
    QList<StrokePoint> p;
    for (int i = 0; i < n; ++i) // aritmética exata em float: o arquivo não depende da libm de cada plataforma
        p.append(StrokePoint{x0 + float(i) * 1.5f, y0 + float(i % 7) * 3.f, 0.25f + 0.0625f * float(i % 12)});
    return p;
}

Stroke makeStroke(AnimationDocument& d, ToolType tool, const QColor& color, float width, bool pressure, QList<StrokePoint> pts)
{
    Stroke s;
    s.id = d.allocateStrokeId();
    s.brush.tool = tool;
    s.brush.color = color;
    s.brush.width = width;
    s.brush.pressureSensitive = pressure;
    s.points = std::move(pts);
    return s;
}

InputSample at(double x, double y, float pressure = 1.f, float tiltX = 0.f, float tiltY = 0.f)
{
    InputSample i;
    i.position = QPointF(x, y);
    i.pressure = pressure;
    i.hasPressure = true;
    i.tiltX = tiltX;
    i.tiltY = tiltY;
    i.device = InputDevice::Stylus;
    return i;
}

// v2: tudo o que o formato novo sabe expressar, desenhado pelo MOTOR (ao vivo), como um usuário faria.
// v3: 4 camadas (uma em "multiplicar", outra em "tela" e oculta), 6 quadros com exposições 1, 2, 1, 3, 1, 1, um desenho
// de fundo exposto em todos os quadros (o MESMO conteúdo) e um quadro duplicado; reprodução "ping pong".
std::unique_ptr<AnimationDocument> buildTimelineV3()
{
    AnimationSettings s;
    s.canvasWidth = 240;
    s.canvasHeight = 135;
    s.framesPerSecond = 8;
    s.playbackMode = PlaybackMode::PingPong;
    auto doc = std::make_unique<AnimationDocument>(s, 6);
    const QList<int> holds{1, 2, 1, 3, 1, 1};
    for (int i = 0; i < 6; ++i)
        doc->setFrameHold(i, holds[i]);
    const LayerId ground = doc->layerAt(0).id, scenery = doc->layerAt(1).id, ball = doc->layerAt(2).id, fx = doc->layerAt(3).id;
    const CelPtr groundCel = CelContent::create(doc->allocateContentId(), {makeStroke(*doc, ToolType::Brush, QColor(124, 179, 66), 20.f, false, points(40, 0.f, 120.f))});
    for (int i = 0; i < 6; ++i)
        doc->setCel(doc->frameAt(i).id(), ground, groundCel); // um desenho, exposto em todos os quadros
    doc->setCel(doc->frameAt(0).id(), scenery, CelContent::create(doc->allocateContentId(), {makeStroke(*doc, ToolType::Brush, QColor(255, 179, 0), 12.f, false, points(8, 200.f, 15.f))}));
    for (int i = 0; i < 5; ++i)
        doc->setCel(doc->frameAt(i).id(), ball, CelContent::create(doc->allocateContentId(), {makeStroke(*doc, ToolType::Brush, QColor(232, 69, 60), 8.f, true, points(12, 20.f + float(i) * 40.f, 30.f + float(i % 3) * 20.f))}));
    doc->setCel(doc->frameAt(5).id(), ball, doc->frameAt(4).cel(ball)); // quadro duplicado (mesmo conteúdo)
    doc->setCel(doc->frameAt(2).id(), fx, CelContent::create(doc->allocateContentId(), {makeStroke(*doc, ToolType::Brush, QColor(31, 99, 255), 30.f, false, points(5, 100.f, 60.f))}));
    Layer l = *doc->layerById(scenery);
    l.blend = LayerBlend::Multiply;
    doc->updateLayer(scenery, l);
    l = *doc->layerById(fx);
    l.blend = LayerBlend::Screen;
    l.visible = false;
    l.opacity = 0.75;
    doc->updateLayer(fx, l);
    doc->setCurrentIndex(3);
    doc->setCurrentLayerId(ball);
    return doc;
}

// v4 (V.3 fase 5): cadeias de efeitos (todos os tipos, um desligado), máscaras de recorte/alfa/luminância e um desenho
// transformado pelo caminho vetorial (girado 90°, 1,5x e deslocado).
LayerEffect effect(EffectType type)
{
    LayerEffect e;
    e.type = type;
    return e;
}

QList<LayerEffect> v4EffectsOfLayer1()
{
    LayerEffect hsb = effect(EffectType::HueSaturation);
    hsb.hue = 60, hsb.saturation = -0.25f, hsb.brightness = 0.125f;
    LayerEffect blur = effect(EffectType::GaussianBlur);
    blur.radius = 2.5f;
    blur.enabled = false;
    return {hsb, blur};
}

QList<LayerEffect> v4EffectsOfLayer2()
{
    LayerEffect noise = effect(EffectType::Noise);
    noise.amount = 0.375f, noise.monochrome = false, noise.seed = 99;
    LayerEffect sharpen = effect(EffectType::Sharpen);
    sharpen.amount = 1.5f, sharpen.radius = 1.25f;
    LayerEffect lens = effect(EffectType::LensBlur);
    lens.radius = 5;
    return {noise, sharpen, lens};
}

QTransform v4Transform()
{
    return QTransform().translate(150, 10).rotate(90).scale(1.5, 1.5);
}

std::unique_ptr<AnimationDocument> buildEffectsV4()
{
    AnimationSettings s;
    s.canvasWidth = 200;
    s.canvasHeight = 120;
    s.framesPerSecond = 10;
    auto doc = std::make_unique<AnimationDocument>(s, 2);
    const LayerId base = doc->layerAt(0).id, tinted = doc->layerAt(1).id, grainy = doc->layerAt(2).id, alpha = doc->layerAt(3).id;
    const CelPtr baseCel = CelContent::create(doc->allocateContentId(), {makeStroke(*doc, ToolType::Brush, QColor(40, 40, 40), 16.f, false, points(20, 10.f, 60.f))});
    doc->setCel(doc->frameAt(0).id(), base, baseCel);
    AnimationDocument* d = doc.get();
    doc->setCel(doc->frameAt(1).id(), base, baseCel->transformed(doc->allocateContentId(), v4Transform(), [d] { return d->allocateStrokeId(); }));
    doc->setCel(doc->frameAt(0).id(), tinted, CelContent::create(doc->allocateContentId(), {makeStroke(*doc, ToolType::Brush, QColor(230, 60, 40), 10.f, true, points(10, 40.f, 40.f))}));
    doc->setCel(doc->frameAt(0).id(), grainy, CelContent::create(doc->allocateContentId(), {makeStroke(*doc, ToolType::Brush, QColor(40, 120, 230), 24.f, false, points(12, 30.f, 70.f))}));
    doc->setCel(doc->frameAt(0).id(), alpha, CelContent::create(doc->allocateContentId(), {makeStroke(*doc, ToolType::Brush, QColor(250, 250, 250), 30.f, false, points(6, 60.f, 50.f))}));
    Layer l = *doc->layerById(tinted);
    l.effects = v4EffectsOfLayer1();
    l.mask = LayerMask::Clip;
    l.blend = LayerBlend::Multiply;
    doc->updateLayer(tinted, l);
    l = *doc->layerById(grainy);
    l.effects = v4EffectsOfLayer2();
    l.mask = LayerMask::Luminance;
    doc->updateLayer(grainy, l);
    l = *doc->layerById(alpha);
    l.mask = LayerMask::Alpha;
    doc->updateLayer(alpha, l);
    return doc;
}

// ---- v5 (V.3 fase 7): textos (um girado com fonte incorporada, cópias ligadas em 3 quadros), faixa de áudio e fontes
QByteArray v5FontBytes()
{
    QFile f(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/FlipPadEditavel.otf"));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

Stroke textStroke(AnimationDocument& doc, const TextElement& t)
{
    Stroke s;
    s.id = doc.allocateStrokeId();
    s.brush.tool = ToolType::Text;
    s.brush.color = t.color;
    s.text = t;
    return s;
}

AudioTrack v5Audio()
{
    media::PcmAudio pcm; // onda triangular em inteiros: o arquivo não depende da libm
    pcm.sampleRate = 8000;
    pcm.channels = 1;
    for (int i = 0; i < 1600; ++i)
        pcm.samples.push_back(qint16((i % 40 - 20) * 400));
    AudioTrack a;
    a.name = QStringLiteral("trilha");
    a.format = QStringLiteral("wav");
    a.data = media::encodeWav(pcm);
    a.durationUs = pcm.durationUs();
    a.trimStartUs = 20'000;
    a.trimEndUs = 180'000;
    a.startFrame = 1;
    a.volume = 0.75f;
    a.peaks = media::computePeaks(pcm, AudioTrack::kPeakIntervalUs);
    return a;
}

std::unique_ptr<AnimationDocument> buildTextAudioV5()
{
    AnimationSettings s;
    s.canvasWidth = 240;
    s.canvasHeight = 140;
    s.framesPerSecond = 12;
    auto doc = std::make_unique<AnimationDocument>(s, 3, LayerPreset::Single);
    const LayerId layer = doc->layerAt(0).id;
    TextElement t1;
    t1.content = QStringLiteral("Olá\nV5");
    t1.family = QStringLiteral("FlipPad Editavel");
    t1.pixelSize = 28.f;
    t1.color = QColor(0xE8, 0x45, 0x3C);
    t1.align = TextAlign::Center;
    t1.letterSpacing = 1.5f;
    t1.lineHeight = 1.25f;
    t1.transform = QTransform(0.96592582628906831, 0.25881904510252074, -0.25881904510252074, 0.96592582628906831, 30, 20); // 15°
    t1.box = QRectF(0, 0, 64, 70);
    const Stroke after = makeStroke(*doc, ToolType::Brush, QColor(20, 120, 200), 6.f, false, points(12, 120.f, 30.f));
    for (int i = 0; i < 3; ++i) {
        TextElement copy;
        copy.content = QStringLiteral("Título");
        copy.pixelSize = 20.f;
        copy.color = QColor(0x1F, 0x63, 0xFF);
        copy.bold = true;
        copy.transform = QTransform::fromTranslate(10 + 5 * i, 100);
        copy.box = QRectF(0, 0, 60, 24);
        copy.group = 77;
        QList<Stroke> strokes;
        if (i == 0)
            strokes << textStroke(*doc, t1) << after; // a ordem dos traços importa (o traço vem depois do texto)
        strokes << textStroke(*doc, copy);
        doc->setCel(doc->frameAt(i).id(), layer, CelContent::create(doc->allocateContentId(), strokes));
    }
    doc->setAudio(v5Audio());
    doc->addFont(EmbeddedFont{QStringLiteral("FlipPad Editavel"), QStringLiteral("FlipPadEditavel.otf"), v5FontBytes()});
    doc->addFont(EmbeddedFont{QStringLiteral("Nao Usada"), QStringLiteral("nao-usada.otf"), v5FontBytes()}); // nenhum texto usa: não vai para o arquivo
    return doc;
}

std::unique_ptr<AnimationDocument> buildPintura()
{
    AnimationSettings s;
    s.canvasWidth = 320;
    s.canvasHeight = 180;
    s.framesPerSecond = 12;
    auto doc = std::make_unique<AnimationDocument>(s, 2);
    DrawingEngine engine(doc.get());
    QObject::connect(&engine, &DrawingEngine::strokeFinished, doc.get(),
                     [&](quint64 f, quint64 l, const CelPtr&, const CelPtr& after) { doc->setCel(f, l, after); });
    engine.setWorkspaceRect(QRect(-160, -90, 640, 360)); // Backstage de meio quadro
    const auto line = [&](BrushSettings b, QList<InputSample> pts) {
        engine.setBrush(b);
        engine.beginStroke(pts.takeFirst());
        for (const InputSample& p : pts)
            engine.addSample(p);
        engine.endStroke();
    };
    BrushSettings round;
    round.engine = BrushEngine::Dab;
    round.color = QColor(200, 40, 40);
    round.width = 14;
    round.opacity = 0.5f;
    round.hardness = 0.9f;
    doc->setCurrentLayerIndex(1);
    line(round, {at(20, 30, 0.3f), at(80, 50, 1.f), at(140, 30, 0.6f), at(60, 30, 0.9f)}); // passa duas vezes: sem acúmulo
    BrushSettings grain = round;
    grain.shape = BrushShape::Grain;
    grain.grain = 0.7f;
    grain.opacity = 1.f;
    grain.tiltSize = 1.f;
    grain.pressureOpacity = 0.5f;
    grain.color = QColor(40, 40, 40);
    line(grain, {at(30, 90, 0.5f, 10, 50), at(120, 100, 0.8f, 20, 60), at(200, 90, 1.f, 30, 70)});
    BrushSettings chisel = round;
    chisel.shape = BrushShape::Chisel;
    chisel.roundness = 0.25f;
    chisel.angle = 45;
    chisel.tiltAngle = true;
    chisel.opacity = 1.f;
    chisel.color = QColor(20, 60, 180);
    line(chisel, {at(-120, 40, 1.f, -30, 20), at(-40, 70, 1.f, 30, 20), at(40, 150, 1.f, 40, -10)}); // começa no Backstage
    BrushSettings square = round;
    square.shape = BrushShape::Square;
    square.hardness = 1.f;
    square.opacity = 0.8f;
    square.pressureSize = 0;
    square.color = QColor(250, 200, 0, 200);
    line(square, {at(220, 20), at(300, 60), at(350, 120)});
    BrushSettings soft = round;
    soft.hardness = 0.f;
    soft.width = 40;
    soft.spacing = 0.05f;
    soft.pressureOpacity = 0.8f;
    soft.color = QColor(30, 160, 90);
    line(soft, {at(180, 140, 0.2f), at(260, 150, 1.f)});
    BrushSettings classicTranslucent; // motor clássico com opacidade
    classicTranslucent.opacity = 0.4f;
    classicTranslucent.width = 10;
    line(classicTranslucent, {at(10, 170), at(150, 120), at(300, 170)});
    BrushSettings dabEraser = round;
    dabEraser.tool = ToolType::Eraser;
    dabEraser.opacity = 0.7f;
    dabEraser.width = 18;
    line(dabEraser, {at(100, 20), at(110, 120)});
    BrushSettings smudge = round;
    smudge.tool = ToolType::Smudge;
    smudge.width = 24;
    smudge.hardness = 0.5f;
    smudge.strength = 0.8f;
    smudge.opacity = 1.f;
    line(smudge, {at(60, 40), at(90, 60), at(130, 70), at(160, 80)});
    // camada 2: contorno fechado + preenchimento por dentro
    doc->setCurrentLayerIndex(2);
    BrushSettings ink;
    ink.engine = BrushEngine::Dab;
    ink.width = 4;
    ink.color = QColor(10, 10, 10);
    line(ink, {at(200, 40), at(290, 40), at(290, 120), at(200, 120), at(200, 40)});
    engine.fillAt(QPointF(245, 80), QColor(255, 140, 200));
    doc->setCurrentIndex(1);
    line(round, {at(10, 10), at(300, 170)}); // o segundo quadro também tem desenho
    doc->setCurrentIndex(0);
    return doc;
}

std::unique_ptr<AnimationDocument> buildMinimo()
{
    AnimationSettings s;
    s.canvasWidth = 320;
    s.canvasHeight = 180;
    s.framesPerSecond = 12;
    return std::make_unique<AnimationDocument>(s, 1);
}

// Cobre o que o formato v1 sabe expressar: camada extra (oculta, travada, opacidade, nome com aspas e emoji), quadros
// com durações diferentes, conteúdo COMPARTILHADO entre quadros, borracha, largura mínima e máxima, cor com alfa,
// traço de 1 ponto (ponto), traço longo, e seleção de quadro/camada atuais.
std::unique_ptr<AnimationDocument> buildTipico()
{
    AnimationSettings s;
    s.canvasWidth = 480;
    s.canvasHeight = 270;
    s.framesPerSecond = 8;
    auto doc = std::make_unique<AnimationDocument>(s, 5);
    Layer extra;
    extra.id = doc->allocateLayerId();
    extra.name = QStringLiteral("A\u00E7\u00E3o \"r\u00E1pida\" \u270F\uFE0F");
    extra.kind = LayerKind::Effects;
    extra.visible = false;
    extra.locked = true;
    extra.opacity = 0.35;
    doc->insertLayer(2, extra); // [Fundo, Cenário, extra, Personagem, Efeitos]
    const LayerId scenery = doc->layerAt(1).id;
    const LayerId character = doc->layerAt(3).id;

    const CelPtr shared = CelContent::create(
        doc->allocateContentId(), {makeStroke(*doc, ToolType::Brush, QColor(0, 0, 0), 6.f, true, points(30, 10.f, 20.f)),
                                   makeStroke(*doc, ToolType::Eraser, QColor(0, 0, 0), 20.f, false, points(3, 50.f, 40.f))});
    const CelPtr c2 = CelContent::create(
        doc->allocateContentId(), {makeStroke(*doc, ToolType::Brush, QColor(255, 0, 0, 128), 0.5f, true, points(200, 100.f, 60.f))});
    const CelPtr c3 = CelContent::create(
        doc->allocateContentId(), {makeStroke(*doc, ToolType::Brush, QColor(0, 0, 255), 200.f, false, points(1, 240.f, 135.f))});
    const CelPtr c4 = CelContent::create(
        doc->allocateContentId(), {makeStroke(*doc, ToolType::Brush, QColor(0, 128, 0), 12.f, true, points(2, 5.f, 5.f))});
    doc->setCel(doc->frameAt(0).id(), scenery, shared);
    doc->setCel(doc->frameAt(1).id(), character, c2);
    doc->setCel(doc->frameAt(2).id(), extra.id, c4);
    doc->setCel(doc->frameAt(3).id(), scenery, shared); // o MESMO conteúdo de outro quadro
    doc->setCel(doc->frameAt(4).id(), character, c3);

    Scene scene = doc->scene(); // durações dos quadros
    scene.frames[1].setHoldCount(2);
    scene.frames[2].setHoldCount(3);
    QString why;
    auto out = AnimationDocument::fromScene(doc->settings(), scene, extra.id, 2, &why);
    return out;
}

// Remendos de pixels ("data" = qCompress em base64): compara o CONTEÚDO, não os bytes comprimidos. A compressão é a
// zlib do sistema, e outra versão ou build dela (ex.: no runner do GitHub) gera bytes diferentes para os mesmos pixels.
QJsonValue withRawPatches(const QJsonValue& v)
{
    if (v.isArray()) {
        QJsonArray out;
        for (const QJsonValue& item : v.toArray())
            out.append(withRawPatches(item));
        return out;
    }
    if (!v.isObject())
        return v;
    QJsonObject o = v.toObject();
    const bool patch = o.contains(QStringLiteral("data")) && o.contains(QStringLiteral("w")) && o.contains(QStringLiteral("h")) &&
                       o.contains(QStringLiteral("x")) && o.contains(QStringLiteral("y"));
    for (auto it = o.begin(); it != o.end(); ++it) {
        if (patch && it.key() == QLatin1String("data")) {
            const QByteArray raw = qUncompress(QByteArray::fromBase64(it.value().toString().toLatin1()));
            it.value() = QString::fromLatin1(raw.toBase64()); // vazio se estiver corrompido: aí a comparação falha
        } else {
            it.value() = withRawPatches(it.value());
        }
    }
    return o;
}

QJsonObject withoutGenerator(QJsonObject o)
{
    o.remove(QStringLiteral("generator")); // informativo: muda a cada versão do programa
    return withRawPatches(o).toObject();
}

} // namespace

class TstCompat : public QObject {
    Q_OBJECT
private slots:
    // Gera as fixtures. SÓ para o dia em que a v1 for criada (ou para criar as da próxima versão numa pasta nova).
    void regenerateFixtures()
    {
        if (qEnvironmentVariableIntValue("FLIPPAD_REGENERATE_FIXTURES") != 1)
            QSKIP("só gera as fixtures congeladas com FLIPPAD_REGENERATE_FIXTURES=1; a v1 NUNCA deve ser regenerada");
        QDir().mkpath(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/v1"));
        QString error;
        QVERIFY2(ProjectSerializer::save(*buildMinimo(), fixturePath("minimo.flippad.json"), &error), qPrintable(error));
        QVERIFY2(ProjectSerializer::save(*buildTipico(), fixturePath("tipico.flippad.json"), &error), qPrintable(error));
        qInfo() << "minimo:" << sha256(fixturePath("minimo.flippad.json")) << "tipico:" << sha256(fixturePath("tipico.flippad.json"));
    }

    // Gera a fixture v2. SÓ quando a v2 nasce (V.3 fase 3); depois disso ela NUNCA deve ser regenerada.
    void regenerateV2Fixture()
    {
        if (qEnvironmentVariableIntValue("FLIPPAD_REGENERATE_FIXTURES_V2") != 1)
            QSKIP("só gera a fixture v2 com FLIPPAD_REGENERATE_FIXTURES_V2=1; a v2 nunca deve ser regenerada");
        QDir().mkpath(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/v2"));
        QString error;
        QVERIFY2(ProjectSerializer::save(*buildPintura(), fixtureV2Path("pintura.flippad.json"), &error), qPrintable(error));
        QFile::remove(fixtureV2Path("pintura.flippad.json.bak"));
        qInfo() << "pintura:" << sha256(fixtureV2Path("pintura.flippad.json"));
    }

    // Gera a fixture v3. SÓ quando a v3 nasce (V.3 fase 4); depois disso ela NUNCA deve ser regenerada.
    void regenerateV3Fixture()
    {
        if (qEnvironmentVariableIntValue("FLIPPAD_REGENERATE_FIXTURES_V3") != 1)
            QSKIP("só gera a fixture v3 com FLIPPAD_REGENERATE_FIXTURES_V3=1; a v3 nunca deve ser regenerada");
        QDir().mkpath(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/v3"));
        QString error;
        QVERIFY2(ProjectSerializer::save(*buildTimelineV3(), fixtureV3Path("timeline.flippad.json"), &error), qPrintable(error));
        QFile::remove(fixtureV3Path("timeline.flippad.json.bak"));
        qInfo() << "timeline:" << sha256(fixtureV3Path("timeline.flippad.json"));
    }

    // Gera a fixture v4. SÓ quando a v4 nasce (V.3 fase 5); depois disso ela NUNCA deve ser regenerada.
    void regenerateV4Fixture()
    {
        if (qEnvironmentVariableIntValue("FLIPPAD_REGENERATE_FIXTURES_V4") != 1)
            QSKIP("só gera a fixture v4 com FLIPPAD_REGENERATE_FIXTURES_V4=1; a v4 nunca deve ser regenerada");
        QDir().mkpath(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/v4"));
        QString error;
        QVERIFY2(ProjectSerializer::save(*buildEffectsV4(), fixtureV4Path("efeitos.flippad.json"), &error), qPrintable(error));
        QFile::remove(fixtureV4Path("efeitos.flippad.json.bak"));
        qInfo() << "efeitos:" << sha256(fixtureV4Path("efeitos.flippad.json"));
    }

    // Gera a fixture v5. SÓ quando a v5 nasce (V.3 fase 7); depois disso ela NUNCA deve ser regenerada.
    void regenerateV5Fixture()
    {
        if (qEnvironmentVariableIntValue("FLIPPAD_REGENERATE_FIXTURES_V5") != 1)
            QSKIP("só gera a fixture v5 com FLIPPAD_REGENERATE_FIXTURES_V5=1; a v5 nunca deve ser regenerada");
        QDir().mkpath(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/v5"));
        QString error;
        QVERIFY2(ProjectSerializer::save(*buildTextAudioV5(), fixtureV5Path("texto-audio.flippad.json"), &error), qPrintable(error));
        QFile::remove(fixtureV5Path("texto-audio.flippad.json.bak"));
        qInfo() << "texto-audio:" << sha256(fixtureV5Path("texto-audio.flippad.json"));
    }

    void theFrozenFixturesHaveNotChanged()
    {
        QCOMPARE(sha256(fixturePath("minimo.flippad.json")), kMinimoSha);
        QCOMPARE(sha256(fixturePath("tipico.flippad.json")), kTipicoSha);
    }

    void minimalProjectOpens()
    {
        const LoadResult r = ProjectSerializer::load(fixturePath("minimo.flippad.json"));
        QVERIFY2(r.ok(), qPrintable(r.error));
        QVERIFY(!r.usedBackup);
        QCOMPARE(r.document->settings().canvasWidth, 320);
        QCOMPARE(r.document->settings().canvasHeight, 180);
        QCOMPARE(r.document->settings().framesPerSecond, 12);
        QCOMPARE(r.document->frameCount(), 1);
        QCOMPARE(r.document->layerCount(), 4);
        QCOMPARE(r.document->layerAt(0).kind, LayerKind::Background);
        QCOMPARE(r.document->layerAt(3).kind, LayerKind::Effects);
        for (int l = 0; l < 4; ++l)
            QVERIFY(!r.document->frameAt(0).cel(r.document->layerAt(l).id)); // nenhuma célula tem conteúdo
    }

    void typicalProjectOpensWithEverythingIntact()
    {
        const LoadResult r = ProjectSerializer::load(fixturePath("tipico.flippad.json"));
        QVERIFY2(r.ok(), qPrintable(r.error));
        const AnimationDocument& d = *r.document;
        QCOMPARE(d.settings().canvasWidth, 480);
        QCOMPARE(d.settings().canvasHeight, 270);
        QCOMPARE(d.settings().framesPerSecond, 8);
        QCOMPARE(d.frameCount(), 5);
        QCOMPARE(d.layerCount(), 5);

        // camadas: ordem, tipo, flags e opacidade (o nome tem aspas, acentos e emoji)
        const Layer& extra = d.layerAt(2);
        QCOMPARE(extra.name, QStringLiteral("A\u00E7\u00E3o \"r\u00E1pida\" \u270F\uFE0F"));
        QCOMPARE(extra.kind, LayerKind::Effects);
        QVERIFY(!extra.visible);
        QVERIFY(extra.locked);
        QVERIFY(qFuzzyCompare(extra.opacity, 0.35));
        QCOMPARE(d.layerAt(0).kind, LayerKind::Background);
        QCOMPARE(d.layerAt(1).kind, LayerKind::Scenery);
        QCOMPARE(d.layerAt(3).kind, LayerKind::Character);
        QCOMPARE(d.layerAt(4).kind, LayerKind::Effects);
        QCOMPARE(d.currentLayerId(), extra.id);
        QCOMPARE(d.currentIndex(), 2);

        // durações dos quadros
        QCOMPARE(d.frameAt(0).holdCount(), 1);
        QCOMPARE(d.frameAt(1).holdCount(), 2);
        QCOMPARE(d.frameAt(2).holdCount(), 3);
        QCOMPARE(d.frameAt(3).holdCount(), 1);
        QCOMPARE(d.frameAt(4).holdCount(), 1);

        const LayerId scenery = d.layerAt(1).id, character = d.layerAt(3).id;
        // conteúdo compartilhado entre os quadros 0 e 3 (a mesma célula, não uma cópia)
        const CelPtr shared = d.frameAt(0).cel(scenery);
        QVERIFY(shared);
        QCOMPARE(d.frameAt(3).cel(scenery).get(), shared.get());
        QCOMPARE(shared->strokeCount(), qsizetype(2));
        QCOMPARE(shared->strokes().at(0).brush.tool, ToolType::Brush);
        QCOMPARE(shared->strokes().at(0).brush.width, 6.f);
        QVERIFY(shared->strokes().at(0).brush.pressureSensitive);
        QCOMPARE(shared->strokes().at(0).points.size(), 30);
        QCOMPARE(shared->strokes().at(0).points.first().x, 10.f);
        QCOMPARE(shared->strokes().at(0).points.first().pressure, 0.25f);
        QCOMPARE(shared->strokes().at(1).brush.tool, ToolType::Eraser);
        QVERIFY(!shared->strokes().at(1).brush.pressureSensitive);

        // largura mínima, cor com alfa, traço longo
        const CelPtr c2 = d.frameAt(1).cel(character);
        QVERIFY(c2);
        QCOMPARE(c2->strokes().at(0).brush.width, 0.5f);
        QCOMPARE(c2->strokes().at(0).brush.color, QColor(255, 0, 0, 128));
        QCOMPARE(c2->strokes().at(0).points.size(), 200);
        // largura máxima da interface, ponto único
        const CelPtr c3 = d.frameAt(4).cel(character);
        QVERIFY(c3);
        QCOMPARE(c3->strokes().at(0).brush.width, 200.f);
        QCOMPARE(c3->strokes().at(0).points.size(), 1);
        // a camada extra (oculta e travada) guarda o conteúdo mesmo assim
        QVERIFY(d.frameAt(2).cel(extra.id));
        // células sem conteúdo continuam vazias
        QVERIFY(!d.frameAt(0).cel(character));
        QVERIFY(!d.frameAt(1).cel(scenery));
    }

    void v1ProjectsMigrateToV2WithNothingButTheVersionChanged()
    {
        // O programa grava sempre a versão mais nova. Migrar um v1 não acrescenta nem perde nada: os campos novos do v2
        // são opcionais e os padrões reproduzem o v1, então o JSON gravado hoje é a fixture v1 com "version": 2.
        for (const QString& name : {QStringLiteral("minimo.flippad.json"), QStringLiteral("tipico.flippad.json")}) {
            const LoadResult r = ProjectSerializer::load(fixturePath(name));
            QVERIFY2(r.ok(), qPrintable(r.error));
            QJsonObject original = QJsonDocument::fromJson(readAll(fixturePath(name))).object();
            QCOMPARE(original.value("version").toInt(), 1);
            original["version"] = ProjectSerializer::kFormatVersion;
            const QJsonObject again = ProjectSerializer::toJson(*r.document).object();
            QVERIFY2(withoutGenerator(original) == withoutGenerator(again), qPrintable(name + ": a migração v1 -> v2 mudou o conteúdo"));
        }
    }

    void savingAndReopeningRendersTheSamePixels()
    {
        const LoadResult a = ProjectSerializer::load(fixturePath("tipico.flippad.json"));
        QVERIFY(a.ok());
        QTemporaryDir dir;
        const QString copy = dir.filePath(QStringLiteral("copia.flippad.json"));
        QString error;
        QVERIFY2(ProjectSerializer::save(*a.document, copy, &error), qPrintable(error));
        const LoadResult b = ProjectSerializer::load(copy);
        QVERIFY2(b.ok(), qPrintable(b.error));
        DrawingEngine engineA(a.document.get()), engineB(b.document.get());
        FrameRenderer rendererA(&engineA), rendererB(&engineB);
        for (int f = 0; f < a.document->frameCount(); ++f) {
            const QImage ia = rendererA.composeFrame(a.document->frameAt(f).id());
            const QImage ib = rendererB.composeFrame(b.document->frameAt(f).id());
            QVERIFY2(ia == ib, qPrintable(QStringLiteral("quadro %1 mudou depois de salvar e reabrir").arg(f)));
        }
    }

    void idAllocatorsContinueAfterTheHighestLoadedId()
    {
        const LoadResult r = ProjectSerializer::load(fixturePath("tipico.flippad.json"));
        QVERIFY(r.ok());
        AnimationDocument& d = *r.document;
        quint64 maxFrame = 0, maxLayer = 0, maxContent = 0, maxStroke = 0;
        for (int f = 0; f < d.frameCount(); ++f) {
            maxFrame = qMax<quint64>(maxFrame, d.frameAt(f).id());
            for (int l = 0; l < d.layerCount(); ++l) {
                if (const CelPtr c = d.frameAt(f).cel(d.layerAt(l).id)) {
                    maxContent = qMax<quint64>(maxContent, c->id());
                    for (const Stroke& s : c->strokes())
                        maxStroke = qMax<quint64>(maxStroke, s.id);
                }
            }
        }
        for (int l = 0; l < d.layerCount(); ++l)
            maxLayer = qMax<quint64>(maxLayer, d.layerAt(l).id);
        QVERIFY(d.allocateFrameId() > maxFrame);
        QVERIFY(d.allocateLayerId() > maxLayer);
        QVERIFY(d.allocateContentId() > maxContent);
        QVERIFY(d.allocateStrokeId() > maxStroke);
    }

    void futureVersionsAreRefusedWithAClearMessage()
    {
        QJsonObject root = QJsonDocument::fromJson(readAll(fixturePath("tipico.flippad.json"))).object();
        for (const QJsonValue& version : {QJsonValue(6), QJsonValue(99), QJsonValue(0), QJsonValue(-1), QJsonValue(1.5), QJsonValue(QStringLiteral("1"))}) {
            root[QStringLiteral("version")] = version;
            const LoadResult r = ProjectSerializer::fromJson(QJsonDocument(root));
            QVERIFY2(!r.ok(), qPrintable(QStringLiteral("a versão %1 deveria ser recusada").arg(QString::fromUtf8(QJsonDocument(QJsonArray{version}).toJson(QJsonDocument::Compact)))));
            QVERIFY(!r.error.isEmpty());
        }
        root[QStringLiteral("version")] = 6;
        QVERIFY2(ProjectSerializer::fromJson(QJsonDocument(root)).error.contains("6"), "a mensagem deve dizer a versão encontrada");
    }

    // DOCUMENTA a política atual do leitor v1: campos desconhecidos são ignorados (não há erro nem aviso). Por isso
    // acrescentar campos ao v1 é proibido: um programa mais antigo os descartaria em silêncio ao salvar de novo. Qualquer
    // acréscimo = nova versão do formato (e o programa antigo a recusa em vez de perder dados).
    void unknownKeysAreIgnoredByTheV1ReaderWhichIsWhyNewFieldsNeedANewVersion()
    {
        const QJsonObject original = QJsonDocument::fromJson(readAll(fixturePath("tipico.flippad.json"))).object();
        QJsonObject root = original;
        root[QStringLiteral("x-futuro")] = QJsonObject{{QStringLiteral("a"), 1}};
        QJsonArray scenes = root[QStringLiteral("scenes")].toArray();
        QJsonObject scene = scenes.at(0).toObject();
        QJsonArray layers = scene[QStringLiteral("layers")].toArray();
        QJsonObject layer0 = layers.at(0).toObject();
        layer0[QStringLiteral("x-blend")] = QStringLiteral("multiply");
        layers.replace(0, layer0);
        scene[QStringLiteral("layers")] = layers;
        scenes.replace(0, scene);
        root[QStringLiteral("scenes")] = scenes;
        const LoadResult withExtras = ProjectSerializer::fromJson(QJsonDocument(root));
        QVERIFY2(withExtras.ok(), qPrintable(withExtras.error));
        const LoadResult plain = ProjectSerializer::fromJson(QJsonDocument(original));
        QVERIFY(withoutGenerator(ProjectSerializer::toJson(*withExtras.document).object()) ==
                withoutGenerator(ProjectSerializer::toJson(*plain.document).object())); // os extras sumiram ao regravar
    }

    // ------------------------------------------------------------------------------------------ v2 (fase 3)
    void theFrozenV2FixtureHasNotChanged()
    {
        QCOMPARE(sha256(fixtureV2Path("pintura.flippad.json")), kPinturaSha);
    }

    void theV2FixtureOpensWithEveryPaintingFeatureIntact()
    {
        const LoadResult r = ProjectSerializer::load(fixtureV2Path("pintura.flippad.json"));
        QVERIFY2(r.ok(), qPrintable(r.error));
        const AnimationDocument& d = *r.document;
        const CelPtr paint = d.frameAt(0).cel(d.layerAt(1).id);
        const CelPtr fill = d.frameAt(0).cel(d.layerAt(2).id);
        QVERIFY(paint && fill);
        QCOMPARE(paint->strokeCount(), qsizetype(8));
        const QList<Stroke>& s = paint->strokes();
        QCOMPARE(s[0].brush.engine, BrushEngine::Dab);
        QCOMPARE(s[0].brush.opacity, 0.5f);
        QCOMPARE(s[0].points.first().pressure, 0.3f);
        QCOMPARE(s[1].brush.shape, BrushShape::Grain);
        QCOMPARE(s[1].points.first().tiltY, 50.f);                 // inclinação guardada
        QCOMPARE(s[2].brush.shape, BrushShape::Chisel);
        QVERIFY(s[2].brush.tiltAngle);
        QVERIFY(s[2].points.first().x < 0);                        // começa no Backstage
        QCOMPARE(s[3].brush.shape, BrushShape::Square);
        QCOMPARE(s[4].brush.hardness, 0.f);
        QCOMPARE(s[5].brush.engine, BrushEngine::Classic);          // clássico com opacidade
        QCOMPARE(s[5].brush.opacity, 0.4f);
        QCOMPARE(s[6].brush.tool, ToolType::Eraser);
        QCOMPARE(s[7].brush.tool, ToolType::Smudge);
        QVERIFY(s[7].patch.isValid());                             // os pixels exatos da mistura
        QCOMPARE(fill->strokes().last().brush.tool, ToolType::Fill);
        QVERIFY(fill->strokes().last().patch.isValid());
        QVERIFY(d.frameAt(1).cel(d.layerAt(2).id)); // o segundo quadro foi desenhado na camada 2 (a última selecionada)
    }

    void theV2WriterOutputIsStableForTheFrozenProject()
    {
        const LoadResult r = ProjectSerializer::load(fixtureV2Path("pintura.flippad.json"));
        QVERIFY2(r.ok(), qPrintable(r.error));
        // Gravado hoje (v3), o projeto v2 só muda o número da versão: os campos do v3 são opcionais e o padrão é o do v2.
        QJsonObject original = QJsonDocument::fromJson(readAll(fixtureV2Path("pintura.flippad.json"))).object();
        QCOMPARE(original.value("version").toInt(), 2);
        original["version"] = ProjectSerializer::kFormatVersion;
        QVERIFY2(withoutGenerator(original) == withoutGenerator(ProjectSerializer::toJson(*r.document).object()),
                 "a migração v2 -> v3 mudou o conteúdo (mudança de forma exige uma versão nova)");
    }

    void patchComparisonIgnoresHowZlibCompressedThePixels()
    {
        // simula outra zlib: os mesmos pixels recomprimidos em outro nível dão outros bytes, e o conteúdo é o mesmo
        const QJsonObject original = QJsonDocument::fromJson(readAll(fixtureV2Path("pintura.flippad.json"))).object();
        int recompressed = 0;
        const std::function<QJsonValue(const QJsonValue&)> recompress = [&](const QJsonValue& v) -> QJsonValue {
            if (v.isArray()) {
                QJsonArray out;
                for (const QJsonValue& item : v.toArray())
                    out.append(recompress(item));
                return out;
            }
            if (!v.isObject())
                return v;
            QJsonObject o = v.toObject();
            for (auto it = o.begin(); it != o.end(); ++it) {
                if (it.key() == QLatin1String("data") && o.contains(QStringLiteral("w"))) {
                    const QByteArray raw = qUncompress(QByteArray::fromBase64(it.value().toString().toLatin1()));
                    const QString other = QString::fromLatin1(qCompress(raw, 1).toBase64());
                    if (other != it.value().toString())
                        ++recompressed;
                    it.value() = other;
                } else {
                    it.value() = recompress(it.value());
                }
            }
            return o;
        };
        const QJsonObject changed = recompress(original).toObject();
        QVERIFY(recompressed > 0); // a fixture tem remendos e os bytes mudaram de fato
        QVERIFY(changed != original);
        QVERIFY(withoutGenerator(changed) == withoutGenerator(original));
        // e um pixel diferente continua sendo pego
        QJsonObject broken = changed;
        QJsonArray contents = broken["contents"].toArray();
        bool flipped = false;
        for (int i = 0; i < contents.size() && !flipped; ++i) {
            QJsonObject c = contents[i].toObject();
            QJsonArray strokes = c["strokes"].toArray();
            for (int k = 0; k < strokes.size() && !flipped; ++k) {
                QJsonObject st = strokes[k].toObject();
                if (!st.contains("patch"))
                    continue;
                QJsonObject patch = st["patch"].toObject();
                QByteArray raw = qUncompress(QByteArray::fromBase64(patch["data"].toString().toLatin1()));
                raw[3] = char(uchar(raw[3]) ^ 1);
                patch["data"] = QString::fromLatin1(qCompress(raw, 6).toBase64());
                st["patch"] = patch;
                strokes[k] = st;
                c["strokes"] = strokes;
                contents[i] = c;
                flipped = true;
            }
        }
        QVERIFY(flipped);
        broken["contents"] = contents;
        QVERIFY(withoutGenerator(broken) != withoutGenerator(original));
    }

    void theV2ProjectRendersTheSamePixelsAfterSavingAndReopening()
    {
        const LoadResult a = ProjectSerializer::load(fixtureV2Path("pintura.flippad.json"));
        QVERIFY(a.ok());
        QTemporaryDir dir;
        const QString copy = dir.filePath(QStringLiteral("copia.flippad.json"));
        QString error;
        QVERIFY2(ProjectSerializer::save(*a.document, copy, &error), qPrintable(error));
        const LoadResult b = ProjectSerializer::load(copy);
        QVERIFY2(b.ok(), qPrintable(b.error));
        DrawingEngine ea(a.document.get()), eb(b.document.get());
        FrameRenderer ra(&ea), rb(&eb);
        for (int f = 0; f < a.document->frameCount(); ++f)
            QVERIFY(ra.composeFrame(a.document->frameAt(f).id()) == rb.composeFrame(b.document->frameAt(f).id()));
        const QImage frame0 = ra.composeFrame(a.document->frameAt(0).id(), false);
        QVERIFY(frame0.pixelColor(245, 80).alpha() > 0); // o preenchimento aparece
    }

    void v2OnlyContentIsRefusedOrIgnoredInsideAV1File()
    {
        QJsonObject root = QJsonDocument::fromJson(readAll(fixtureV2Path("pintura.flippad.json"))).object();
        root["version"] = 1; // um v1 não pode ter mistura/preenchimento
        const LoadResult r = ProjectSerializer::fromJson(QJsonDocument(root));
        QVERIFY(!r.ok());
        QVERIFY(r.error.contains(QStringLiteral("smudge")) || r.error.contains(QStringLiteral("fill")));
    }

    // ------------------------------------------------------------------------------------------ v3 (fase 4)
    void theFrozenV3FixtureHasNotChanged()
    {
        QCOMPARE(sha256(fixtureV3Path("timeline.flippad.json")), kTimelineSha);
    }

    void theV3FixtureOpensWithEveryTimelineFeatureIntact()
    {
        const LoadResult r = ProjectSerializer::load(fixtureV3Path("timeline.flippad.json"));
        QVERIFY2(r.ok(), qPrintable(r.error));
        const AnimationDocument& d = *r.document;
        QCOMPARE(d.playbackMode(), PlaybackMode::PingPong);
        QCOMPARE(d.framesPerSecond(), 8);
        QCOMPARE(d.frameCount(), 6);
        const QList<int> holds{1, 2, 1, 3, 1, 1};
        for (int i = 0; i < 6; ++i)
            QCOMPARE(d.frameAt(i).holdCount(), holds[i]);
        QCOMPARE(d.totalHoldCount(), 9);
        QCOMPARE(d.layerAt(1).blend, LayerBlend::Multiply);
        QCOMPARE(d.layerAt(3).blend, LayerBlend::Screen);
        QVERIFY(!d.layerAt(3).visible);
        QCOMPARE(d.layerAt(3).opacity, 0.75);
        QCOMPARE(d.layerAt(0).blend, LayerBlend::Normal);
        const CelPtr ground = d.frameAt(0).cel(d.layerAt(0).id);
        for (int i = 1; i < 6; ++i)
            QCOMPARE(d.frameAt(i).cel(d.layerAt(0).id), ground); // o mesmo desenho exposto em todos (compartilhado)
        QCOMPARE(d.frameAt(5).cel(d.layerAt(2).id), d.frameAt(4).cel(d.layerAt(2).id)); // o quadro duplicado
        QCOMPARE(d.currentIndex(), 3);
        QCOMPARE(d.currentLayerId(), d.layerAt(2).id);
    }

    void theV3WriterOutputIsStableForTheFrozenProject()
    {
        const LoadResult r = ProjectSerializer::load(fixtureV3Path("timeline.flippad.json"));
        QVERIFY2(r.ok(), qPrintable(r.error));
        // gravado hoje (v4), o projeto v3 só muda o número da versão (os campos do v4 são opcionais)
        QJsonObject original = QJsonDocument::fromJson(readAll(fixtureV3Path("timeline.flippad.json"))).object();
        QCOMPARE(original.value("version").toInt(), 3);
        original["version"] = ProjectSerializer::kFormatVersion;
        QVERIFY2(withoutGenerator(original) == withoutGenerator(ProjectSerializer::toJson(*r.document).object()),
                 "a migração v3 -> v4 mudou o conteúdo (mudança de forma exige uma versão nova)");
    }

    void theV3BlendModesRenderAfterReopening()
    {
        const LoadResult a = ProjectSerializer::load(fixtureV3Path("timeline.flippad.json"));
        QVERIFY(a.ok());
        DrawingEngine engine(a.document.get());
        FrameRenderer renderer(&engine);
        // o sol (camada em "multiplicar") sobre o papel claro: multiplicar com o papel quase branco dá quase a cor dele
        const QImage f0 = renderer.composeFrame(a.document->frameAt(0).id());
        Layer normal = a.document->layerAt(1);
        normal.blend = LayerBlend::Normal;
        a.document->updateLayer(normal.id, normal);
        const QImage f0n = renderer.composeFrame(a.document->frameAt(0).id());
        QVERIFY(f0 != f0n); // a mesclagem gravada faz diferença na imagem
    }

    // ------------------------------------------------------------------------------------------ v4 (V.3 fase 5)
    void theFrozenV4FixtureHasNotChanged()
    {
        QCOMPARE(sha256(fixtureV4Path("efeitos.flippad.json")), kEfeitosSha);
    }

    void theV4FixtureOpensWithEffectsMasksAndTransformsIntact()
    {
        const LoadResult r = ProjectSerializer::load(fixtureV4Path("efeitos.flippad.json"));
        QVERIFY2(r.ok(), qPrintable(r.error));
        const AnimationDocument& d = *r.document;
        QCOMPARE(d.layerAt(0).effects.size(), 0);
        QCOMPARE(d.layerAt(0).mask, LayerMask::None);
        QCOMPARE(d.layerAt(1).effects, v4EffectsOfLayer1());
        QCOMPARE(d.layerAt(1).mask, LayerMask::Clip);
        QCOMPARE(d.layerAt(1).blend, LayerBlend::Multiply);
        QCOMPARE(d.layerAt(2).effects, v4EffectsOfLayer2());
        QCOMPARE(d.layerAt(2).mask, LayerMask::Luminance);
        QCOMPARE(d.layerAt(3).mask, LayerMask::Alpha);
        // o desenho transformado (vetorial): pontos mapeados e largura 1,5x
        const Stroke& original = d.frameAt(0).cel(d.layerAt(0).id)->strokes().first();
        const Stroke& moved = d.frameAt(1).cel(d.layerAt(0).id)->strokes().first();
        QCOMPARE(moved.brush.width, original.brush.width * 1.5f);
        const QPointF expected = v4Transform().map(QPointF(original.points[3].x, original.points[3].y));
        QVERIFY(QLineF(QPointF(moved.points[3].x, moved.points[3].y), expected).length() < 1e-3);
    }

    void theV4WriterOutputIsStableForTheFrozenProject()
    {
        const LoadResult r = ProjectSerializer::load(fixtureV4Path("efeitos.flippad.json"));
        QVERIFY2(r.ok(), qPrintable(r.error));
        // gravado hoje (v5), o projeto v4 só muda o número da versão (texto, áudio e fontes do v5 são opcionais)
        QJsonObject original = QJsonDocument::fromJson(readAll(fixtureV4Path("efeitos.flippad.json"))).object();
        QCOMPARE(original.value("version").toInt(), 4);
        original["version"] = ProjectSerializer::kFormatVersion;
        QVERIFY2(withoutGenerator(original) == withoutGenerator(ProjectSerializer::toJson(*r.document).object()),
                 "a migração v4 -> v5 mudou o conteúdo (mudança de forma exige uma versão nova)");
        // e o gravador por fluxo (o que salva de verdade) produz o mesmo documento
        QTemporaryDir dir;
        QString error;
        QVERIFY2(ProjectSerializer::save(*r.document, dir.filePath("copia.flippad.json"), &error), qPrintable(error));
        QVERIFY(withoutGenerator(QJsonDocument::fromJson(readAll(dir.filePath("copia.flippad.json"))).object()) == withoutGenerator(original));
    }

    void theV4EffectsAndMasksRenderTheSameAfterReopening()
    {
        const std::unique_ptr<AnimationDocument> built = buildEffectsV4();
        const LoadResult r = ProjectSerializer::load(fixtureV4Path("efeitos.flippad.json"));
        QVERIFY(r.ok());
        DrawingEngine e1(built.get()), e2(r.document.get());
        FrameRenderer r1(&e1), r2(&e2);
        const QImage a = r1.composeFrame(built->frameAt(0).id());
        const QImage b = r2.composeFrame(r.document->frameAt(0).id());
        QCOMPARE(a, b); // efeitos determinísticos (o ruído usa a semente gravada)
        Layer plain = r.document->layerAt(2);
        plain.effects.clear();
        plain.mask = LayerMask::None;
        r.document->updateLayer(plain.id, plain);
        QVERIFY(r2.composeFrame(r.document->frameAt(0).id()) != b); // os efeitos gravados fazem diferença
    }

    void hostileEffectsAndMasksAreRefused()
    {
        const QJsonObject root = QJsonDocument::fromJson(readAll(fixtureV4Path("efeitos.flippad.json"))).object();
        const auto withLayer = [&](int index, const std::function<void(QJsonObject&)>& edit) {
            QJsonObject copy = root;
            QJsonArray scenes = copy["scenes"].toArray();
            QJsonObject scene = scenes[0].toObject();
            QJsonArray layers = scene["layers"].toArray();
            QJsonObject layer = layers[index].toObject();
            edit(layer);
            layers[index] = layer;
            scene["layers"] = layers;
            scenes[0] = scene;
            copy["scenes"] = scenes;
            return ProjectSerializer::fromJson(QJsonDocument(copy));
        };
        const auto refused = [](const LoadResult& r, const char* what) {
            if (r.ok())
                qWarning() << "aceitou:" << what;
            return !r.ok() && !r.error.isEmpty();
        };
        QVERIFY(withLayer(1, [](QJsonObject&) {}).ok());
        QVERIFY(refused(withLayer(1, [](QJsonObject& l) {
                            QJsonArray e = l["effects"].toArray();
                            QJsonObject x = e[0].toObject();
                            x["type"] = "xyz";
                            e[0] = x;
                            l["effects"] = e;
                        }), "tipo desconhecido"));
        QVERIFY(refused(withLayer(2, [](QJsonObject& l) {
                            QJsonArray e = l["effects"].toArray();
                            QJsonObject x = e[2].toObject();
                            x["radius"] = 1e9; // lente gigante: custo absurdo
                            e[2] = x;
                            l["effects"] = e;
                        }), "raio fora da faixa"));
        QVERIFY(refused(withLayer(1, [](QJsonObject& l) {
                            QJsonArray e;
                            for (int i = 0; i <= LayerEffect::kMaxPerLayer; ++i)
                                e.append(l["effects"].toArray()[0]);
                            l["effects"] = e;
                        }), "efeitos demais"));
        QVERIFY(refused(withLayer(1, [](QJsonObject& l) { l["effects"] = "muitos"; }), "efeitos não é lista"));
        QVERIFY(refused(withLayer(1, [](QJsonObject& l) { l["mask"] = "bogus"; }), "máscara desconhecida"));
        QVERIFY(refused(withLayer(2, [](QJsonObject& l) {
                            QJsonArray e = l["effects"].toArray();
                            QJsonObject x = e[0].toObject();
                            x.remove("seed");
                            e[0] = x;
                            l["effects"] = e;
                        }), "campo faltando"));
        // num arquivo v3 o campo não existe: é ignorado (não muda o que um v3 significa)
        QJsonObject v3 = QJsonDocument::fromJson(readAll(fixtureV3Path("timeline.flippad.json"))).object();
        QJsonArray scenes = v3["scenes"].toArray();
        QJsonObject scene = scenes[0].toObject();
        QJsonArray layers = scene["layers"].toArray();
        QJsonObject layer = layers[1].toObject();
        layer["effects"] = QJsonArray{QJsonObject{{"type", "gaussian"}, {"enabled", true}, {"radius", 3}}};
        layer["mask"] = "clip";
        layers[1] = layer;
        scene["layers"] = layers;
        scenes[0] = scene;
        v3["scenes"] = scenes;
        const LoadResult old = ProjectSerializer::fromJson(QJsonDocument(v3));
        QVERIFY2(old.ok(), qPrintable(old.error));
        QVERIFY(old.document->layerAt(1).effects.isEmpty());
        QCOMPARE(old.document->layerAt(1).mask, LayerMask::None);
    }

    void corruptedOrHostilePatchesAreRefused()
    {
        const QJsonObject root = QJsonDocument::fromJson(readAll(fixtureV2Path("pintura.flippad.json"))).object();
        const auto withPatch = [&](const std::function<void(QJsonObject&)>& edit) {
            QJsonObject copy = root;
            QJsonArray contents = copy["contents"].toArray();
            for (int i = 0; i < contents.size(); ++i) {
                QJsonObject c = contents[i].toObject();
                QJsonArray strokes = c["strokes"].toArray();
                for (int k = 0; k < strokes.size(); ++k) {
                    QJsonObject st = strokes[k].toObject();
                    if (!st.contains("patch"))
                        continue;
                    QJsonObject patch = st["patch"].toObject();
                    edit(patch);
                    st["patch"] = patch;
                    strokes.replace(k, st);
                    c["strokes"] = strokes;
                    contents.replace(i, c);
                    copy["contents"] = contents;
                    return ProjectSerializer::fromJson(QJsonDocument(copy));
                }
            }
            return LoadResult{};
        };
        // tamanho anunciado diferente (bomba de descompressão ou corte)
        QByteArray bomb = qCompress(QByteArray(64 * 1024 * 1024, '\0'));
        LoadResult r = withPatch([&](QJsonObject& p) { p["data"] = QString::fromLatin1(bomb.toBase64()); });
        QVERIFY(!r.ok() && r.error.contains(QStringLiteral("inconsistente")));
        r = withPatch([](QJsonObject& p) { p["w"] = 100000; });
        QVERIFY(!r.ok());
        r = withPatch([](QJsonObject& p) { p["data"] = QStringLiteral("@@@"); });
        QVERIFY(!r.ok());
        // pixel inválido (cor maior que o alfa, impossível em pré-multiplicado)
        r = withPatch([](QJsonObject& p) {
            const int n = p["w"].toInt() * p["h"].toInt();
            QByteArray raw(qsizetype(n) * 4, '\0');
            raw[0] = char(200); // azul 200 com alfa 0
            p["data"] = QString::fromLatin1(qCompress(raw).toBase64());
        });
        QVERIFY(!r.ok() && r.error.contains(QStringLiteral("inválido")));
        // remendo removido de uma mistura
        r = withPatch([](QJsonObject& p) { p = QJsonObject(); });
        QVERIFY(!r.ok());
    }

    // ------------------------------------------------------------------------------------------ v5 (V.3 fase 7)
    void theFrozenV5FixtureHasNotChanged()
    {
        QCOMPARE(sha256(fixtureV5Path("texto-audio.flippad.json")), kTextoAudioSha);
    }

    void theV5FixtureOpensWithTextAudioAndFontsIntact()
    {
        const LoadResult r = ProjectSerializer::load(fixtureV5Path("texto-audio.flippad.json"));
        QVERIFY2(r.ok(), qPrintable(r.error));
        const AnimationDocument& d = *r.document;
        const std::unique_ptr<AnimationDocument> built = buildTextAudioV5();
        const LayerId layer = d.layerAt(0).id;
        const QList<Stroke> f0 = d.frameAt(0).cel(layer)->strokes();
        QCOMPARE(f0.size(), 3);
        QVERIFY(f0[0].isText());
        QCOMPARE(f0[0].text, built->frameAt(0).cel(built->layerAt(0).id)->strokes()[0].text); // tudo: conteúdo, fonte, matriz, caixa...
        QCOMPARE(f0[1].brush.tool, ToolType::Brush); // a ordem ficou
        for (int i = 0; i < 3; ++i) {
            const Stroke& copy = d.frameAt(i).cel(layer)->strokes().last();
            QCOMPARE(copy.text.group, quint64(77));
            QCOMPARE(copy.text.transform.dx(), 10.0 + 5 * i);
        }
        QVERIFY(d.audio());
        QCOMPARE(*d.audio(), v5Audio());
        QCOMPARE(d.fonts().size(), 1); // só a fonte usada foi gravada
        QCOMPARE(d.fonts().first().family, QStringLiteral("FlipPad Editavel"));
        QCOMPARE(d.fonts().first().data, v5FontBytes());
    }

    void theV5WriterOutputIsStableForTheFrozenProject()
    {
        const LoadResult r = ProjectSerializer::load(fixtureV5Path("texto-audio.flippad.json"));
        QVERIFY2(r.ok(), qPrintable(r.error));
        const QJsonObject original = QJsonDocument::fromJson(readAll(fixtureV5Path("texto-audio.flippad.json"))).object();
        QCOMPARE(original.value("version").toInt(), 5);
        QVERIFY2(withoutGenerator(original) == withoutGenerator(ProjectSerializer::toJson(*r.document).object()),
                 "o gravador v5 mudou a forma do arquivo (mudança de forma exige uma versão nova)");
        QTemporaryDir dir;
        QString error;
        QVERIFY2(ProjectSerializer::save(*r.document, dir.filePath("copia.flippad.json"), &error), qPrintable(error));
        QVERIFY(withoutGenerator(QJsonDocument::fromJson(readAll(dir.filePath("copia.flippad.json"))).object()) == withoutGenerator(original));
    }

    void theV5TextRendersTheSameAfterReopening()
    {
        QFontDatabase::addApplicationFontFromData(v5FontBytes()); // o editor registra as fontes do projeto ao abrir
        const std::unique_ptr<AnimationDocument> built = buildTextAudioV5();
        const LoadResult r = ProjectSerializer::load(fixtureV5Path("texto-audio.flippad.json"));
        QVERIFY(r.ok());
        DrawingEngine e1(built.get()), e2(r.document.get());
        FrameRenderer r1(&e1), r2(&e2);
        for (int i = 0; i < 3; ++i) {
            const QImage a = r1.composeFrame(built->frameAt(i).id());
            QCOMPARE(r2.composeFrame(r.document->frameAt(i).id()), a);
        }
        // o texto girado está mesmo no quadro (pixels vermelhos perto de onde ele começa)
        const QImage f0 = r1.composeFrame(built->frameAt(0).id());
        int red = 0;
        for (int y = 15; y < 100; ++y)
            for (int x = 10; x < 110; ++x)
                red += qRed(f0.pixel(x, y)) > 180 && qGreen(f0.pixel(x, y)) < 140;
        QVERIFY2(red > 20, qPrintable(QString::number(red)));
    }

    void hostileV5DataIsRefused()
    {
        const QJsonObject good = QJsonDocument::fromJson(readAll(fixtureV5Path("texto-audio.flippad.json"))).object();
        QVERIFY(ProjectSerializer::fromJson(QJsonDocument(good)).ok());
        const auto textOf = [](QJsonObject root) {
            QJsonArray contents = root["contents"].toArray();
            return contents;
        };
        Q_UNUSED(textOf);
        // muda o objeto "text" do primeiro traço de texto (ou o próprio traço) e confere que o arquivo é recusado
        const auto withText = [&](const std::function<void(QJsonObject& stroke)>& edit) {
            QJsonObject root = good;
            QJsonArray contents = root["contents"].toArray();
            for (int c = 0; c < contents.size(); ++c) {
                QJsonObject content = contents[c].toObject();
                QJsonArray strokes = content["strokes"].toArray();
                for (int s = 0; s < strokes.size(); ++s) {
                    QJsonObject stroke = strokes[s].toObject();
                    if (stroke["tool"].toString() == QLatin1String("text")) {
                        edit(stroke);
                        strokes[s] = stroke;
                        content["strokes"] = strokes;
                        contents[c] = content;
                        root["contents"] = contents;
                        return root;
                    }
                }
            }
            return root;
        };
        const auto withAudio = [&](const std::function<void(QJsonObject& audio)>& edit) {
            QJsonObject root = good;
            QJsonArray scenes = root["scenes"].toArray();
            QJsonObject scene = scenes[0].toObject();
            QJsonObject audio = scene["audio"].toObject();
            edit(audio);
            scene["audio"] = audio;
            scenes[0] = scene;
            root["scenes"] = scenes;
            return root;
        };
        const auto setText = [](const char* key, const QJsonValue& v) {
            return [key, v](QJsonObject& stroke) { QJsonObject t = stroke["text"].toObject(); t[QLatin1String(key)] = v; stroke["text"] = t; };
        };
        const QList<QPair<QString, QJsonObject>> bad = {
            {"transform que não é semelhança", withText(setText("transform", QJsonArray{1, 0, 0, 2, 0, 0}))},
            {"escala absurda", withText(setText("transform", QJsonArray{1000, 0, 0, 1000, 0, 0}))},
            {"texto vazio", withText(setText("content", QString()))},
            {"tamanho zero", withText(setText("size", 0))},
            {"alinhamento desconhecido", withText(setText("align", "justify"))},
            {"cor inválida", withText(setText("color", "verde"))},
            {"caixa negativa", withText(setText("box", QJsonArray{0, 0, -5, 10}))},
            {"transform com NaN", withText(setText("transform", QJsonArray{1, 0, 0, 1, "x", 0}))},
            {"traço de texto sem o objeto", withText([](QJsonObject& s) { s.remove("text"); })},
            {"traço de texto com pontos", withText([](QJsonObject& s) { s["count"] = 1; s["points"] = QString::fromLatin1(QByteArray(20, 0).toBase64()); })},
            {"fim do áudio depois da duração", withAudio([](QJsonObject& a) { a["trimEndUs"] = a["durationUs"].toInteger() + 1; })},
            {"início depois do fim", withAudio([](QJsonObject& a) { a["trimStartUs"] = a["trimEndUs"]; })},
            {"formato de áudio desconhecido", withAudio([](QJsonObject& a) { a["format"] = "ogg"; })},
            {"volume acima de 200%", withAudio([](QJsonObject& a) { a["volume"] = 2.5; })},
            {"áudio em base64 quebrado", withAudio([](QJsonObject& a) { a["data"] = "@@@@"; })},
            {"forma de onda longa demais", withAudio([](QJsonObject& a) { a["peaks"] = QString::fromLatin1(QByteArray(100000, 'x').toBase64()); })},
            {"áudio sem dados", withAudio([](QJsonObject& a) { a["data"] = ""; })},
        };
        for (const auto& [why, root] : bad) {
            const LoadResult r = ProjectSerializer::fromJson(QJsonDocument(root));
            QVERIFY2(!r.ok(), qPrintable(why));
            QVERIFY2(!r.error.isEmpty(), qPrintable(why));
        }
        // fontes: base64 quebrado, família vazia, repetida
        QJsonObject fonts = good;
        QJsonArray list = fonts["fonts"].toArray();
        QJsonObject f = list[0].toObject();
        f["data"] = "!!";
        list[0] = f;
        fonts["fonts"] = list;
        QVERIFY(!ProjectSerializer::fromJson(QJsonDocument(fonts)).ok());
        list = good["fonts"].toArray();
        list.append(list[0]);
        fonts["fonts"] = list;
        QVERIFY(!ProjectSerializer::fromJson(QJsonDocument(fonts)).ok()); // família repetida
        // um arquivo que diz ser v4 não pode trazer texto nem áudio: o leitor v4 não conhece "text"
        QJsonObject asV4 = good;
        asV4["version"] = 4;
        const LoadResult v4 = ProjectSerializer::fromJson(QJsonDocument(asV4));
        QVERIFY(!v4.ok());
        QVERIFY2(v4.error.contains("text"), qPrintable(v4.error));
    }
};

QTEST_MAIN(TstCompat)
#include "tst_compat.moc"
