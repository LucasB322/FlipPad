#include "app/BrushController.h"

#include <cmath>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

#include "app/StageController.h"
#include "domain/Language.h"
#include "materials/Material.h"
#include "rendering/DrawingCanvasItem.h"

namespace flippad {

namespace {
using Scale = SliderControl::Scale;
using Format = SliderControl::Format;

const QString kFavorites = QStringLiteral("Favoritos"); // a chave da aba (não muda com o idioma)

struct ParamSpec {
    const char* key;
    const char* label;
    double from, to;
    Format format;
    const char* group;
};
// Ajustes do pincel atual (os mesmos campos do arquivo .flipbrush), em grupos. Mega Update, Parte 2: dispersão,
// variações, extremidades, velocidade, fluxo e textura com pressão.
// idiomas: textos desta tabela
const ParamSpec kPaintParams[] = {
    {"hardness", "Dureza", 0, 1, Format::Percent, "Forma"},
    {"roundness", "Arredondamento", 0.05, 1, Format::Percent, "Forma"},
    {"angle", "Rotação", 0, 180, Format::Degrees, "Forma"},
    {"spacing", "Espaçamento", 0.02, 3, Format::Percent, "Forma"},
    {"stabilization", "Suavização", 0, 1, Format::Percent, "Traço"},
    {"taperStart", "Afinar no começo", 0, 200, Format::Pixels, "Traço"},
    {"taperEnd", "Afinar no fim", 0, 200, Format::Pixels, "Traço"},
    {"speedSize", "Velocidade → tamanho", -1, 1, Format::Signed, "Traço"},
    {"flow", "Fluxo (acúmulo)", 0.05, 1, Format::Percent, "Traço"},
    {"pressureSize", "Pressão → tamanho", 0, 1, Format::Percent, "Pressão e inclinação"},
    {"pressureOpacity", "Pressão → opacidade", 0, 1, Format::Percent, "Pressão e inclinação"},
    {"pressureGrain", "Pressão → textura", 0, 1, Format::Percent, "Pressão e inclinação"},
    {"pressureScatter", "Pressão → dispersão", 0, 1, Format::Percent, "Pressão e inclinação"},
    {"pressureRoundness", "Pressão → forma", 0, 1, Format::Percent, "Pressão e inclinação"},
    {"tiltSize", "Inclinação → tamanho", 0, 2, Format::Percent, "Pressão e inclinação"},
    {"scatter", "Dispersão", 0, 4, Format::Percent, "Variação"},
    {"sizeJitter", "Variação de tamanho", 0, 1, Format::Percent, "Variação"},
    {"opacityJitter", "Variação de opacidade", 0, 1, Format::Percent, "Variação"},
    {"angleJitter", "Variação de rotação", 0, 1, Format::Percent, "Variação"},
    {"grain", "Textura de papel", 0, 1, Format::Percent, "Textura"},
    {"grainScale", "Escala da textura", 0.25, 4, Format::Percent, "Textura"},
};
// idiomas: fim

double readParam(const BrushPreset& p, const QString& key)
{
    const BrushSettings& b = p.settings;
    static const QHash<QString, float BrushSettings::*> v3 = {
        {QStringLiteral("scatter"), &BrushSettings::scatter},           {QStringLiteral("sizeJitter"), &BrushSettings::sizeJitter},
        {QStringLiteral("opacityJitter"), &BrushSettings::opacityJitter}, {QStringLiteral("angleJitter"), &BrushSettings::angleJitter},
        {QStringLiteral("speedSize"), &BrushSettings::speedSize},       {QStringLiteral("taperStart"), &BrushSettings::taperStart},
        {QStringLiteral("taperEnd"), &BrushSettings::taperEnd},         {QStringLiteral("flow"), &BrushSettings::flow},
        {QStringLiteral("pressureGrain"), &BrushSettings::pressureGrain}, {QStringLiteral("pressureScatter"), &BrushSettings::pressureScatter},
        {QStringLiteral("pressureRoundness"), &BrushSettings::pressureRoundness}, {QStringLiteral("grainScale"), &BrushSettings::grainScale},
    };
    if (const auto it = v3.constFind(key); it != v3.cend())
        return b.*(it.value());
    if (key == QLatin1String("hardness"))
        return b.hardness;
    if (key == QLatin1String("spacing"))
        return b.spacing;
    if (key == QLatin1String("stabilization"))
        return p.stabilization;
    if (key == QLatin1String("pressureSize"))
        return b.pressureSize;
    if (key == QLatin1String("pressureOpacity"))
        return b.pressureOpacity;
    if (key == QLatin1String("tiltSize"))
        return b.tiltSize;
    if (key == QLatin1String("grain"))
        return b.grain;
    if (key == QLatin1String("roundness"))
        return b.roundness;
    return b.angle;
}

void writeParam(BrushSettings& b, float& stabilization, const QString& key, double v)
{
    const float f = float(v);
    static const QHash<QString, float BrushSettings::*> v3 = {
        {QStringLiteral("scatter"), &BrushSettings::scatter},           {QStringLiteral("sizeJitter"), &BrushSettings::sizeJitter},
        {QStringLiteral("opacityJitter"), &BrushSettings::opacityJitter}, {QStringLiteral("angleJitter"), &BrushSettings::angleJitter},
        {QStringLiteral("speedSize"), &BrushSettings::speedSize},       {QStringLiteral("taperStart"), &BrushSettings::taperStart},
        {QStringLiteral("taperEnd"), &BrushSettings::taperEnd},         {QStringLiteral("flow"), &BrushSettings::flow},
        {QStringLiteral("pressureGrain"), &BrushSettings::pressureGrain}, {QStringLiteral("pressureScatter"), &BrushSettings::pressureScatter},
        {QStringLiteral("pressureRoundness"), &BrushSettings::pressureRoundness}, {QStringLiteral("grainScale"), &BrushSettings::grainScale},
    };
    if (const auto it = v3.constFind(key); it != v3.cend()) {
        b.*(it.value()) = f;
        return;
    }
    if (key == QLatin1String("hardness"))
        b.hardness = f;
    else if (key == QLatin1String("spacing"))
        b.spacing = f;
    else if (key == QLatin1String("stabilization"))
        stabilization = f;
    else if (key == QLatin1String("pressureSize"))
        b.pressureSize = f;
    else if (key == QLatin1String("pressureOpacity"))
        b.pressureOpacity = f;
    else if (key == QLatin1String("tiltSize"))
        b.tiltSize = f;
    else if (key == QLatin1String("grain"))
        b.grain = f;
    else if (key == QLatin1String("roundness"))
        b.roundness = f;
    else if (key == QLatin1String("angle"))
        b.angle = f;
}

// Os ajustes genéricos que fazem sentido numa peça de papel: ela não tem dureza, fluxo nem opacidade por carimbo, e o grão é
// o do próprio material.
bool usefulForMaterial(const char* key)
{
    for (const char* skip : {"hardness", "flow", "pressureOpacity", "pressureGrain", "pressureRoundness", "pressureScatter", "opacityJitter", "grain", "grainScale"})
        if (QLatin1String(key) == QLatin1String(skip))
            return false;
    return true;
}

// O que a pessoa lê: os pincéis de fábrica mudam com o idioma; os nomes que ela mesma deu, nunca.
QString shown(const BrushPreset& p, const QString& text) { return p.builtin && !text.isEmpty() ? say(text.toUtf8().constData()) : text; }

QVariantMap presetMap(const BrushPreset& p, bool favorite)
{
    const materials::Material* material = materials::find(p.settings.material.id);
    return QVariantMap{{"id", p.id},
                       {"family", material ? say(material->family.toUtf8().constData()) : QString()},
                       {"name", shown(p, p.name)},
                       {"category", p.category}, // a chave; o nome na tela é categoryLabel
                       {"description", shown(p, p.description)},
                       {"favorite", favorite},
                       {"custom", !p.builtin},
                       {"smudge", p.kind == BrushPreset::Kind::Smudge},
                       {"animated", !p.settings.animation.isStatic()},
                       {"size", double(p.settings.width)}};
}
} // namespace

BrushController::BrushController(EditorController* editor, StageController* stage, const QString& dataDir, QObject* parent)
    : QObject(parent)
    , editor_(editor)
    , stage_(stage)
    , size_(std::make_unique<SliderControl>("size", SAY_NOOP("Tamanho"), 1, BrushSettings::kMaxUiWidth, Scale::Logarithmic, Format::Pixels))
    , opacity_(std::make_unique<SliderControl>("opacity", SAY_NOOP("Opacidade"), 0.01, 1, Scale::Linear, Format::Percent))
    , strength_(std::make_unique<SliderControl>("strength", SAY_NOOP("Intensidade"), 0, 1, Scale::Linear, Format::Percent))
    , satControl_(std::make_unique<SliderControl>("saturation", SAY_NOOP("Saturação"), 0, 1, Scale::Linear, Format::Percent))
    , valControl_(std::make_unique<SliderControl>("brightness", SAY_NOOP("Brilho"), 0, 1, Scale::Linear, Format::Percent))
    , fillTolerance_(std::make_unique<SliderControl>("fillTolerance", SAY_NOOP("Tolerância"), 0, 255, Scale::Linear, Format::Plain))
    , fillGap_(std::make_unique<SliderControl>("fillGap", SAY_NOOP("Fechar falhas de até"), 1, 12, Scale::Linear, Format::Pixels))
{
    onLanguageChange(this, &BrushController::languageChanged);
    onLanguageChange(this, [this] { setStatus(QString()); }); // um aviso antigo não fica no idioma de antes
    onLanguageChange(this, &BrushController::presetChanged);
    onLanguageChange(this, &BrushController::libraryChanged);
    onLanguageChange(this, &BrushController::colorsChanged);
    fillTolerance_->setValue(32);
    fillGap_->setValue(4);
    if (dataDir.isEmpty()) {
        dataDir_ = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/pinceis");
        const QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        exchangeFolder_ = (docs.isEmpty() ? dataDir_ : docs + QStringLiteral("/FlipPad")) + QStringLiteral("/Pincéis");
    } else {
        dataDir_ = dataDir;
        exchangeFolder_ = dataDir + QStringLiteral("/troca");
    }
    QDir().mkpath(dataDir_);
    QString ignored;
    if (QFile::exists(dataDir_ + QStringLiteral("/biblioteca.json")) &&
        !library_.loadFile(dataDir_ + QStringLiteral("/biblioteca.json"), &ignored))
        setStatus(tr("A biblioteca de pincéis salva estava inválida; os pincéis padrão foram carregados (%1).").arg(ignored));
    QFile colorsFile(dataDir_ + QStringLiteral("/cores.json"));
    if (colorsFile.open(QIODevice::ReadOnly))
        colors_.load(colorsFile.readAll(), &ignored);

    paint_.presetId = BrushLibrary::defaultPaintId();
    erase_.presetId = BrushLibrary::defaultPaintId();
    erase_.size = 20;
    smudge_.presetId = BrushLibrary::defaultSmudgeId();
    if (const BrushPreset* p = library_.find(paint_.presetId))
        paint_.size = p->settings.width;
    if (const BrushPreset* p = library_.find(smudge_.presetId)) {
        smudge_.size = p->settings.width;
        smudge_.strength = p->settings.strength;
    }
    color_ = editor_->brushColor();
    loadState();
    registerLibraryTips(); // pontas de imagem do usuário guardadas na biblioteca

    connect(size_.get(), &SliderControl::edited, this, [this](double v) {
        if (loadingControls_)
            return;
        state(tool_).size = v;
        apply();
        persistState();
    });
    connect(opacity_.get(), &SliderControl::edited, this, [this](double v) {
        if (loadingControls_)
            return;
        state(tool_).opacity = v;
        apply();
        persistState();
    });
    connect(strength_.get(), &SliderControl::edited, this, [this](double v) {
        if (loadingControls_)
            return;
        smudge_.strength = v;
        apply();
        persistState();
    });
    connect(satControl_.get(), &SliderControl::edited, this, [this](double v) { setHsv(hue_, v, value_); });
    connect(valControl_.get(), &SliderControl::edited, this, [this](double v) { setHsv(hue_, saturation_, v); });
    connect(editor_, &EditorController::sessionChanged, this, &BrushController::onSessionChanged);
    connect(stage_->viewport(), &StageViewport::pickRequested, this, &BrushController::onPicked);
    stage_->setBrushController(this);

    setColor(color_);
    loadToolIntoControls();
    rebuildParamControls();
    onSessionChanged();
    warmMaterial();
}

BrushController::~BrushController()
{
    if (stage_)
        stage_->setBrushController(nullptr);
}

// ------------------------------------------------------------------------------------------------------- ferramentas
BrushController::ToolState& BrushController::state(Tool t)
{
    return t == Tool::Erase ? erase_ : t == Tool::Smudge ? smudge_ : paint_;
}

const BrushController::ToolState& BrushController::state(Tool t) const
{
    return t == Tool::Erase ? erase_ : t == Tool::Smudge ? smudge_ : paint_;
}

QString BrushController::activeTool() const
{
    return tool_ == Tool::Erase ? QStringLiteral("erase") : tool_ == Tool::Smudge ? QStringLiteral("smudge") : QStringLiteral("paint");
}

QString BrushController::toolName() const
{
    return tool_ == Tool::Erase ? QStringLiteral("eraser") : tool_ == Tool::Smudge ? QStringLiteral("smudge") : QStringLiteral("pencil");
}

void BrushController::setActiveTool(const QString& tool)
{
    Tool next;
    if (tool == QLatin1String("paint") || tool == QLatin1String("pencil"))
        next = Tool::Paint;
    else if (tool == QLatin1String("erase") || tool == QLatin1String("eraser"))
        next = Tool::Erase;
    else if (tool == QLatin1String("smudge"))
        next = Tool::Smudge;
    else
        return;
    if (next == tool_)
        return;
    tool_ = next;
    loadToolIntoControls(); // os controles passam a mostrar o tamanho/opacidade DESTA ferramenta
    rebuildParamControls();
    apply();
    persistState();
    emit toolChanged();
    emit presetChanged();
}

void BrushController::setEraserLinked(bool linked)
{
    if (linked == eraserLinked_)
        return;
    eraserLinked_ = linked;
    if (!linked)
        erase_.presetId = paint_.presetId;
    rebuildParamControls();
    apply();
    persistState();
    emit toolChanged();
    emit presetChanged();
}

const BrushPreset* BrushController::presetFor(Tool t) const
{
    const QString id = (t == Tool::Erase && eraserLinked_) ? paint_.presetId : state(t).presetId;
    const BrushPreset* p = library_.find(id);
    if (!p) // apagado ou de uma biblioteca antiga: volta ao padrão
        p = library_.find(t == Tool::Smudge ? BrushLibrary::defaultSmudgeId() : BrushLibrary::defaultPaintId());
    return p;
}

void BrushController::loadToolIntoControls()
{
    loadingControls_ = true;
    size_->setValue(state(tool_).size);
    opacity_->setValue(state(tool_).opacity);
    strength_->setValue(smudge_.strength);
    loadingControls_ = false;
}

void BrushController::apply()
{
    const BrushPreset* preset = presetFor(tool_);
    if (!preset || !editor_->engine())
        return;
    BrushSettings b = preset->settings;
    b.width = float(qBound(1.0, state(tool_).size, double(BrushSettings::kMaxUiWidth)));
    b.opacity = float(qBound(0.01, state(tool_).opacity, 1.0));
    b.color = QColor::fromRgba(color_.rgba());
    b.tool = tool_ == Tool::Erase ? ToolType::Eraser : tool_ == Tool::Smudge ? ToolType::Smudge : ToolType::Brush;
    if (tool_ == Tool::Smudge) {
        b.engine = BrushEngine::Dab;
        b.strength = float(smudge_.strength);
    }
    applying_ = true;
    editor_->engine()->setBrush(b);
    editor_->engine()->setStabilization(preset->stabilization);
    applying_ = false;
}

void BrushController::onEngineBrushChanged()
{
    if (applying_)
        return;
    // Alguém mudou o pincel pelo caminho antigo (EditorController: cor, espessura, borracha). Os controles acompanham.
    const BrushSettings& b = editor_->engine()->brush();
    if (b.color.isValid() && b.color.rgba() != color_.rgba())
        setColor(b.color);
    const Tool asked = b.tool == ToolType::Eraser ? Tool::Erase : b.tool == ToolType::Smudge ? Tool::Smudge : Tool::Paint;
    if (asked != tool_) {
        tool_ = asked;
        loadToolIntoControls();
        rebuildParamControls();
        emit toolChanged();
        emit presetChanged();
    }
    if (std::abs(b.width - state(tool_).size) > 0.001) {
        state(tool_).size = b.width;
        loadToolIntoControls();
    }
    apply(); // completa o pincel (formato, opacidade...) sem perder o que veio do caminho antigo
}

void BrushController::onSessionChanged()
{
    for (const QMetaObject::Connection& c : std::as_const(sessionConnections_))
        disconnect(c);
    sessionConnections_.clear();
    DrawingEngine* engine = editor_->engine();
    sessionConnections_ << connect(engine, &DrawingEngine::brushChanged, this, &BrushController::onEngineBrushChanged);
    sessionConnections_ << connect(engine, &DrawingEngine::strokeFinished, this,
                                   [this](quint64, quint64, const CelPtr&, const CelPtr& after) {
                                       if (!after || after->strokes().isEmpty())
                                           return;
                                       const Stroke& s = after->strokes().constLast();
                                       if ((s.brush.tool == ToolType::Brush || s.brush.tool == ToolType::Fill) && colors_.pushRecent(s.brush.color)) {
                                           emit colorsChanged(); // cores recentes: as que foram usadas no desenho
                                           persistColors();
                                       }
                                   });
    apply();
}

// ------------------------------------------------------------------------------------------------------- biblioteca
QString BrushController::presetId() const
{
    const BrushPreset* p = presetFor(tool_);
    return p ? p->id : QString();
}

QString BrushController::presetName() const
{
    const BrushPreset* p = presetFor(tool_);
    return p ? shown(*p, p->name) : QString();
}

bool BrushController::presetIsCustom() const
{
    const BrushPreset* p = presetFor(tool_);
    return p && !p->builtin;
}

QStringList BrushController::categories() const
{
    return QStringList{kFavorites} + library_.categories();
}

QString BrushController::categoryLabel(const QString& category) const
{
    return category.isEmpty() || library_.collectionNames().contains(category) ? category : say(category.toUtf8().constData());
}

QVariantList BrushController::presetsIn(const QString& category) const
{
    QVariantList out;
    // a busca vale para a biblioteca inteira; uma coleção do usuário lista os pincéis dela
    const QList<BrushPreset> list = !search_.trimmed().isEmpty()          ? library_.search(search_)
                                    : category == kFavorites               ? library_.favorites()
                                    : library_.collectionNames().contains(category) ? library_.inCollection(category)
                                                                                     : library_.inCategory(category);
    for (const BrushPreset& p : list) {
        // a mistura só usa pincéis de mistura; pintar e apagar, os de pintura
        const bool fits = (tool_ == Tool::Smudge) == (p.kind == BrushPreset::Kind::Smudge);
        QVariantMap m = presetMap(p, library_.isFavorite(p.id));
        m.insert("usable", fits);
        m.insert("selected", p.id == presetId());
        out << m;
    }
    return out;
}

void BrushController::selectPreset(const QString& id)
{
    const BrushPreset* p = library_.find(id);
    if (!p)
        return;
    Tool target = tool_;
    if (p->kind == BrushPreset::Kind::Smudge)
        target = Tool::Smudge;
    else if (tool_ == Tool::Smudge)
        target = Tool::Paint;
    if (target == Tool::Erase && eraserLinked_)
        eraserLinked_ = false; // escolher um pincel para a borracha desliga o vínculo com o pincel de pintura
    ToolState& s = state(target);
    s.presetId = id;
    s.size = p->settings.width;   // cada predefinição traz o seu tamanho e opacidade iniciais
    if (target != Tool::Erase)
        s.opacity = p->settings.opacity;
    if (target == Tool::Smudge)
        s.strength = p->settings.strength;
    if (target != tool_) {
        tool_ = target;
        emit toolChanged();
    }
    if (target == Tool::Paint)
        suggestColor(*p);
    loadToolIntoControls();
    rebuildParamControls();
    apply();
    persistState();
    emit presetChanged();
    emit libraryChanged();
    if (stage_)
        stage_->selectTool(toolName());
}

void BrushController::toggleFavorite(const QString& id)
{
    if (library_.setFavorite(id, !library_.isFavorite(id))) {
        ++revision_;
        persistLibrary();
        emit libraryChanged();
    }
}

QString BrushController::saveAsNewPreset(const QString& name)
{
    const BrushPreset* base = presetFor(tool_);
    if (!base)
        return {};
    BrushSettings s = base->settings;
    s.width = float(state(tool_).size);
    s.opacity = float(state(tool_).opacity);
    if (tool_ == Tool::Smudge)
        s.strength = float(smudge_.strength);
    const QString id = library_.createCustom(name.trimmed().isEmpty() ? base->name : name, base->kind, s, base->stabilization);
    ++revision_;
    persistLibrary();
    emit libraryChanged();
    selectPreset(id);
    setStatus(tr("Pincel \"%1\" criado em %2.").arg(library_.find(id)->name, BrushLibrary::kCustomCategory));
    return id;
}

bool BrushController::deletePreset(const QString& id)
{
    const BrushPreset* p = library_.find(id);
    if (!p || p->builtin)
        return false;
    const QString name = p->name;
    library_.remove(id);
    ++revision_;
    persistLibrary();
    rebuildParamControls();
    apply();
    emit libraryChanged();
    emit presetChanged();
    setStatus(tr("Pincel \"%1\" apagado.").arg(name));
    return true;
}

void BrushController::restoreDefaults()
{
    library_.restoreDefaults();
    ++revision_;
    persistLibrary();
    rebuildParamControls();
    apply();
    emit libraryChanged();
    emit presetChanged();
    setStatus(tr("Pincéis padrão restaurados (os seus pincéis personalizados foram mantidos)."));
}

bool BrushController::exportPresets(const QStringList& ids, const QString& fileName)
{
    QDir().mkpath(exchangeFolder_);
    QString name = fileName.trimmed().isEmpty() ? QStringLiteral("pinceis") : fileName.trimmed();
    for (QChar& c : name)
        if (!(c.isLetterOrNumber() || c == QLatin1Char(' ') || c == QLatin1Char('-') || c == QLatin1Char('_')))
            c = QLatin1Char('_');
    const QString path = QDir(exchangeFolder_).filePath(name + QStringLiteral(".flipbrush"));
    QString error;
    if (!library_.exportFile(path, ids, &error)) {
        setStatus(tr("Não foi possível exportar: %1").arg(error));
        return false;
    }
    setStatus((ids.size() == 1 ? tr("1 pincel exportado para %1") : tr("%n pincéis exportados para %1", nullptr, int(ids.size()))).arg(QDir::toNativeSeparators(path)));
    return true;
}

bool BrushController::exportCurrent()
{
    return exportPresets({presetId()}, presetName());
}

bool BrushController::exportFavorites()
{
    QStringList ids;
    for (const BrushPreset& p : library_.favorites())
        ids << p.id;
    return exportPresets(ids, QStringLiteral("favoritos"));
}

QStringList BrushController::importableFiles() const
{
    QStringList out;
    for (const QFileInfo& f : QDir(exchangeFolder_).entryInfoList({QStringLiteral("*.flipbrush")}, QDir::Files, QDir::Name))
        out << f.absoluteFilePath();
    return out;
}

int BrushController::importFile(const QString& path)
{
    QString error;
    const QStringList created = library_.importFile(path, &error);
    if (created.isEmpty()) {
        setStatus(tr("Não foi possível importar %1: %2").arg(QFileInfo(path).fileName(), error));
        return 0;
    }
    registerLibraryTips(); // pincéis com ponta de imagem trazem a imagem junto
    ++revision_;
    persistLibrary();
    emit libraryChanged();
    setStatus((created.size() == 1 ? tr("1 pincel importado para \"%1\".") : tr("%n pincéis importados para \"%1\".", nullptr, int(created.size())))
                  .arg(categoryLabel(BrushLibrary::kCustomCategory)));
    return int(created.size());
}

void BrushController::rebuildParamControls()
{
    // Os controles antigos podem estar em uso pelo QML até ele receber `presetChanged`: apagar depois, não agora.
    for (auto& c : params_)
        c.release()->deleteLater();
    params_.clear();
    const BrushPreset* p = presetFor(tool_);
    if (!p)
        return;
    const bool material = materials::find(p->settings.material.id) != nullptr;
    if (material)
        rebuildMaterialControls(*p); // os do material vêm primeiro: são eles que fazem o papel ser papel
    for (const ParamSpec& spec : kPaintParams) {
        if (material && !usefulForMaterial(spec.key))
            continue;
        if (p->settings.engine == BrushEngine::Classic && QLatin1String(spec.key) != QLatin1String("stabilization") &&
            QLatin1String(spec.key) != QLatin1String("pressureSize"))
            continue; // o motor clássico só usa estes dois
        if (p->settings.engine == BrushEngine::Dab && p->kind == BrushPreset::Kind::Smudge &&
            (QLatin1String(spec.group) == QLatin1String("Variação") || QLatin1String(spec.key) == QLatin1String("flow") ||
             QLatin1String(spec.key).startsWith(QLatin1String("taper"))))
            continue; // a mistura não usa estes
        auto control = std::make_unique<SliderControl>(QString::fromLatin1(spec.key), QString::fromUtf8(spec.label), spec.from, spec.to, Scale::Linear,
                                                       spec.format);
        const QString key = control->key();
        addParamControl(std::move(control), readParam(*p, key), QString::fromUtf8(spec.group),
                        [key](BrushSettings& s, float& stab, double v) { writeParam(s, stab, key, v); });
    }
    rebuildAnimationControls();
}

void BrushController::addParamControl(std::unique_ptr<SliderControl> control, double value, const QString& group,
                                      const std::function<void(BrushSettings&, float&, double)>& write)
{
    control->setGroup(group);
    control->setValue(value);
    connect(control.get(), &SliderControl::edited, this, [this, write](double v) {
        const BrushPreset* current = presetFor(tool_);
        if (!current)
            return;
        BrushSettings s = current->settings;
        float stab = current->stabilization;
        write(s, stab, v);
        if (library_.update(current->id, s, stab)) { // o ajuste fica guardado na biblioteca
            apply();
            persistLibrary();
        }
    });
    params_.push_back(std::move(control));
}

QVariantList BrushController::paramControls() const
{
    QVariantList out;
    for (const auto& c : params_)
        out << QVariant::fromValue(static_cast<QObject*>(c.get()));
    return out;
}

// ------------------------------------------------------------------------------------------------------- cores
QString BrushController::hex() const
{
    return color_.alpha() == 255 ? color_.name(QColor::HexRgb).toUpper() : color_.name(QColor::HexArgb).toUpper();
}

void BrushController::setColor(const QColor& color)
{
    if (!color.isValid())
        return;
    const QColor c = QColor::fromRgba(color.rgba());
    const bool same = c.rgba() == color_.rgba();
    if (!same)
        previousColor_ = color_;
    color_ = c;
    float h, s, v;
    c.getHsvF(&h, &s, &v);
    if (h >= 0) // cinzas não têm matiz: mantém a anterior (o anel não "pula")
        hue_ = h;
    saturation_ = s;
    value_ = v;
    satControl_->setValue(saturation_);
    valControl_->setValue(value_);
    if (!same) {
        apply();
        persistState();
    }
    emit colorChanged();
}

void BrushController::setHsv(double hue, double saturation, double value)
{
    if (!std::isfinite(hue) || !std::isfinite(saturation) || !std::isfinite(value))
        return;
    hue = hue - std::floor(hue);
    const QColor c = QColor::fromHsvF(float(hue), float(qBound(0.0, saturation, 1.0)), float(qBound(0.0, value, 1.0)), color_.alphaF());
    const QColor rgb = QColor::fromRgba(c.rgba());
    if (rgb.rgba() != color_.rgba())
        previousColor_ = color_;
    color_ = rgb;
    hue_ = hue; // a matiz pedida vale mesmo quando a cor é cinza
    saturation_ = qBound(0.0, saturation, 1.0);
    value_ = qBound(0.0, value, 1.0);
    satControl_->setValue(saturation_);
    valControl_->setValue(value_);
    apply();
    persistState();
    emit colorChanged();
}

bool BrushController::setHex(const QString& hex)
{
    QString h = hex.trimmed();
    if (!h.startsWith(QLatin1Char('#')))
        h.prepend(QLatin1Char('#'));
    const QColor c(h);
    if (!c.isValid() || (h.size() != 7 && h.size() != 9))
        return false;
    setColor(c);
    return true;
}

QVariantList BrushController::recentColors() const
{
    QVariantList out;
    for (const QColor& c : colors_.recent())
        out << c;
    return out;
}

QVariantList BrushController::palettes() const
{
    QVariantList out;
    for (const ColorPalette& p : colors_.palettes()) {
        QVariantList colors;
        for (const QColor& c : p.colors)
            colors << c;
        out << QVariantMap{{"name", say(p.name.toUtf8().constData())}, {"colors", colors}}; // (as de fábrica têm tradução)
    }
    return out;
}

void BrushController::addColorToPalette(int palette)
{
    if (colors_.addColor(palette, color_)) {
        persistColors();
        emit colorsChanged();
    }
}

void BrushController::removeColorFromPalette(int palette, int colorIndex)
{
    if (colors_.removeColor(palette, colorIndex)) {
        persistColors();
        emit colorsChanged();
    }
}

int BrushController::createPalette(const QString& name)
{
    const int index = colors_.addPalette(name);
    if (index >= 0) {
        persistColors();
        emit colorsChanged();
    }
    return index;
}

void BrushController::deletePalette(int palette)
{
    if (colors_.removePalette(palette)) {
        persistColors();
        emit colorsChanged();
    }
}

void BrushController::startEyedropper()
{
    if (stage_) {
        pickReturnTool_ = stage_->tool() == QLatin1String("eyedropper") ? toolName() : stage_->tool();
        stage_->selectTool(QStringLiteral("eyedropper"));
    }
}

void BrushController::onPicked(QPointF stagePoint, bool finished)
{
    if (stage_ && stage_->tool() == QLatin1String("bucket")) { // Mega Update, Parte 2: o balde preenche ao soltar o toque
        if (finished)
            fillAtStage(stagePoint, color_);
        return;
    }
    // Conta-gotas: a cor VISÍVEL (camadas compostas, papel no Stage). No Backstage vazio não há cor: nada muda.
    const QColor c = editor_->renderer()->sampleColor(stagePoint, true);
    if (c.alpha() > 0)
        setColor(c);
    if (finished && stage_) {
        const QString back = pickReturnTool_.isEmpty() || pickReturnTool_ == QLatin1String("eyedropper") ? toolName() : pickReturnTool_;
        pickReturnTool_.clear();
        stage_->selectTool(back); // volta para a ferramenta de antes
    }
}

bool BrushController::dropColor(QPointF scenePos, const QColor& color)
{
    auto* item = qobject_cast<DrawingCanvasItem*>(canvas_.data());
    setColorDragActive(false);
    if (!item || !color.isValid())
        return false;
    const QPointF local = item->mapFromScene(scenePos);
    if (!item->contains(local))
        return false;
    if (editor_->isBusy() || editor_->isPlaying())
        return false;
    const bool ok = fillAtStage(item->toCanvas(local), color);
    if (ok)
        setColor(color);
    return ok;
}

void BrushController::setColorDragActive(bool active)
{
    if (active == colorDrag_)
        return;
    colorDrag_ = active;
    emit colorDragChanged();
}

QObject* BrushController::canvas() const
{
    return canvas_.data();
}

void BrushController::setCanvas(QObject* canvas)
{
    auto* item = qobject_cast<QQuickItem*>(canvas);
    if (item == canvas_.data())
        return;
    canvas_ = item;
    emit canvasChanged();
}

// ------------------------------------------------------------------------------------------------------- persistência
void BrushController::setStatus(const QString& text)
{
    status_ = text;
    emit statusChanged();
}

void BrushController::persistLibrary()
{
    publishPreviews(); // a prévia de cada pincel acompanha os ajustes
    QString error;
    if (!library_.saveFile(dataDir_ + QStringLiteral("/biblioteca.json"), &error))
        setStatus(tr("Não foi possível guardar a biblioteca de pincéis: %1").arg(error));
}

void BrushController::persistColors()
{
    QSaveFile f(dataDir_ + QStringLiteral("/cores.json"));
    if (f.open(QIODevice::WriteOnly)) {
        f.write(colors_.serialize());
        f.commit();
    }
}

void BrushController::persistState()
{
    if (loadingControls_)
        return;
    const auto toolJson = [](const ToolState& s) {
        return QJsonObject{{"preset", s.presetId}, {"size", s.size}, {"opacity", s.opacity}, {"strength", s.strength}};
    };
    const QJsonObject root{{"paint", toolJson(paint_)},
                           {"erase", toolJson(erase_)},
                           {"smudge", toolJson(smudge_)},
                           {"tool", activeTool()},
                           {"eraserLinked", eraserLinked_},
                           {"color", color_.name(QColor::HexArgb)},
                           {"suggestedColor", suggested_.isValid() ? suggested_.name(QColor::HexArgb) : QString()},
                           {"inkColor", beforeSuggestion_.isValid() ? beforeSuggestion_.name(QColor::HexArgb) : QString()}};
    QSaveFile f(dataDir_ + QStringLiteral("/ferramentas.json"));
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        f.commit();
    }
}

void BrushController::loadState()
{
    QFile f(dataDir_ + QStringLiteral("/ferramentas.json"));
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonObject root = QJsonDocument::fromJson(f.read(64 * 1024)).object();
    const auto read = [this](const QJsonObject& o, ToolState& s) {
        const QString id = o.value(QLatin1String("preset")).toString();
        if (library_.find(id))
            s.presetId = id;
        const double size = o.value(QLatin1String("size")).toDouble(s.size);
        const double opacity = o.value(QLatin1String("opacity")).toDouble(s.opacity);
        const double strength = o.value(QLatin1String("strength")).toDouble(s.strength);
        if (std::isfinite(size))
            s.size = qBound(1.0, size, double(BrushSettings::kMaxUiWidth));
        if (std::isfinite(opacity))
            s.opacity = qBound(0.01, opacity, 1.0);
        if (std::isfinite(strength))
            s.strength = qBound(0.0, strength, 1.0);
    };
    read(root.value(QLatin1String("paint")).toObject(), paint_);
    read(root.value(QLatin1String("erase")).toObject(), erase_);
    read(root.value(QLatin1String("smudge")).toObject(), smudge_);
    eraserLinked_ = root.value(QLatin1String("eraserLinked")).toBool(true);
    const QString tool = root.value(QLatin1String("tool")).toString();
    tool_ = tool == QLatin1String("erase") ? Tool::Erase : tool == QLatin1String("smudge") ? Tool::Smudge : Tool::Paint;
    const QColor c(root.value(QLatin1String("color")).toString());
    if (c.isValid())
        color_ = c;
    suggested_ = QColor(root.value(QLatin1String("suggestedColor")).toString());
    beforeSuggestion_ = QColor(root.value(QLatin1String("inkColor")).toString());
}

} // namespace flippad
