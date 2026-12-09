// SelectionController, parte 2: filtros (com pré-visualização), cadeia de efeitos da camada e máscaras. Separado só para
// manter cada arquivo legível; a classe é a mesma.
#include "app/SelectionController.h"

#include <cmath>

#include <QHash>
#include <QVariantMap>

#include "app/EditorController.h"
#include "drawing/Filters.h"
#include "history/BatchCommands.h"
#include "history/Commands.h"

namespace flippad {

namespace {
const QList<EffectType> kFilterTypes = {EffectType::HueSaturation, EffectType::GaussianBlur, EffectType::Noise, EffectType::Sharpen,
                                        EffectType::LensBlur};
const QList<LayerMask> kMaskModes = {LayerMask::None, LayerMask::Clip, LayerMask::Alpha, LayerMask::Luminance};

QString summaryOf(const LayerEffect& e)
{
    switch (e.type) {
    case EffectType::HueSaturation:
        return QStringLiteral("%1° · %2% · %3%").arg(std::lround(e.hue)).arg(std::lround(e.saturation * 100)).arg(std::lround(e.brightness * 100));
    case EffectType::GaussianBlur:
    case EffectType::LensBlur:
        return QStringLiteral("%1 px").arg(double(e.radius), 0, 'f', 1);
    case EffectType::Noise:
        return QStringLiteral("%1%").arg(std::lround(e.amount * 100));
    case EffectType::Sharpen:
        return QStringLiteral("%1% · %2 px").arg(std::lround(e.amount * 100)).arg(double(e.radius), 0, 'f', 1);
    }
    return {};
}

// valores iniciais úteis (o padrão do formato é "sem efeito visível" para matiz/saturação/brilho)
LayerEffect defaultsFor(EffectType type)
{
    LayerEffect e;
    e.type = type;
    switch (type) {
    case EffectType::HueSaturation:
        e.hue = 30;
        break;
    case EffectType::GaussianBlur:
        e.radius = 3;
        break;
    case EffectType::Noise:
        e.amount = 0.25f;
        break;
    case EffectType::Sharpen:
        e.amount = 1.0f;
        e.radius = 1.5f;
        break;
    case EffectType::LensBlur:
        e.radius = 6;
        break;
    }
    return e;
}
} // namespace

QString SelectionController::effectLabel(EffectType type)
{
    switch (type) {
    case EffectType::HueSaturation:
        return tr("Matiz, saturação e brilho");
    case EffectType::GaussianBlur:
        return tr("Desfoque gaussiano");
    case EffectType::Noise:
        return tr("Ruído");
    case EffectType::Sharpen:
        return tr("Nitidez");
    case EffectType::LensBlur:
        return tr("Desfoque de lente");
    }
    return {};
}

QStringList SelectionController::filterTypes() const
{
    QStringList out;
    for (EffectType t : kFilterTypes)
        out << effectTypeName(t);
    return out;
}

QStringList SelectionController::filterLabels() const
{
    QStringList out;
    for (EffectType t : kFilterTypes)
        out << effectLabel(t);
    return out;
}

QVariantList SelectionController::filterControls() const
{
    QVariantList out;
    for (const auto& c : filterControls_)
        out << QVariant::fromValue(static_cast<QObject*>(c.get()));
    return out;
}

void SelectionController::rebuildFilterControls()
{
    filterControls_.clear();
    const auto add = [this](const QString& key, const QString& label, double from, double to, SliderControl::Scale scale,
                            SliderControl::Format format, double value, float LayerEffect::*field) {
        auto c = std::make_unique<SliderControl>(key, label, from, to, scale, format);
        c->setValue(value);
        connect(c.get(), &SliderControl::edited, this, [this, field](double v) {
            effect_.*field = float(v);
            updateFilterAllowed();
            emit filterChanged();
            schedulePreview();
        });
        filterControls_.push_back(std::move(c));
    };
    using S = SliderControl::Scale;
    using F = SliderControl::Format;
    switch (effect_.type) {
    case EffectType::HueSaturation:
        add(QStringLiteral("hue"), tr("Matiz"), -180, 180, S::Linear, F::Degrees, effect_.hue, &LayerEffect::hue);
        add(QStringLiteral("saturation"), tr("Saturação"), -1, 1, S::Linear, F::Percent, effect_.saturation, &LayerEffect::saturation);
        add(QStringLiteral("brightness"), tr("Brilho"), -1, 1, S::Linear, F::Percent, effect_.brightness, &LayerEffect::brightness);
        break;
    case EffectType::GaussianBlur:
        add(QStringLiteral("radius"), tr("Raio"), 0.5, 100, S::Logarithmic, F::Pixels, effect_.radius, &LayerEffect::radius);
        break;
    case EffectType::Noise:
        add(QStringLiteral("amount"), tr("Quantidade"), 0, 1, S::Linear, F::Percent, effect_.amount, &LayerEffect::amount);
        break;
    case EffectType::Sharpen:
        add(QStringLiteral("amount"), tr("Intensidade"), 0, 5, S::Linear, F::Percent, effect_.amount, &LayerEffect::amount);
        add(QStringLiteral("radius"), tr("Raio"), 0.5, 10, S::Logarithmic, F::Pixels, effect_.radius, &LayerEffect::radius);
        break;
    case EffectType::LensBlur:
        add(QStringLiteral("radius"), tr("Raio"), 1, 40, S::Linear, F::Pixels, effect_.radius, &LayerEffect::radius);
        break;
    }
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
        for (const auto& c : filterControls_) { // os controles mostram os valores novos
            const QString k = c->key();
            c->setValue(k == QLatin1String("hue") ? effect_.hue : k == QLatin1String("saturation") ? effect_.saturation
                        : k == QLatin1String("brightness") ? effect_.brightness : k == QLatin1String("amount") ? effect_.amount
                                                                                                    : effect_.radius);
        }
    updateFilterAllowed();
    emit filterChanged();
    schedulePreview();
}

void SelectionController::setFilterType(const QString& type)
{
    const std::optional<EffectType> t = effectTypeFromName(type);
    if (!t || !kFilterTypes.contains(*t) || (*t == effect_.type && !filterControls_.empty()))
        return;
    setDraftEffect(defaultsFor(*t));
}

void SelectionController::setFilterTarget(const QString& target)
{
    if (target != QLatin1String("selection") && target != QLatin1String("layer"))
        return;
    if (target == QLatin1String("selection") && mask_.isEmpty())
        return; // sem seleção só dá para filtrar a camada
    if (target == target_)
        return;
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
    target_ = mask_.isEmpty() ? QStringLiteral("layer") : QStringLiteral("selection");
    effect_ = defaultsFor(kFilterTypes.contains(t) ? t : EffectType::GaussianBlur);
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
    filterAllowed_ = true;
    filterControls_.clear();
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
    const QString label = effectLabel(effect.type);
    bool ok = false;
    if (target_ == QLatin1String("selection")) {
        const SelectionMask mask = mask_;
        const QRect limit = workspace();
        const EditIds edit = ids();
        int pixels = 0;
        ok = applyToFrames(tr("Filtro: %1").arg(label), layer.id, scopeIndexes(),
                           [&](const CelPtr& cel, const CelRaster& raster) { return filterCel(cel, raster, mask, {effect}, limit, edit); },
                           nullptr, &pixels);
        endFilterSession();
        setStatus(ok ? QString() : tr("Nada desenhado dentro da seleção."));
        return ok;
    }
    if (layer.effects.size() >= LayerEffect::kMaxPerLayer) {
        setStatus(tr("A camada já tem %1 efeitos.").arg(LayerEffect::kMaxPerLayer));
        return false;
    }
    Layer after = layer;
    after.effects << effect;
    endFilterSession();
    pushLayer(after, tr("Efeito: %1").arg(label));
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
        m.insert(QStringLiteral("summary"), summaryOf(e));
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
    pushLayer(after, enabled ? tr("Ligar efeito") : tr("Desligar efeito"));
}

void SelectionController::removeLayerEffect(int index)
{
    const AnimationDocument* d = doc();
    Layer after = d->layerAt(d->currentLayerIndex());
    if (index < 0 || index >= after.effects.size() || after.locked)
        return;
    after.effects.removeAt(index);
    pushLayer(after, tr("Remover efeito"));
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
    // Todos os quadros: o efeito da camada vale para a animação inteira. Cada desenho compartilhado é gravado uma vez.
    const QList<AnimationFrame> before = d->scene().frames;
    QList<AnimationFrame> after = before;
    QHash<const CelContent*, CelPtr> done;
    const QRect limit = workspace();
    const EditIds edit = ids();
    for (AnimationFrame& f : after) {
        const CelPtr cel = f.cel(layer.id);
        if (!cel)
            continue;
        auto it = done.find(cel.get());
        if (it == done.end())
            it = done.insert(cel.get(), bakeEffects(cel, editor_->engine()->celRaster(f.id(), layer.id), layer.effects, limit, edit).content);
        f.setCel(layer.id, it.value());
    }
    Layer cleared = layer;
    cleared.effects.clear();
    auto composite = std::make_unique<CompositeCommand>(tr("Aplicar efeitos definitivamente"));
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
    return {tr("Nenhuma"), tr("Recorte"), tr("Alfa"), tr("Luminância")};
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
    pushLayer(after, tr("Máscara: %1").arg(maskLabels().value(int(kMaskModes.indexOf(mask)))));
    setStatus(QString());
}

} // namespace flippad
