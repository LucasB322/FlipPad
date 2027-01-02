// SelectionController, parte 2: filtros (com pré-visualização), cadeia de efeitos da camada e máscaras. Separado só para
// manter cada arquivo legível; a classe é a mesma.
#include "app/SelectionController.h"

#include <cmath>

#include <QHash>
#include <QVariantMap>

#include "app/EditorController.h"
#include "app/EffectCatalog.h"
#include "domain/Effects.h"
#include "domain/Language.h"
#include "drawing/Filters.h"
#include "history/BatchCommands.h"
#include "history/Commands.h"

namespace flippad {

namespace {
const QList<LayerMask> kMaskModes = {LayerMask::None, LayerMask::Clip, LayerMask::Alpha, LayerMask::Luminance};
constexpr const char* kMaskNames[] = {SAY_NOOP("Nenhuma"), SAY_NOOP("Recorte"), SAY_NOOP("Alfa"), SAY_NOOP("Luminância")}; // na mesma ordem

// Os controles antigos ainda estão no painel até ele saber da troca: são apagados depois, não agora (como nos pincéis). Apagados já,
// os novos poderiam nascer nos mesmos endereços, e o painel, que os reconhece por eles, continuaria ligado aos que não existem mais.
void releaseLater(std::vector<std::unique_ptr<SliderControl>>& controls)
{
    for (auto& c : controls)
        c.release()->deleteLater();
    controls.clear();
}
} // namespace

QString SelectionController::effectLabel(EffectType type)
{
    return effectui::label(type);
}

QStringList SelectionController::filterTypes() const
{
    QStringList out;
    for (EffectType t : effectui::types())
        out << effectTypeName(t);
    return out;
}

QStringList SelectionController::filterLabels() const
{
    QStringList out;
    for (EffectType t : effectui::types())
        out << effectui::label(t);
    return out;
}

QVariantList SelectionController::filterControls() const
{
    QVariantList out;
    for (const auto& c : filterControls_)
        out << QVariant::fromValue(static_cast<QObject*>(c.get()));
    return out;
}

// Os controles vêm do catálogo (EffectCatalog): cada um edita um campo do rascunho. Com chaves de animação, mexer num
// valor grava (ou atualiza) a chave do quadro atual — como no "auto-key" dos programas de animação.
void SelectionController::rebuildFilterControls()
{
    releaseLater(filterControls_);
    for (const effectui::Control& spec : effectui::controls(effect_.type)) {
        auto c = std::make_unique<SliderControl>(spec.key, spec.label, spec.from, spec.to, spec.scale, spec.format);
        const QString key = spec.key;
        connect(c.get(), &SliderControl::edited, this, [this, key](double v) { editDraftValue(key, v); });
        filterControls_.push_back(std::move(c));
    }
    refreshFilterControls();
}

void SelectionController::updateFilterAllowed()
{
    bool allowed = true;
    if (filtering_ && effect_.type == EffectType::LensBlur) {
        // Desfoque de lente: recurso opcional condicionado ao desempenho (custo ~ pixels × altura do disco)
        // área que o filtro realmente percorre: a tinta da célula atual (mais o alcance), e dentro da seleção se for o alvo
        const AnimationDocument* d = doc();
        const int r = filters::reach(effect_);
        QRect area = editor_->engine()->celRaster(d->currentFrameId(), d->currentLayerId()).rect().adjusted(-r, -r, r, r);
        if (target_ == QLatin1String("selection") && !mask_.isEmpty())
            area = area.intersected(mask_.bounds().adjusted(-r, -r, r, r));
        area = area.intersected(workspace());
        allowed = filters::lensCost(area.size(), effect_.radius) <= filters::kLensBudget;
    }
    if (allowed != filterAllowed_) {
        filterAllowed_ = allowed;
        setStatus(allowed ? QString() : tr("Desfoque de lente pesado demais para esta área: diminua o raio ou a seleção."));
    }
}

void SelectionController::setDraftEffect(const LayerEffect& effect)
{
    const bool typeChanged = effect.type != effect_.type;
    effect_ = effect;
    if (typeChanged)
        rebuildFilterControls();
    else
        refreshFilterControls(); // os controles mostram os valores novos
    updateFilterAllowed();
    emit filterChanged();
    schedulePreview();
}

void SelectionController::setFilterType(const QString& type)
{
    const std::optional<EffectType> t = effectTypeFromName(type);
    if (!t || !effectui::types().contains(*t) || (*t == effect_.type && !filterControls_.empty()) || editIndex_ >= 0)
        return;
    if (target_ == QLatin1String("selection") && effects::animated(*t))
        target_ = QStringLiteral("layer"); // efeitos que mudam com o tempo só existem na camada
    group_ = effectui::group(*t);
    setDraftEffect(effectui::defaults(*t));
}

void SelectionController::setFilterTarget(const QString& target)
{
    if (target != QLatin1String("selection") && target != QLatin1String("layer"))
        return;
    if (target == QLatin1String("selection") && mask_.isEmpty())
        return; // sem seleção só dá para filtrar a camada
    if (target == target_)
        return;
    if (target == QLatin1String("selection") && (editIndex_ >= 0 || effects::animated(effect_.type) || !effect_.keys.isEmpty())) {
        setStatus(tr("Efeitos animados e com chaves ficam na camada (na seleção, o filtro vira pixels de um quadro só)."));
        return;
    }
    target_ = target;
    updateFilterAllowed();
    emit filterChanged();
    refreshOverlay();
    schedulePreview();
}

void SelectionController::setMonochrome(bool mono)
{
    if (mono == effect_.monochrome)
        return;
    effect_.monochrome = mono;
    emit filterChanged();
    schedulePreview();
}

void SelectionController::reseedNoise()
{
    effect_.seed = effect_.seed * 1664525u + 1013904223u;
    if (effect_.seed == 0)
        effect_.seed = 1;
    effect_.boil.seed = effect_.boil.seed * 1664525u + 1013904223u; // linha viva na camada
    schedulePreview();
}

bool SelectionController::beginFilter(const QString& type)
{
    cancelTransform();
    if (!editor_->prepareForEdit())
        return false;
    const AnimationDocument* d = doc();
    if (d->layerAt(d->currentLayerIndex()).locked) {
        setStatus(tr("A camada atual está bloqueada."));
        return false;
    }
    const EffectType t = type.isEmpty() ? (filtering_ ? effect_.type : EffectType::GaussianBlur)
                                        : effectTypeFromName(type).value_or(EffectType::GaussianBlur);
    filtering_ = true;
    editIndex_ = -1;
    target_ = mask_.isEmpty() || effects::animated(t) ? QStringLiteral("layer") : QStringLiteral("selection");
    effect_ = effectui::defaults(effectui::types().contains(t) ? t : EffectType::GaussianBlur);
    group_ = effectui::group(effect_.type);
    rebuildFilterControls();
    filterAllowed_ = true;
    updateFilterAllowed();
    setStatus(filterAllowed_ ? QString() : status_);
    emit filterChanged();
    refreshOverlay();
    schedulePreview();
    return true;
}

void SelectionController::endFilterSession()
{
    previewTimer_.stop();
    filtering_ = false;
    editIndex_ = -1;
    filterAllowed_ = true;
    releaseLater(filterControls_);
    editor_->renderer()->clearPreviewOverride();
    editor_->renderer()->clearDraftEffects();
    emit filterChanged();
    refreshOverlay();
}

void SelectionController::cancelFilter()
{
    if (!filtering_)
        return;
    endFilterSession();
    setStatus(tr("Filtro cancelado."));
}

bool SelectionController::confirmFilter()
{
    if (!filtering_ || !filterAllowed_)
        return false;
    if (!editor_->prepareForEdit())
        return false;
    AnimationDocument* d = doc();
    const Layer layer = d->layerAt(d->currentLayerIndex());
    if (layer.locked) {
        setStatus(tr("A camada atual está bloqueada."));
        return false;
    }
    const LayerEffect effect = effect_;
    const QString label = keptText(effectui::labelSource(effect.type)); // o nome do passo é traduzido quando alguém o lê
    bool ok = false;
    if (target_ == QLatin1String("selection")) {
        const SelectionMask mask = mask_;
        const QRect limit = workspace();
        const EditIds edit = ids();
        int pixels = 0;
        ok = applyToFrames(later("Filtro: %1", label), layer.id, scopeIndexes(),
                           [&](const CelPtr& cel, const CelRaster& raster) { return filterCel(cel, raster, mask, {effect}, limit, edit); },
                           nullptr, &pixels);
        endFilterSession();
        setStatus(ok ? QString() : tr("Nada desenhado dentro da seleção."));
        return ok;
    }
    Layer after = layer;
    if (editIndex_ >= 0) { // ajustando um efeito que já está na cadeia
        if (editIndex_ >= after.effects.size()) {
            endFilterSession();
            return false;
        }
        const bool same = after.effects[editIndex_] == effect;
        after.effects[editIndex_] = effect;
        endFilterSession();
        if (!same)
            pushLayer(after, later("Editar efeito: %1", label));
        setStatus(QString());
        return !same;
    }
    if (layer.effects.size() >= LayerEffect::kMaxPerLayer) {
        setStatus(tr("A camada já tem %1 efeitos.").arg(LayerEffect::kMaxPerLayer));
        return false;
    }
    after.effects << effect;
    endFilterSession();
    pushLayer(after, later("Efeito: %1", label));
    setStatus(QString());
    return true;
}

// ------------------------------------------------------------------------------------------------ cadeia da camada
QVariantList SelectionController::layerEffects() const
{
    QVariantList out;
    const AnimationDocument* d = doc();
    if (d->layerCount() == 0)
        return out;
    for (const LayerEffect& e : d->layerAt(d->currentLayerIndex()).effects) {
        QVariantMap m;
        m.insert(QStringLiteral("type"), effectTypeName(e.type));
        m.insert(QStringLiteral("label"), effectLabel(e.type));
        m.insert(QStringLiteral("summary"), effectui::summary(e));
        m.insert(QStringLiteral("animated"), effectVaries(e));
        m.insert(QStringLiteral("enabled"), e.enabled);
        out << m;
    }
    return out;
}

void SelectionController::setLayerEffectEnabled(int index, bool enabled)
{
    const AnimationDocument* d = doc();
    Layer after = d->layerAt(d->currentLayerIndex());
    if (index < 0 || index >= after.effects.size() || after.effects[index].enabled == enabled || after.locked)
        return;
    after.effects[index].enabled = enabled;
    pushLayer(after, enabled ? later("Ligar efeito") : later("Desligar efeito"));
}

void SelectionController::removeLayerEffect(int index)
{
    const AnimationDocument* d = doc();
    Layer after = d->layerAt(d->currentLayerIndex());
    if (index < 0 || index >= after.effects.size() || after.locked)
        return;
    after.effects.removeAt(index);
    pushLayer(after, later("Remover efeito"));
}

bool SelectionController::bakeLayerEffects()
{
    cancelFilter();
    cancelTransform();
    if (!editor_->prepareForEdit())
        return false;
    AnimationDocument* d = doc();
    const Layer layer = d->layerAt(d->currentLayerIndex());
    if (layer.locked) {
        setStatus(tr("A camada atual está bloqueada."));
        return false;
    }
    if (layer.effects.isEmpty())
        return false;
    // Todos os quadros: o efeito da camada vale para a animação inteira. Cada desenho compartilhado é gravado uma vez —
    // menos quando algum efeito muda com o quadro (keyframes, animados, linha viva): aí cada quadro recebe o seu.
    const QList<AnimationFrame> before = d->scene().frames;
    QList<AnimationFrame> after = before;
    QHash<const CelContent*, CelPtr> done;
    const QRect limit = workspace();
    const EditIds edit = ids();
    const bool varies = std::any_of(layer.effects.cbegin(), layer.effects.cend(), [](const LayerEffect& e) { return effectVaries(e); });
    for (int i = 0; i < after.size(); ++i) {
        AnimationFrame& f = after[i];
        const CelPtr cel = f.cel(layer.id);
        if (!cel)
            continue;
        const QList<LayerEffect> chain = effectsAt(layer.effects, i);
        if (varies) {
            f.setCel(layer.id, bakeEffects(cel, editor_->engine()->celRaster(f.id(), layer.id), chain, limit, edit).content);
            continue;
        }
        auto it = done.find(cel.get());
        if (it == done.end())
            it = done.insert(cel.get(), bakeEffects(cel, editor_->engine()->celRaster(f.id(), layer.id), chain, limit, edit).content);
        f.setCel(layer.id, it.value());
    }
    Layer cleared = layer;
    cleared.effects.clear();
    auto composite = std::make_unique<CompositeCommand>(later("Aplicar efeitos definitivamente"));
    composite->add(std::make_unique<FramesCommand>(d, QString(), before, d->currentFrameId(), after, d->currentFrameId()));
    composite->add(std::make_unique<UpdateLayerCommand>(d, layer.id, layer, cleared, QString()));
    applying_ = true;
    editor_->undoStack()->push(std::move(composite));
    applying_ = false;
    setStatus(QString());
    return true;
}

QString SelectionController::layerMask() const
{
    const AnimationDocument* d = doc();
    return d->layerCount() ? layerMaskName(d->layerAt(d->currentLayerIndex()).mask) : QStringLiteral("none");
}

bool SelectionController::canMask() const
{
    return doc()->currentLayerIndex() > 0; // a camada de baixo de todas não tem onde se apoiar
}

QStringList SelectionController::maskModes() const
{
    QStringList out;
    for (LayerMask m : kMaskModes)
        out << layerMaskName(m);
    return out;
}

QStringList SelectionController::maskLabels() const
{
    QStringList out;
    for (const char* name : kMaskNames)
        out << tr(name);
    return out;
}

void SelectionController::setLayerMask(const QString& name)
{
    const std::optional<LayerMask> parsed = layerMaskFromName(name);
    if (!parsed)
        return; // nome desconhecido
    const LayerMask mask = *parsed;
    const AnimationDocument* d = doc();
    Layer after = d->layerAt(d->currentLayerIndex());
    if (after.mask == mask)
        return;
    if (mask != LayerMask::None && !canMask()) {
        setStatus(tr("A camada de baixo de todas não pode usar máscara."));
        return;
    }
    if (after.locked) {
        setStatus(tr("A camada atual está bloqueada."));
        return;
    }
    after.mask = mask;
    pushLayer(after, later("Máscara: %1", keptText(QString::fromUtf8(kMaskNames[kMaskModes.indexOf(mask)]), "flippad::SelectionController")));
    setStatus(QString());
}

} // namespace flippad
