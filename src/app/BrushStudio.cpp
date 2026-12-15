// BrushController, parte 2 (Mega Update, Parte 2): a biblioteca nova — busca, coleções, descrição, prévia do traço,
// duplicar, restaurar um pincel — e os ajustes avançados — liga/desliga, curva de pressão, ponta de imagem (de fábrica ou
// PNG do usuário), linha viva — e o balde com 3 tipos. Separado só para manter cada arquivo legível; a classe é a mesma.
#include "app/BrushController.h"

#include <cmath>

#include <QFileInfo>
#include <QPainter>
#include <QQmlEngine>
#include <QQuickImageProvider>
#include <QUrl>
#include <QUrlQuery>

#include "app/StageController.h"
#include "drawing/BrushDabs.h"
#include "drawing/BrushTips.h"
#include "drawing/LineBoil.h"
#include "drawing/StrokeRenderer.h"

namespace flippad {

namespace {

using Scale = SliderControl::Scale;
using Format = SliderControl::Format;

struct CurvePreset {
    const char* id;
    const char* label;
    std::array<float, 4> points;
};
// curvas de sensibilidade prontas (Bézier de (0,0) a (1,1))
const CurvePreset kCurves[] = {
    {"linear", "Linear", {0.25f, 0.25f, 0.75f, 0.75f}},
    {"suave", "Leve (pouca força)", {0.1f, 0.6f, 0.4f, 0.95f}},
    {"firme", "Firme (mais força)", {0.6f, 0.05f, 0.9f, 0.4f}},
    {"s", "Em S", {0.55f, 0.05f, 0.45f, 0.95f}},
};

struct AnimSpec {
    const char* key;
    const char* label;
    double from, to;
    Format format;
};
const AnimSpec kAnimParams[] = {
    {"amount", "Intensidade (Boil Amount)", 0, 1, Format::Percent},
    {"every", "Frequência", 0, 12, Format::Frames},
    {"line", "Variação de espessura", 0, 1, Format::Percent},
    {"position", "Variação de posição", 0, 1, Format::Percent},
    {"edge", "Irregularidade das bordas", 0, 1, Format::Percent},
    {"randomness", "Aleatoriedade", 0, 1, Format::Percent},
    {"stability", "Estabilidade", 0, 1, Format::Percent},
    {"speed", "Velocidade da passagem", 0, 1, Format::Percent},
};

float StrokeAnimation::*animField(const QString& key)
{
    if (key == QLatin1String("amount")) return &StrokeAnimation::amount;
    if (key == QLatin1String("line")) return &StrokeAnimation::line;
    if (key == QLatin1String("position")) return &StrokeAnimation::position;
    if (key == QLatin1String("edge")) return &StrokeAnimation::edge;
    if (key == QLatin1String("randomness")) return &StrokeAnimation::randomness;
    if (key == QLatin1String("stability")) return &StrokeAnimation::stability;
    if (key == QLatin1String("speed")) return &StrokeAnimation::speed;
    return nullptr;
}

QString modeLabel(LineAnimation m)
{
    switch (m) {
    case LineAnimation::Static: return QObject::tr("Parada");
    case LineAnimation::HandDrawn: return QObject::tr("Feita à mão");
    case LineAnimation::LineBoil: return QObject::tr("Boil");
    case LineAnimation::Organic: return QObject::tr("Orgânica");
    case LineAnimation::Custom: return QObject::tr("Personalizada");
    }
    return {};
}

class BrushPreviewProvider : public QQuickImageProvider {
public:
    explicit BrushPreviewProvider(std::shared_ptr<BrushController::PreviewStore> store)
        : QQuickImageProvider(QQuickImageProvider::Image)
        , store_(std::move(store))
    {
    }
    QImage requestImage(const QString& id, QSize* size, const QSize& requested) override
    {
        // id = "<pincel>?f=<quadro>&r=<revisão>" (a revisão só existe para o QML pedir de novo)
        const int q = id.indexOf(QLatin1Char('?'));
        const QString presetId = QUrl::fromPercentEncoding((q < 0 ? id : id.left(q)).toUtf8());
        const QUrlQuery query(q < 0 ? QString() : id.mid(q + 1));
        const int frame = query.queryItemValue(QStringLiteral("f")).toInt();
        const QSize want = requested.isValid() && !requested.isEmpty() ? requested.boundedTo(QSize(480, 160)) : QSize(180, 54);
        if (presetId.startsWith(QLatin1String("tip:"))) { // a própria ponta de imagem, em tinta (escolha da ponta)
            const QImage mask = tips::mask(presetId.mid(4));
            QImage img(want.height(), want.height(), QImage::Format_ARGB32_Premultiplied);
            img.fill(Qt::transparent);
            if (!mask.isNull()) {
                QImage ink(mask.size(), QImage::Format_ARGB32_Premultiplied);
                for (int y = 0; y < mask.height(); ++y) {
                    QRgb* row = reinterpret_cast<QRgb*>(ink.scanLine(y));
                    for (int x = 0; x < mask.width(); ++x)
                        row[x] = qPremultiply(qRgba(0x2A, 0x2F, 0x45, mask.constScanLine(y)[x]));
                }
                QPainter p(&img);
                p.setRenderHint(QPainter::SmoothPixmapTransform);
                const QSize fit = ink.size().scaled(img.size() * 0.9, Qt::KeepAspectRatio);
                p.drawImage(QRect(QPoint((img.width() - fit.width()) / 2, (img.height() - fit.height()) / 2), fit), ink);
            }
            if (size)
                *size = img.size();
            return img;
        }
        BrushPreset preset;
        bool found = false;
        if (store_) {
            std::lock_guard lock(store_->mutex);
            const auto it = store_->presets.constFind(presetId);
            if (it != store_->presets.cend()) {
                preset = it.value();
                found = true;
            }
        }
        QImage img = found ? BrushController::renderPreview(preset, want, frame) : QImage(want, QImage::Format_ARGB32_Premultiplied);
        if (!found)
            img.fill(Qt::transparent);
        if (size)
            *size = img.size();
        return img;
    }

private:
    std::shared_ptr<BrushController::PreviewStore> store_;
};

} // namespace

// ------------------------------------------------------------------------------------------------------- prévia
void BrushController::installImageProvider(QQmlEngine* engine, BrushController* controller)
{
    engine->addImageProvider(QStringLiteral("brushpreview"), new BrushPreviewProvider(controller ? controller->previews_ : nullptr));
}

QImage BrushController::renderPreview(const BrushPreset& preset, QSize size, int frameIndex)
{
    QImage img(size.expandedTo(QSize(16, 8)), QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    const int w = img.width(), h = img.height();
    const bool smudge = preset.kind == BrushPreset::Kind::Smudge;
    if (smudge) { // listras para a mistura ter o que arrastar
        QPainter p(&img);
        for (int i = 0; i < 6; ++i)
            p.fillRect(QRect(i * w / 6, 0, w / 6 + 1, h), i % 2 ? QColor(60, 110, 220) : QColor(240, 140, 40));
    }
    Stroke s;
    s.brush = preset.settings;
    s.brush.color = QColor(0x2A, 0x2F, 0x45);
    s.brush.tool = smudge ? ToolType::Smudge : ToolType::Brush;
    const bool stampLike = !s.brush.tip.isEmpty();
    // o traço cabe na altura: pincéis grandes aparecem reduzidos (a forma e a textura continuam as deles)
    const float maxWidth = float(h) * (stampLike ? 0.55f : 0.36f);
    const float scale = s.brush.width > maxWidth ? maxWidth / s.brush.width : 1.f;
    s.brush.width = std::max(1.f, s.brush.width * scale);
    s.brush.taperStart *= scale;
    s.brush.taperEnd *= scale;
    const int n = 48;
    for (int i = 0; i <= n; ++i) {
        const double t = double(i) / n;
        double x, y;
        if (s.brush.blob) { // o Blob precisa fechar uma forma
            const double a = t * 2 * 3.14159265358979;
            x = w * 0.5 + std::cos(a) * w * 0.3;
            y = h * 0.5 + std::sin(a) * h * 0.3;
        } else {
            x = w * 0.08 + t * w * 0.84;
            y = h * 0.5 + std::sin(t * 2 * 3.14159265358979) * h * 0.18;
        }
        const float pressure = float(0.25 + 0.75 * std::sin(t * 3.14159265358979)); // sobe e desce: mostra a pressão
        s.points << StrokePoint{float(x), float(y), pressure, 0.f, 0.f};
    }
    if (smudge) {
        DabWalker walker(s.brush);
        Smudger smudger(s.brush);
        for (const StrokePoint& p : s.points)
            walker.add(p, [&](const Dab& d) { smudger.apply(img, QPoint(0, 0), img.rect(), d); });
        return img;
    }
    StrokeRenderer::replayAt(img, QPoint(0, 0), {boil::animate(s, frameIndex)});
    return img;
}

void BrushController::publishPreviews()
{
    std::lock_guard lock(previews_->mutex);
    previews_->presets.clear();
    for (const BrushPreset& p : library_.presets())
        previews_->presets.insert(p.id, p);
}

void BrushController::registerLibraryTips()
{
    for (const BrushPreset& p : library_.presets())
        if (!p.tipData.isEmpty() && !p.settings.tip.isEmpty())
            tips::registerEncoded(p.settings.tip, p.tipData, nullptr);
    publishPreviews();
}

// ------------------------------------------------------------------------------------------------------- biblioteca
void BrushController::setSearch(const QString& text)
{
    if (text == search_)
        return;
    search_ = text;
    emit searchChanged();
    ++revision_;
    emit libraryChanged();
}

QStringList BrushController::presetCollections() const
{
    return library_.collectionsOf(presetId());
}

QString BrushController::presetDescription() const
{
    const BrushPreset* p = presetFor(tool_);
    return p ? p->description : QString();
}

bool BrushController::presetCanReset() const
{
    return library_.isModified(presetId());
}

bool BrushController::presetIsDab() const
{
    const BrushPreset* p = presetFor(tool_);
    return p && p->settings.engine == BrushEngine::Dab;
}

QString BrushController::duplicatePreset(const QString& id)
{
    const QString copy = library_.duplicate(id);
    if (copy.isEmpty())
        return {};
    ++revision_;
    persistLibrary();
    emit libraryChanged();
    selectPreset(copy);
    setStatus(tr("Cópia criada em \"%1\": ajuste à vontade.").arg(BrushLibrary::kCustomCategory));
    return copy;
}

bool BrushController::resetPreset(const QString& id)
{
    if (!library_.resetPreset(id))
        return false;
    ++revision_;
    persistLibrary();
    rebuildParamControls();
    apply();
    emit libraryChanged();
    emit presetChanged();
    setStatus(tr("\"%1\" voltou ao padrão.").arg(library_.find(id)->name));
    return true;
}

bool BrushController::renamePreset(const QString& id, const QString& name)
{
    if (!library_.rename(id, name))
        return false;
    ++revision_;
    persistLibrary();
    emit libraryChanged();
    emit presetChanged();
    return true;
}

QString BrushController::createCollection(const QString& name)
{
    const QString created = library_.createCollection(name);
    if (created.isEmpty()) {
        setStatus(tr("Limite de %1 coleções.").arg(BrushLibrary::kMaxCollections));
        return {};
    }
    library_.setInCollection(created, presetId(), true); // já com o pincel atual
    ++revision_;
    persistLibrary();
    emit libraryChanged();
    setStatus(tr("Coleção \"%1\" criada com \"%2\".").arg(created, presetName()));
    return created;
}

bool BrushController::deleteCollection(const QString& name)
{
    if (!library_.removeCollection(name))
        return false;
    ++revision_;
    persistLibrary();
    emit libraryChanged();
    setStatus(tr("Coleção \"%1\" apagada (os pincéis continuam na biblioteca).").arg(name));
    return true;
}

bool BrushController::toggleInCollection(const QString& collection)
{
    const bool in = library_.collectionsOf(presetId()).contains(collection);
    if (!library_.setInCollection(collection, presetId(), !in))
        return false;
    ++revision_;
    persistLibrary();
    emit libraryChanged();
    return true;
}

// ------------------------------------------------------------------------------------------------------- ajustes
void BrushController::editCurrent(const std::function<void(BrushSettings&)>& change)
{
    const BrushPreset* current = presetFor(tool_);
    if (!current)
        return;
    BrushSettings s = current->settings;
    change(s);
    if (library_.update(current->id, s, current->stabilization)) {
        ++revision_;
        apply();
        persistLibrary();
        emit libraryChanged();
    }
}

QVariantList BrushController::toggles() const
{
    QVariantList out;
    const BrushPreset* p = presetFor(tool_);
    if (!p)
        return out;
    const auto add = [&](const char* key, const QString& label, bool on) {
        out << QVariantMap{{"key", QString::fromLatin1(key)}, {"label", label}, {"on", on}};
    };
    add("pressure", tr("Sensível à pressão"), p->settings.pressureSensitive);
    if (p->settings.engine == BrushEngine::Dab && p->kind == BrushPreset::Kind::Paint) {
        add("followPath", tr("Alinhar ao caminho"), p->settings.followPath);
        add("tiltAngle", tr("Ponta segue a inclinação"), p->settings.tiltAngle);
        add("blob", tr("Blob: encher a forma"), p->settings.blob);
    }
    return out;
}

void BrushController::setToggle(const QString& key, bool on)
{
    editCurrent([&](BrushSettings& b) {
        if (key == QLatin1String("pressure"))
            b.pressureSensitive = on;
        else if (key == QLatin1String("followPath"))
            b.followPath = on;
        else if (key == QLatin1String("tiltAngle"))
            b.tiltAngle = on;
        else if (key == QLatin1String("blob"))
            b.blob = on;
    });
}

QString BrushController::pressureCurve() const
{
    const BrushPreset* p = presetFor(tool_);
    if (!p || p->settings.linearPressure())
        return QStringLiteral("linear");
    for (const CurvePreset& c : kCurves)
        if (p->settings.pressureCurve == c.points)
            return QString::fromLatin1(c.id);
    return QStringLiteral("propria");
}

QVariantList BrushController::pressureCurves() const
{
    QVariantList out;
    for (const CurvePreset& c : kCurves)
        out << QVariantMap{{"id", QString::fromLatin1(c.id)}, {"label", tr(c.label)}};
    return out;
}

void BrushController::setPressureCurve(const QString& id)
{
    for (const CurvePreset& c : kCurves)
        if (id == QLatin1String(c.id))
            editCurrent([&](BrushSettings& b) { b.pressureCurve = c.points; });
}

QString BrushController::tip() const
{
    const BrushPreset* p = presetFor(tool_);
    return p ? p->settings.tip : QString();
}

QVariantList BrushController::tipChoices() const
{
    QVariantList out;
    out << QVariantMap{{"id", QString()}, {"name", tr("Forma do pincel")}, {"category", QString()}};
    for (const tips::TipInfo& t : tips::builtin())
        out << QVariantMap{{"id", t.id}, {"name", t.name}, {"category", t.category}};
    QSet<QString> mine; // as do usuário que algum pincel da biblioteca usa
    for (const BrushPreset& p : library_.presets())
        if (!p.settings.tip.isEmpty() && !tips::isBuiltin(p.settings.tip) && !mine.contains(p.settings.tip) && tips::known(p.settings.tip)) {
            mine.insert(p.settings.tip);
            out << QVariantMap{{"id", p.settings.tip}, {"name", tr("Minha ponta %1").arg(mine.size())}, {"category", tr("Minhas")}};
        }
    return out;
}

void BrushController::setTip(const QString& id)
{
    const BrushPreset* p = presetFor(tool_);
    if (!p || p->kind != BrushPreset::Kind::Paint || (!id.isEmpty() && !tips::known(id)))
        return;
    QByteArray data;
    if (!id.isEmpty() && !tips::isBuiltin(id))
        data = tips::encode(tips::mask(id)); // a imagem vai junto no pincel (exportar, outro aparelho)
    if (library_.setTip(p->id, id, data)) {
        if (!id.isEmpty() && p->settings.engine == BrushEngine::Classic) // ponta de imagem só no motor de carimbos
            editCurrent([](BrushSettings& b) { b.engine = BrushEngine::Dab; });
        ++revision_;
        apply();
        persistLibrary();
        rebuildParamControls();
        emit libraryChanged();
        emit presetChanged();
    }
}

bool BrushController::importTip(const QString& pathOrUrl)
{
    const QUrl url(pathOrUrl);
    const QString path = url.isLocalFile() ? url.toLocalFile() : pathOrUrl;
    QString error;
    const QString id = tips::addFile(path, &error);
    if (id.isEmpty()) {
        setStatus(tr("Não foi possível usar \"%1\" como ponta: %2").arg(QFileInfo(path).fileName(), error));
        return false;
    }
    const BrushPreset* p = presetFor(tool_);
    if (p && p->kind != BrushPreset::Kind::Paint)
        return false;
    if (p && p->builtin) { // os pincéis de fábrica continuam como eram: a ponta nova vai numa cópia
        const QString copy = library_.duplicate(p->id);
        selectPreset(copy);
    }
    setTip(id);
    setStatus(tr("Ponta \"%1\" no pincel \"%2\" (pinta na cor escolhida).").arg(QFileInfo(path).fileName(), presetName()));
    return true;
}

// ------------------------------------------------------------------------------------------------------- linha viva
QString BrushController::animationMode() const
{
    const BrushPreset* p = presetFor(tool_);
    return p ? lineAnimationName(p->settings.animation.mode) : QStringLiteral("static");
}

StrokeAnimation BrushController::currentAnimation() const
{
    const BrushPreset* p = presetFor(tool_);
    return p ? p->settings.animation : StrokeAnimation{};
}

QVariantList BrushController::animationModes() const
{
    QVariantList out;
    for (int i = 0; i <= int(LineAnimation::Custom); ++i)
        out << QVariantMap{{"id", lineAnimationName(LineAnimation(i))}, {"label", modeLabel(LineAnimation(i))}};
    return out;
}

void BrushController::setAnimationMode(const QString& mode)
{
    LineAnimation m;
    if (!lineAnimationFromName(mode, &m))
        return;
    editCurrent([&](BrushSettings& b) { b.animation = StrokeAnimation::preset(m, b.animation); });
    rebuildAnimationControls();
    emit presetChanged();
}

void BrushController::reseedAnimation()
{
    editCurrent([](BrushSettings& b) { b.animation.seed = b.animation.seed * 1664525u + 1013904223u; });
}

QVariantList BrushController::animationControls() const
{
    QVariantList out;
    for (const auto& c : animParams_)
        out << QVariant::fromValue(static_cast<QObject*>(c.get()));
    return out;
}

void BrushController::rebuildAnimationControls()
{
    for (auto& c : animParams_)
        c.release()->deleteLater();
    animParams_.clear();
    const BrushPreset* p = presetFor(tool_);
    if (!p || p->kind != BrushPreset::Kind::Paint || p->settings.animation.mode == LineAnimation::Static)
        return;
    for (const AnimSpec& spec : kAnimParams) {
        auto c = std::make_unique<SliderControl>(QString::fromLatin1(spec.key), tr(spec.label), spec.from, spec.to, Scale::Linear, spec.format);
        c->setGroup(tr("Linha viva"));
        const StrokeAnimation& a = p->settings.animation;
        c->setValue(spec.format == Format::Frames ? double(a.every) : double(a.*animField(c->key())));
        connect(c.get(), &SliderControl::edited, this, [this, key = c->key()](double v) {
            editCurrent([&](BrushSettings& b) {
                if (key == QLatin1String("every"))
                    b.animation.every = int(std::lround(v));
                else if (float StrokeAnimation::*f = animField(key))
                    b.animation.*f = float(v);
                b.animation.mode = LineAnimation::Custom; // mexer num parâmetro = personalizada
            });
        });
        animParams_.push_back(std::move(c));
    }
}

// ------------------------------------------------------------------------------------------------------- balde
QVariantList BrushController::fillModes() const
{
    return {QVariantMap{{"id", "region"}, {"label", tr("Normal")}, {"note", tr("a região da camada atual")}},
            QVariantMap{{"id", "gaps"}, {"label", tr("Fecha falhas")}, {"note", tr("não vaza por buracos pequenos nas linhas")}},
            QVariantMap{{"id", "all"}, {"label", tr("Todas as camadas")}, {"note", tr("linhas numa camada, cor nesta")}}};
}

void BrushController::setFillMode(const QString& mode)
{
    if (mode == fillMode_ || (mode != QLatin1String("region") && mode != QLatin1String("gaps") && mode != QLatin1String("all")))
        return;
    fillMode_ = mode;
    emit fillChanged();
}

bool BrushController::fillAtStage(QPointF stagePoint, const QColor& color)
{
    if (!editor_->engine() || editor_->isBusy() || editor_->isPlaying())
        return false;
    const DrawingEngine::FillMode mode = fillMode_ == QLatin1String("gaps") ? DrawingEngine::FillMode::CloseGaps
                                         : fillMode_ == QLatin1String("all") ? DrawingEngine::FillMode::AllLayers
                                                                            : DrawingEngine::FillMode::Region;
    const bool ok = editor_->engine()->fillAt(stagePoint, color, int(std::lround(fillTolerance_->value())), mode,
                                              int(std::lround(fillGap_->value())));
    if (!ok)
        setStatus(tr("Nada para preencher aqui (ou a camada está bloqueada/oculta)."));
    return ok;
}

} // namespace flippad
