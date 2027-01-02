// BrushController, parte 2 (Mega Update, Parte 2): a biblioteca nova — busca, coleções, descrição, prévia do traço,
// duplicar, restaurar um pincel — e os ajustes avançados — liga/desliga, curva de pressão, ponta de imagem (de fábrica ou
// PNG do usuário), linha viva — e o balde com 3 tipos. Separado só para manter cada arquivo legível; a classe é a mesma.
#include "app/BrushController.h"

#include <cmath>

#include <QFileInfo>
#include <QPainter>
#include <QQmlEngine>
#include <QQuickImageProvider>
#include <QThreadPool>
#include <QUrl>
#include <QUrlQuery>

#include "app/StageController.h"
#include "domain/Language.h"
#include "drawing/BrushDabs.h"
#include "drawing/BrushTips.h"
#include "drawing/LineBoil.h"
#include "drawing/StrokeRenderer.h"
#include "materials/Material.h"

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
// idiomas: textos desta tabela
const CurvePreset kCurves[] = {
    {"linear", "Linear", {0.25f, 0.25f, 0.75f, 0.75f}},
    {"suave", "Leve (pouca força)", {0.1f, 0.6f, 0.4f, 0.95f}},
    {"firme", "Firme (mais força)", {0.6f, 0.05f, 0.9f, 0.4f}},
    {"s", "Em S", {0.55f, 0.05f, 0.45f, 0.95f}},
};
// idiomas: fim

struct AnimSpec {
    const char* key;
    const char* label;
    double from, to;
    Format format;
};
// idiomas: textos desta tabela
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
// idiomas: fim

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

// Os ajustes de um material; cada um só aparece nos materiais que o usam (Material::controls).
struct MaterialSpec {
    quint32 control;
    const char* key;
    const char* label;
    double from, to;
    Format format;
    const char* group;
    float MaterialSettings::*field; // nulo = camadas (inteiro)
};
// idiomas: textos desta tabela
const MaterialSpec kMaterialParams[] = {
    {materials::ControlTexture, "matTexture", "Textura", 0, 1, Format::Percent, "Material", &MaterialSettings::texture},
    {materials::ControlGrain, "matGrain", "Granulação", 0, 1, Format::Percent, "Material", &MaterialSettings::grain},
    {materials::ControlFibers, "matFibers", "Densidade das fibras", 0, 1, Format::Percent, "Material", &MaterialSettings::fibers},
    {materials::ControlCrease, "matCrease", "Intensidade dos vincos", 0, 1, Format::Percent, "Material", &MaterialSettings::crease},
    {materials::ControlRelief, "matRelief", "Relevo e espessura", 0, 1, Format::Percent, "Material", &MaterialSettings::relief},
    {materials::ControlLayers, "matLayers", "Camadas", 1, MaterialSettings::kMaxLayers, Format::Integer, "Material", nullptr},
    {materials::ControlEdge, "matEdge", "Rugosidade da borda", 0, 1, Format::Percent, "Borda e sombra", &MaterialSettings::edge},
    {materials::ControlShadow, "matShadow", "Sombra", 0, 1, Format::Percent, "Borda e sombra", &MaterialSettings::shadow},
    {materials::ControlScale, "matScale", "Tamanho da textura", MaterialSettings::kMinScale, MaterialSettings::kMaxScale, Format::Percent, "Folha",
     &MaterialSettings::scale},
    {materials::ControlAngle, "matAngle", "Orientação da textura", 0, 180, Format::Degrees, "Folha", &MaterialSettings::angle},
    {materials::ControlVariation, "matVariation", "Variação de tom entre peças", 0, 1, Format::Percent, "Folha", &MaterialSettings::variation},
};
// idiomas: fim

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

// Coleção Papercraft: à esquerda, uma amostra recortada do material; à direita, o traço. No dobro do tamanho e reduzida: cabe
// mais do desenho da folha, e a borda fica lisa. O fundo é de uma cor que nenhum papel da coleção tem.
static QImage renderMaterialPreview(const BrushPreset& preset, const materials::Material& material, QSize size, int frameIndex)
{
    constexpr int kOver = 2;
    const QSize big = size.expandedTo(QSize(16, 8)) * kOver;
    const double w = big.width(), h = big.height();
    QImage img(big, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0xD9, 0xE2, 0xEA));
        p.drawRoundedRect(QRectF(0, 0, w, h), h * 0.16, h * 0.16);
    }
    constexpr double kPi = 3.14159265358979;
    Stroke s;
    s.brush = preset.settings;
    s.brush.tool = ToolType::Brush;
    s.brush.color = material.natural;
    s.brush.material.seed = 5;
    s.brush.animation = {};
    Stroke chip = s;
    chip.brush.shape = BrushShape::Round;
    chip.brush.followPath = false;
    const double c = h * 0.5, side = h * 0.60;
    if (preset.settings.blob) { // o que a tesoura faz: uma estrela
        chip.brush.width = float(h * 0.05);
        for (int i = 0; i <= 10; ++i) {
            const double a = -kPi / 2 + i * kPi / 5, r = i % 2 ? side * 0.33 : side * 0.62;
            chip.points << StrokePoint{float(c + std::cos(a) * r), float(c + h * 0.02 + std::sin(a) * r), 1.f, 0.f, 0.f};
        }
    } else if (material.edge == materials::EdgeKind::Section) { // a lateral só existe ao longo de um traço
        chip.brush = s.brush;
        chip.brush.width = float(h * 0.34);
        chip.points << StrokePoint{float(c - side * 0.62), float(c + side * 0.16), 1.f, 0.f, 0.f}
                    << StrokePoint{float(c + side * 0.62), float(c - side * 0.16), 1.f, 0.f, 0.f};
    } else { // um quadrado de cantos cortados à mão, um pouco torto
        chip.brush.blob = true;
        chip.brush.width = float(h * 0.12);
        const double r = side * 0.5 - chip.brush.width * 0.1;
        for (const QPointF& p : {QPointF(-r, -r * 0.9), QPointF(r * 0.94, -r), QPointF(r, r * 0.92), QPointF(-r * 0.95, r), QPointF(-r, -r * 0.9)})
            chip.points << StrokePoint{float(c + p.x()), float(c + p.y()), 1.f, 0.f, 0.f};
    }
    s.brush.width = std::min(float(h * 0.44), std::max(4.f, s.brush.width));
    const double from = h * 1.18, to = w - h * 0.32;
    const int n = 60;
    if (preset.settings.blob) { // e a forma livre
        for (int i = 0; i <= n; ++i) {
            const double a = double(i) / n * 2 * kPi;
            s.points << StrokePoint{float((from + to) / 2 + std::cos(a) * (to - from) * 0.44), float(h * 0.5 + std::sin(a) * h * 0.24 + std::sin(a * 2) * h * 0.07),
                                    1.f, 0.f, 0.f};
        }
    } else {
        for (int i = 0; i <= n; ++i) {
            const double t = double(i) / n;
            s.points << StrokePoint{float(from + t * (to - from)), float(h * 0.5 + std::sin(t * 2 * kPi) * h * 0.13), float(0.3 + 0.7 * std::sin(t * kPi)), 0.f, 0.f};
        }
    }
    Stroke moving = s;
    moving.brush.animation = preset.settings.animation;
    StrokeRenderer::replayAt(img, QPoint(0, 0), {chip, boil::animate(moving, frameIndex)});
    return img.scaled(big / kOver, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

QImage BrushController::renderPreview(const BrushPreset& preset, QSize size, int frameIndex)
{
    if (const materials::Material* m = materials::find(preset.settings.material.id))
        return renderMaterialPreview(preset, *m, size, frameIndex);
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
    return p && p->builtin && !p->description.isEmpty() ? say(p->description.toUtf8().constData()) : p ? p->description : QString();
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

QString BrushController::presetMaterial() const
{
    const BrushPreset* p = presetFor(tool_);
    const materials::Material* m = p ? materials::find(p->settings.material.id) : nullptr;
    return m ? say(m->name.toUtf8().constData()) : QString();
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
        if (p->settings.material.active()) { // peças de papel: a tira de pontas retas e o recorte
            add("strip", tr("Tira de pontas retas"), p->settings.shape == BrushShape::Square && p->settings.followPath);
            add("blob", tr("Recortar a forma fechada"), p->settings.blob);
            return out;
        }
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
        else if (key == QLatin1String("strip")) {
            b.shape = on ? BrushShape::Square : BrushShape::Round;
            b.followPath = on;
        }
    });
}

// ------------------------------------------------------------------------------------------------------- materiais
void BrushController::rebuildMaterialControls(const BrushPreset& p)
{
    const materials::Material* m = materials::find(p.settings.material.id);
    if (!m)
        return;
    for (const MaterialSpec& spec : kMaterialParams) {
        if (!(m->controls & spec.control))
            continue; // só os controles que fazem sentido para este material
        auto control = std::make_unique<SliderControl>(QString::fromLatin1(spec.key), QString::fromUtf8(spec.label), spec.from, spec.to, Scale::Linear, spec.format);
        const double value = spec.field ? double(p.settings.material.*spec.field) : double(p.settings.material.layers);
        addParamControl(std::move(control), value, QString::fromUtf8(spec.group), [field = spec.field](BrushSettings& s, float&, double v) {
            if (field)
                s.material.*field = float(v);
            else
                s.material.layers = std::clamp(int(std::lround(v)), 1, MaterialSettings::kMaxLayers);
        });
    }
}

void BrushController::suggestColor(const BrushPreset& p)
{
    // Quem escolheu uma cor fica com ela. A cor natural só entra no lugar da tinta de fábrica (papelão preto não parece
    // papelão) ou da sugestão do material anterior; ao voltar para um pincel de tinta, a tinta volta.
    const materials::Material* m = materials::find(p.settings.material.id);
    const bool stillSuggested = suggested_.isValid() && color_.rgba() == suggested_.rgba();
    if (m && m->natural.isValid()) {
        const bool factoryInk = color_.rgba() == BrushSettings{}.color.rgba();
        if (!factoryInk && !stillSuggested)
            return;
        if (!stillSuggested)
            beforeSuggestion_ = color_;
        suggested_ = m->natural;
        setColor(m->natural);
    } else {
        const QColor ink = beforeSuggestion_;
        suggested_ = beforeSuggestion_ = QColor();
        if (stillSuggested && ink.isValid())
            setColor(ink);
    }
    warmMaterial();
}

void BrushController::warmMaterial()
{
    const BrushPreset* p = presetFor(tool_);
    const materials::Material* m = p ? materials::find(p->settings.material.id) : nullptr;
    if (!m)
        return;
    QThreadPool::globalInstance()->start([m] { // (as fichas do registro nunca saem de lá)
        materials::tile(*m);
        materials::edgeNoise();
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
        out << QVariantMap{{"id", t.id}, {"name", say(t.name.toUtf8().constData())}, {"category", say(t.category.toUtf8().constData())}};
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
    if (!p || p->kind != BrushPreset::Kind::Paint || (!id.isEmpty() && !tips::known(id)) || p->settings.material.active())
        return; // (uma peça de papel não tem ponta de imagem: a borda é a do material)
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
    if (p && (p->kind != BrushPreset::Kind::Paint || p->settings.material.active()))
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
        auto c = std::make_unique<SliderControl>(QString::fromLatin1(spec.key), QString::fromUtf8(spec.label), spec.from, spec.to, Scale::Linear, spec.format);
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
