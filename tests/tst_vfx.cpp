// Mega Update, Parte 2 — efeitos (VFX): cada filtro novo (determinístico, dentro dos limites, visível), as chaves de
// animação (keyframes) e os efeitos animados no quadro certo, o cache por fase, o arquivo (ida e volta e recusa de valores
// fora da faixa), a exportação, a interface de chaves (com desfazer), gravar definitivamente e a linha viva aplicada a
// desenhos prontos (só na seleção) e convertida em desenhos editáveis.
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QTemporaryDir>
#include <QtTest>

#include "app/EditorController.h"
#include "app/EffectCatalog.h"
#include "app/SelectionController.h"
#include "app/StageController.h"
#include "app/TimelineController.h"
#include "domain/Effects.h"
#include "drawing/Filters.h"
#include "drawing/LineBoil.h"
#include "export/FrameExporter.h"
#include "history/Commands.h"
#include "persistence/ProjectSerializer.h"
#include "rendering/FrameRenderer.h"

using namespace flippad;

namespace {
AnimationSettings canvas(int w = 160, int h = 100)
{
    AnimationSettings s;
    s.canvasWidth = w;
    s.canvasHeight = h;
    return s;
}

InputSample sample(double x, double y)
{
    InputSample s;
    s.position = QPointF(x, y);
    return s;
}

void line(EditorController& c, QPointF a, QPointF b, float width = 6, QColor color = QColor(20, 20, 20))
{
    c.setBrushWidth(width);
    c.setBrushColor(color);
    c.engine()->beginStroke(sample(a.x(), a.y()));
    for (int i = 1; i <= 10; ++i)
        c.engine()->addSample(sample(a.x() + (b.x() - a.x()) * i / 10.0, a.y() + (b.y() - a.y()) * i / 10.0));
    c.engine()->endStroke();
}

QImage celImage(EditorController& c, FrameId f, LayerId l, const QRect& area)
{
    QImage img(area.size(), QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    const CelRaster r = c.engine()->celRaster(f, l);
    if (!r.isNull()) {
        QPainter p(&img);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.drawImage(r.origin - area.topLeft(), r.image);
    }
    return img;
}

// uma imagem de teste com cores, transparência parcial e bordas
QImage sampleImage()
{
    QImage img(96, 64, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(QColor(220, 60, 40));
    p.setPen(Qt::NoPen);
    p.drawEllipse(QRectF(10, 10, 36, 36));
    p.setPen(QPen(QColor(40, 90, 200), 5));
    p.drawLine(QPointF(50, 50), QPointF(90, 12));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(30, 160, 90, 120));
    p.drawRect(QRectF(56, 30, 30, 26));
    return img;
}

bool premultipliedOk(const QImage& img)
{
    for (int y = 0; y < img.height(); ++y) {
        const QRgb* row = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            const int a = qAlpha(row[x]);
            if (qRed(row[x]) > a || qGreen(row[x]) > a || qBlue(row[x]) > a)
                return false;
        }
    }
    return true;
}

int differing(const QImage& a, const QImage& b, int tolerance = 0)
{
    int n = 0;
    for (int y = 0; y < a.height(); ++y)
        for (int x = 0; x < a.width(); ++x) {
            const QRgb p = a.pixel(x, y), q = b.pixel(x, y);
            n += std::abs(qRed(p) - qRed(q)) > tolerance || std::abs(qGreen(p) - qGreen(q)) > tolerance ||
                 std::abs(qBlue(p) - qBlue(q)) > tolerance || std::abs(qAlpha(p) - qAlpha(q)) > tolerance;
        }
    return n;
}

QImage applied(const LayerEffect& e)
{
    QImage img = sampleImage();
    filters::apply(img, QPoint(0, 0), e, 1.0);
    return img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

struct Rig {
    QTemporaryDir dir;
    EditorController editor{canvas(), 3};
    StageController stage{&editor, dir.filePath(QStringLiteral("interface.ini"))};
    TimelineController timeline{&editor, dir.filePath(QStringLiteral("timeline.ini"))};
    SelectionController sel{&editor, &stage};
    Rig() { sel.setTimeline(&timeline); }
    AnimationDocument* doc() { return editor.document(); }
    QRect area() const { return editor.engine()->workspaceRect(); }
    void drag(QPointF a, QPointF b)
    {
        stage.selectTool(QStringLiteral("select"));
        sel.setMode(QStringLiteral("rect"));
        sel.pointer(StageViewport::EditPress, a, 0);
        for (int i = 1; i <= 5; ++i)
            sel.pointer(StageViewport::EditDrag, a + (b - a) * (i / 5.0), 0);
        sel.pointer(StageViewport::EditRelease, b, 0);
    }
    void setEffects(const QList<LayerEffect>& effects)
    {
        const Layer before = doc()->layerAt(doc()->currentLayerIndex());
        Layer after = before;
        after.effects = effects;
        editor.undoStack()->push(std::make_unique<UpdateLayerCommand>(doc(), before.id, before, after, QStringLiteral("efeitos")));
    }
    // o mesmo desenho exposto nos 3 quadros
    void share()
    {
        const CelPtr c = doc()->cel(doc()->frameAt(0).id(), doc()->currentLayerId());
        for (int i = 1; i < doc()->frameCount(); ++i)
            doc()->setCel(doc()->frameAt(i).id(), doc()->currentLayerId(), c);
    }
};
} // namespace

class TstVfx : public QObject {
    Q_OBJECT
private slots:
    void everyEffectIsDeterministicBoundedAndVisible()
    {
        const QImage original = sampleImage();
        for (EffectType t : effectui::types()) {
            const QString name = effectTypeName(t);
            bool visible = false;
            for (int f = 0; f < 12 && !visible; ++f) {
                const LayerEffect e = effectAt(effectui::defaults(t), f);
                const QImage a = applied(e);
                const QImage b = applied(e);
                QVERIFY2(a == b, qPrintable(name + QStringLiteral(" não é determinístico")));
                QCOMPARE(a.size(), original.size());
                QVERIFY2(premultipliedOk(a), qPrintable(name + QStringLiteral(" saiu da faixa (pré-multiplicado)")));
                visible = differing(a, original) > 20;
            }
            QVERIFY2(visible, qPrintable(name + QStringLiteral(" não muda a imagem com os valores iniciais")));
        }
    }

    void transparentAndTinyImagesAreSafe()
    {
        for (EffectType t : effectui::types()) {
            for (const QSize size : {QSize(1, 1), QSize(3, 40), QSize(64, 64)}) {
                QImage img(size, QImage::Format_ARGB32_Premultiplied);
                img.fill(Qt::transparent);
                LayerEffect e = effectAt(effectui::defaults(t), 3);
                filters::apply(img, QPoint(-7, 11), e, 0.5);
                QCOMPARE(img.size(), size);
                QVERIFY(premultipliedOk(img.convertToFormat(QImage::Format_ARGB32_Premultiplied)));
            }
        }
    }

    void keysInterpolateWithTheirEases()
    {
        LayerEffect e = effectui::defaults(EffectType::GaussianBlur);
        const auto key = [](int frame, float radius, EffectKey::Ease ease) {
            EffectKey k;
            k.frame = frame;
            LayerEffect v;
            v.radius = radius;
            k.values = v.values();
            k.ease = ease;
            return k;
        };
        e.keys = {key(0, 2, EffectKey::Ease::Linear), key(10, 12, EffectKey::Ease::Smooth), key(20, 4, EffectKey::Ease::Hold),
                  key(30, 8, EffectKey::Ease::Linear)};
        QCOMPARE(effectAt(e, -3).radius, 2.f);
        QCOMPARE(effectAt(e, 0).radius, 2.f);
        QCOMPARE(effectAt(e, 5).radius, 7.f);             // linear
        QCOMPARE(effectAt(e, 15).radius, 8.f);            // suave, no meio
        QVERIFY(std::abs(effectAt(e, 12).radius - 11.168f) < 1e-3f); // suave perto do começo anda devagar
        QCOMPARE(effectAt(e, 25).radius, 4.f);            // manter
        QCOMPARE(effectAt(e, 30).radius, 8.f);
        QCOMPARE(effectAt(e, 99).radius, 8.f);
        QVERIFY(effectAt(e, 5).keys.isEmpty());           // o avaliado não carrega chaves
        QVERIFY(effectVaries(e));
        e.enabled = false;
        QVERIFY(!effectVaries(e));
        QVERIFY(!effectVaries(effectui::defaults(EffectType::GaussianBlur)));
    }

    void animatedEffectsFollowTheFrame()
    {
        LayerEffect pulse = effectui::defaults(EffectType::Pulse);
        pulse.amount = 1.f;
        pulse.period = 8;
        QCOMPARE(effectAt(pulse, 0).amount, 0.5f);
        QCOMPARE(effectAt(pulse, 2).amount, 1.f);
        QCOMPARE(effectAt(pulse, 6).amount, 0.f);
        QCOMPARE(effectAt(pulse, 8).amount, 0.5f);

        LayerEffect cycle = effectui::defaults(EffectType::ColorCycle);
        cycle.hue = 0;
        cycle.period = 4;
        QCOMPARE(effectAt(cycle, 1).hue, 90.f);
        QCOMPARE(effectAt(cycle, 2).hue, 180.f);
        QCOMPARE(effectAt(cycle, 3).hue, -90.f);
        QCOMPARE(effectAt(cycle, 4).hue, 0.f);

        LayerEffect shake = effectui::defaults(EffectType::Shake);
        shake.period = 3;
        QCOMPARE(effectAt(shake, 0).time, 0);
        QCOMPARE(effectAt(shake, 2).time, 0);
        QCOMPARE(effectAt(shake, 3).time, 1);
        QVERIFY(applied(effectAt(shake, 0)) == applied(effectAt(shake, 2)));
        QVERIFY(applied(effectAt(shake, 0)) != applied(effectAt(shake, 3)));

        LayerEffect boil = effectui::defaults(EffectType::LineBoil);
        QVERIFY(effectVaries(boil));
        QCOMPARE(effectAt(boil, 5).time, boil.boil.canonicalFrame(5));
    }

    void cacheKeysSeparateEveryPhase()
    {
        LayerEffect pulse = effectui::defaults(EffectType::Pulse);
        pulse.period = 8;
        QVERIFY(filters::keyOf(effectAt(pulse, 0)) != filters::keyOf(effectAt(pulse, 2)));
        QCOMPARE(filters::keyOf(effectAt(pulse, 0)), filters::keyOf(effectAt(pulse, 8))); // mesma fase: reaproveita
        LayerEffect flicker = effectui::defaults(EffectType::Flicker);
        flicker.period = 2;
        QCOMPARE(filters::keyOf(effectAt(flicker, 4)), filters::keyOf(effectAt(flicker, 5)));
        QVERIFY(filters::keyOf(effectAt(flicker, 4)) != filters::keyOf(effectAt(flicker, 6)));
        LayerEffect outline = effectui::defaults(EffectType::CartoonOutline);
        LayerEffect white = outline;
        white.color = 0xffffffff;
        QVERIFY(filters::keyOf(outline) != filters::keyOf(white));
    }

    void effectsSurviveSaveAndReopen()
    {
        Rig r;
        line(r.editor, QPointF(20, 30), QPointF(120, 70));
        QList<LayerEffect> chain;
        for (EffectType t : effectui::types()) {
            if (chain.size() == LayerEffect::kMaxPerLayer)
                break;
            LayerEffect e = effectui::defaults(t);
            e.seed = 77u + quint32(chain.size());
            chain << e;
        }
        chain[1].keys = {EffectKey{0, chain[1].values(), EffectKey::Ease::Hold}, EffectKey{2, chain[1].values(), EffectKey::Ease::Linear}};
        chain[1].keys[1].values[5] = -0.5f; // contraste negativo na segunda chave
        r.setEffects(chain);
        QList<LayerEffect> animatedChain;
        for (EffectType t : {EffectType::CartoonOutline, EffectType::Pulse, EffectType::ColorCycle, EffectType::Shake, EffectType::Flicker,
                             EffectType::LineBoil, EffectType::FilmGrain, EffectType::Halftone}) {
            LayerEffect e = effectui::defaults(t);
            e.period = 7;
            e.color = 0xff2f5fb3;
            e.boil.seed = 1234u;
            e.boil.stability = 0.25f;
            animatedChain << e;
        }
        const LayerId second = r.doc()->layerAt(1).id;
        {
            const Layer before = *r.doc()->layerById(second);
            Layer after = before;
            after.effects = animatedChain;
            r.editor.undoStack()->push(std::make_unique<UpdateLayerCommand>(r.doc(), second, before, after, QStringLiteral("x")));
        }
        QString error;
        const QString path = r.dir.filePath(QStringLiteral("vfx.flipad"));
        QVERIFY2(ProjectSerializer::save(*r.doc(), path, &error), qPrintable(error));
        LoadResult loaded = ProjectSerializer::load(path);
        QVERIFY2(loaded.ok(), qPrintable(loaded.error));
        const Layer* a = loaded.document->layerById(r.doc()->currentLayerId());
        const Layer* b = loaded.document->layerById(second);
        QVERIFY(a && b);
        QCOMPARE(a->effects.size(), chain.size());
        for (qsizetype i = 0; i < chain.size(); ++i) {
            // cada tipo guarda só o que usa (a semente do ruído não vai num efeito de cor): compara o que muda a imagem
            QCOMPARE(a->effects[i].type, chain[i].type);
            QCOMPARE(a->effects[i].keys, chain[i].keys);
            for (int f : {0, 1, 2, 5})
                QVERIFY2(filters::keyOf(effectAt(a->effects[i], f)) == filters::keyOf(effectAt(chain[i], f)),
                         qPrintable(effectTypeName(chain[i].type)));
        }
        QCOMPARE(b->effects.size(), animatedChain.size());
        for (qsizetype i = 0; i < animatedChain.size(); ++i) {
            // cada tipo guarda só o que usa: compara o que faz diferença na imagem
            QCOMPARE(filters::keyOf(effectAt(b->effects[i], 9)), filters::keyOf(effectAt(animatedChain[i], 9)));
        }
    }

    void outOfRangeValuesAreRefused()
    {
        Rig r;
        line(r.editor, QPointF(20, 30), QPointF(120, 70));
        LayerEffect key = effectui::defaults(EffectType::Opacity);
        key.keys = {EffectKey{0, key.values(), EffectKey::Ease::Smooth}};
        r.setEffects({effectui::defaults(EffectType::SoftGlow), key});
        const QJsonObject json = ProjectSerializer::toJson(*r.doc()).object();
        QVERIFY(ProjectSerializer::fromJson(QJsonDocument(json)).ok());
        const auto broken = [&](const std::function<void(QJsonObject&)>& change) {
            QJsonObject root = json;
            QJsonArray scenes = root.value(QStringLiteral("scenes")).toArray();
            QJsonObject scene = scenes.first().toObject();
            QJsonArray layers = scene.value(QStringLiteral("layers")).toArray();
            for (qsizetype i = 0; i < layers.size(); ++i) {
                QJsonObject l = layers[i].toObject();
                QJsonArray effects = l.value(QStringLiteral("effects")).toArray();
                if (effects.isEmpty())
                    continue;
                QJsonObject e = effects[effects.size() - 1].toObject();
                change(e);
                effects[effects.size() - 1] = e;
                l.insert(QStringLiteral("effects"), effects);
                layers[i] = l;
            }
            scene.insert(QStringLiteral("layers"), layers);
            scenes[0] = scene;
            root.insert(QStringLiteral("scenes"), scenes);
            return ProjectSerializer::fromJson(QJsonDocument(root));
        };
        QVERIFY(json.value(QStringLiteral("scenes")).isArray());
        LoadResult bad = broken([](QJsonObject& e) { e.insert(QStringLiteral("opacity"), 3.0); });
        QVERIFY(!bad.ok());
        QVERIFY2(bad.error.contains(QStringLiteral("opacity")), qPrintable(bad.error));
        bad = broken([](QJsonObject& e) {
            QJsonArray keys = e.value(QStringLiteral("keys")).toArray();
            keys.append(keys.first()); // a mesma chave duas vezes
            e.insert(QStringLiteral("keys"), keys);
        });
        QVERIFY(!bad.ok());
        bad = broken([](QJsonObject& e) { e.insert(QStringLiteral("type"), QStringLiteral("hologram")); });
        QVERIFY(!bad.ok());
    }

    void exportRendersEachFrameWithItsPhase()
    {
        Rig r;
        line(r.editor, QPointF(20, 30), QPointF(120, 70), 10, QColor(200, 40, 40));
        r.share();
        LayerEffect pulse = effectui::defaults(EffectType::Pulse);
        pulse.period = 4; // quadros 0, 1, 2: brilho 50%, 100%, 50%
        r.setEffects({pulse});
        const OfflineRenderer offline(r.doc()->settings(), r.doc()->scene());
        const QImage f0 = offline.render(0, false);
        const QImage f1 = offline.render(1, false);
        const QImage f2 = offline.render(2, false);
        QVERIFY(f0 != f1);
        QCOMPARE(f0, f2); // mesma fase
        QCOMPARE(offline.render(1, false), f1);
        // as miniaturas da linha do tempo também seguem o quadro
        FrameRenderer* view = r.editor.renderer();
        QVERIFY(view->frameThumbnail(r.doc()->frameAt(0).id(), 80) != view->frameThumbnail(r.doc()->frameAt(1).id(), 80));
    }

    // O painel reconhece os ajustes pelo endereço: os do efeito anterior existem até ele receber os novos (como nos pincéis).
    void theOldControlsOutliveTheEffectSwitch()
    {
        Rig r;
        line(r.editor, QPointF(20, 30), QPointF(120, 70));
        QVERIFY(r.sel.beginFilter(QStringLiteral("gaussian")));
        const QStringList types = r.sel.filterTypes();
        QVERIFY(types.size() > 3);
        QList<QPointer<QObject>> old;
        int told = 0, gone = 0;
        connect(&r.sel, &SelectionController::filterChanged, this, [&] {
            ++told;
            for (const QPointer<QObject>& c : std::as_const(old))
                gone += c.isNull();
        });
        const auto remember = [&] {
            old.clear();
            for (const QVariant& c : r.sel.filterControls())
                old << c.value<QObject*>();
        };
        for (const QString& type : types) {
            remember();
            QVERIFY(!old.isEmpty());
            const bool already = type == r.sel.filterType();
            told = 0;
            r.sel.setFilterType(type);
            QCOMPARE(told, already ? 0 : 1);
        }
        remember();
        r.sel.cancelFilter();
        QVERIFY(r.sel.filterControls().isEmpty());
        QCOMPARE(gone, 0);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        for (const QPointer<QObject>& c : std::as_const(old))
            QVERIFY(c.isNull()); // e não ficam esquecidos na memória
    }

    void theEffectPanelRecordsKeysAndUndoes()
    {
        Rig r;
        line(r.editor, QPointF(20, 30), QPointF(120, 70));
        QVERIFY(r.sel.beginFilter(QStringLiteral("gaussian")));
        QVERIFY(r.sel.confirmFilter());
        QCOMPARE(r.sel.layerEffects().size(), 1);
        QVERIFY(r.sel.editLayerEffect(0));
        QCOMPARE(r.sel.editingEffect(), 0);
        QVERIFY(r.sel.filterKeyable());
        QVERIFY(r.sel.recordKey()); // quadro 1
        QCOMPARE(r.sel.filterKeys().size(), 1);
        QVERIFY(r.sel.keyHere());
        r.editor.selectFrame(2);
        QVERIFY(!r.sel.keyHere());
        auto* radius = qobject_cast<SliderControl*>(r.sel.filterControls().value(0).value<QObject*>());
        QVERIFY(radius);
        emit radius->edited(12.0); // animado: mexer no valor grava a chave deste quadro
        QCOMPARE(r.sel.filterKeys().size(), 2);
        QVERIFY(r.sel.keyHere());
        r.sel.setKeyEase(QStringLiteral("hold"));
        QCOMPARE(r.sel.keyEase(), QStringLiteral("hold"));
        r.editor.selectFrame(0);
        QCOMPARE(radius->value(), 3.0); // os controles mostram o valor do quadro
        QVERIFY(r.sel.confirmFilter());
        const Layer& layer = r.doc()->layerAt(r.doc()->currentLayerIndex());
        QCOMPARE(layer.effects.size(), 1);
        QCOMPARE(layer.effects[0].keys.size(), 2);
        QCOMPARE(effectAt(layer.effects[0], 2).radius, 12.f);
        QCOMPARE(effectAt(layer.effects[0], 1).radius, 7.5f); // linear entre 3 e 12 (a ease fica na chave de antes)
        r.editor.undoStack()->undo();
        QVERIFY(r.doc()->layerAt(r.doc()->currentLayerIndex()).effects[0].keys.isEmpty());
        r.editor.undoStack()->redo();
        QCOMPARE(r.doc()->layerAt(r.doc()->currentLayerIndex()).effects[0].keys.size(), 2);
        // tirar a animação deixa o valor do quadro atual
        QVERIFY(r.sel.editLayerEffect(0));
        r.editor.selectFrame(2);
        r.sel.clearKeys();
        QVERIFY(r.sel.filterKeys().isEmpty());
        QCOMPARE(r.sel.draftEffect().radius, 12.f);
        r.sel.cancelFilter();
        QCOMPARE(r.doc()->layerAt(r.doc()->currentLayerIndex()).effects[0].keys.size(), 2); // cancelar não grava

        // efeitos animados não vão para a seleção (lá o filtro vira pixels de um quadro só)
        r.drag(QPointF(10, 10), QPointF(80, 80));
        QVERIFY(r.sel.hasSelection());
        QVERIFY(r.sel.beginFilter(QStringLiteral("pulse")));
        QCOMPARE(r.sel.filterTarget(), QStringLiteral("layer"));
        r.sel.setFilterTarget(QStringLiteral("selection"));
        QCOMPARE(r.sel.filterTarget(), QStringLiteral("layer"));
        r.sel.setFilterType(QStringLiteral("grain"));
        r.sel.setFilterTarget(QStringLiteral("selection"));
        QCOMPARE(r.sel.filterTarget(), QStringLiteral("selection"));
        r.sel.cancelFilter();
    }

    void bakingVaryingEffectsGivesEachFrameItsOwnDrawing()
    {
        Rig r;
        line(r.editor, QPointF(20, 30), QPointF(120, 70), 10, QColor(200, 40, 40));
        r.share();
        const LayerId layer = r.doc()->currentLayerId();
        LayerEffect pulse = effectui::defaults(EffectType::Pulse);
        pulse.period = 4;
        r.setEffects({pulse});
        const OfflineRenderer before(r.doc()->settings(), r.doc()->scene());
        QVERIFY(r.sel.bakeLayerEffects());
        QVERIFY(r.doc()->layerAt(r.doc()->currentLayerIndex()).effects.isEmpty());
        const CelPtr c0 = r.doc()->cel(r.doc()->frameAt(0).id(), layer);
        const CelPtr c1 = r.doc()->cel(r.doc()->frameAt(1).id(), layer);
        QVERIFY(c0 && c1 && c0 != c1);
        const OfflineRenderer after(r.doc()->settings(), r.doc()->scene());
        for (int i = 0; i < 3; ++i) { // gravado = o que se via
            const int n = differing(after.render(i, false), before.render(i, false), 2);
            QVERIFY2(n < 40, qPrintable(QStringLiteral("quadro %1: %2 pixels diferentes").arg(i).arg(n)));
        }
        // um efeito parado continua gravando cada desenho compartilhado uma vez só
        r.editor.undoStack()->undo();
        r.setEffects({effectui::defaults(EffectType::Contrast)});
        QVERIFY(r.sel.bakeLayerEffects());
        QCOMPARE(r.doc()->cel(r.doc()->frameAt(0).id(), layer), r.doc()->cel(r.doc()->frameAt(1).id(), layer));
    }

    void lineAnimationAppliesOnlyInsideTheSelection()
    {
        Rig r;
        line(r.editor, QPointF(20, 20), QPointF(40, 80));   // à esquerda
        line(r.editor, QPointF(110, 20), QPointF(140, 80)); // à direita
        r.drag(QPointF(5, 5), QPointF(60, 95));
        QVERIFY(r.sel.hasSelection());
        const StrokeAnimation boil = StrokeAnimation::preset(LineAnimation::LineBoil);
        QCOMPARE(r.sel.applyLineAnimation(boil), 1);
        const CelPtr cel = r.doc()->cel(r.doc()->currentFrameId(), r.doc()->currentLayerId());
        QCOMPARE(cel->strokes().size(), 2);
        QVERIFY(cel->strokes()[0].isAnimated());
        QVERIFY(!cel->strokes()[1].isAnimated());
        QCOMPARE(r.sel.applyLineAnimation(boil), 0); // nada muda: nada a desfazer
        r.editor.undoStack()->undo();
        QVERIFY(!r.doc()->cel(r.doc()->currentFrameId(), r.doc()->currentLayerId())->isAnimated());
        r.sel.clear();
        QCOMPARE(r.sel.applyLineAnimation(boil), 2); // sem seleção: o desenho inteiro
        QCOMPARE(r.sel.applyLineAnimation(StrokeAnimation{}), 2); // parar a linha viva
        QVERIFY(!r.doc()->cel(r.doc()->currentFrameId(), r.doc()->currentLayerId())->isAnimated());
    }

    void convertingLineBoilKeepsWhatWasOnScreen()
    {
        Rig r;
        line(r.editor, QPointF(20, 30), QPointF(140, 60), 8);
        StrokeAnimation boil = StrokeAnimation::preset(LineAnimation::LineBoil);
        boil.every = 1;
        QCOMPARE(r.sel.applyLineAnimation(boil), 1);
        r.share();
        const LayerId layer = r.doc()->currentLayerId();
        QList<QImage> shown;
        for (int i = 0; i < 3; ++i)
            shown << celImage(r.editor, r.doc()->frameAt(i).id(), layer, r.area());
        QVERIFY(shown[0] != shown[1]); // a linha se move
        r.timeline.selectRange(0, 2);
        r.sel.setAllSelectedFrames(true);
        QCOMPARE(r.sel.convertLineAnimation(), 3);
        for (int i = 0; i < 3; ++i) {
            const CelPtr c = r.doc()->cel(r.doc()->frameAt(i).id(), layer);
            QVERIFY(c && !c->isAnimated()); // parado e editável
            QVERIFY2(differing(celImage(r.editor, r.doc()->frameAt(i).id(), layer, r.area()), shown[i]) < 25,
                     qPrintable(QStringLiteral("quadro %1").arg(i)));
        }
        QVERIFY(r.doc()->cel(r.doc()->frameAt(0).id(), layer) != r.doc()->cel(r.doc()->frameAt(1).id(), layer));
        r.editor.undoStack()->undo();
        QVERIFY(r.doc()->cel(r.doc()->frameAt(0).id(), layer)->isAnimated());
    }
};

QTEST_MAIN(TstVfx)
#include "tst_vfx.moc"
