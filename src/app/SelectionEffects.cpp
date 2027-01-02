// SelectionController, parte 3 (Mega Update, Parte 2 — VFX): o catálogo de efeitos em grupos, a edição de um efeito
// que já está na cadeia da camada, as CHAVES de animação (keyframes) e a LINHA VIVA aplicada a desenhos. A classe é a
// mesma; o arquivo é separado só para manter cada um legível.
#include "app/SelectionController.h"

#include <algorithm>
#include <cmath>

#include <QColor>
#include <QHash>
#include <QVariantMap>

#include "app/BrushController.h"
#include "app/EditorController.h"
#include "app/EffectCatalog.h"
#include "domain/Effects.h"
#include "domain/Language.h"
#include "drawing/LineBoil.h"
#include "history/BatchCommands.h"
#include "history/Commands.h"

namespace flippad {

namespace {
const QStringList kEases = {QStringLiteral("linear"), QStringLiteral("smooth"), QStringLiteral("hold")};

qsizetype keyIndexAt(const LayerEffect& e, int frame)
{
    for (qsizetype i = 0; i < e.keys.size(); ++i)
        if (e.keys[i].frame == frame)
            return i;
    return -1;
}

// grava `values` como a chave do quadro `frame` (substitui a que existir; a lista fica em ordem)
bool putKey(LayerEffect& e, int frame, const std::array<float, EffectKey::kValues>& values)
{
    const qsizetype at = keyIndexAt(e, frame);
    if (at >= 0) {
        e.keys[at].values = values;
        return true;
    }
    if (e.keys.size() >= LayerEffect::kMaxKeys)
        return false;
    EffectKey k;
    k.frame = frame;
    k.values = values;
    const auto pos = std::lower_bound(e.keys.begin(), e.keys.end(), frame, [](const EffectKey& a, int f) { return a.frame < f; });
    e.keys.insert(pos, k);
    return true;
}

int fieldIndex(const QString& key)
{
    const QList<effects::Field>& all = effects::fields();
    for (qsizetype i = 0; i < all.size(); ++i)
        if (key == QLatin1String(all[i].key))
            return int(i);
    return -1;
}
} // namespace

// ------------------------------------------------------------------------------------------------ catálogo em grupos
QStringList SelectionController::filterGroups() const
{
    return effectui::groups();
}

QString SelectionController::filterGroup() const
{
    return group_.isEmpty() ? effectui::groups().value(0) : group_;
}

void SelectionController::setFilterGroup(const QString& group)
{
    if (group == group_ || !effectui::groups().contains(group))
        return;
    group_ = group;
    emit filterChanged();
}

QStringList SelectionController::groupTypes() const
{
    QStringList out;
    const QString g = filterGroup();
    for (EffectType t : effectui::types())
        if (effectui::group(t) == g)
            out << effectTypeName(t);
    return out;
}

QStringList SelectionController::groupLabels() const
{
    QStringList out;
    for (const QString& name : groupTypes())
        out << effectui::shortLabel(effectTypeFromName(name).value_or(EffectType::GaussianBlur));
    return out;
}

QString SelectionController::filterLabel() const
{
    return effectui::label(effect_.type);
}

QString SelectionController::filterDescription() const
{
    return effectui::description(effect_.type);
}

bool SelectionController::filterAnimated() const
{
    return effects::animated(effect_.type);
}

bool SelectionController::filterSeeded() const
{
    return effects::usesSeed(effect_.type) || effect_.type == EffectType::LineBoil;
}

bool SelectionController::filterUsesColor() const
{
    return effects::usesColor(effect_.type);
}

QString SelectionController::filterColor() const
{
    return QColor::fromRgba(effect_.color).name(QColor::HexRgb);
}

void SelectionController::setFilterColor(const QString& color)
{
    const QColor c(color);
    if (!c.isValid() || !filtering_ || c.rgba() == effect_.color)
        return;
    effect_.color = c.rgba() | 0xff000000u;
    emit filterChanged();
    schedulePreview();
}

QStringList SelectionController::outlineColors() const
{
    // tinta escura, branco e os tons do ateliê (o contorno costuma ser escuro ou branco; os outros são para efeito)
    return {QStringLiteral("#1e1e28"), QStringLiteral("#ffffff"), QStringLiteral("#2f5fb3"), QStringLiteral("#d9534f"),
            QStringLiteral("#f0a92b"), QStringLiteral("#3f9b6b")};
}

// ------------------------------------------------------------------------------------------------ editar um efeito da cadeia
bool SelectionController::editLayerEffect(int index)
{
    const AnimationDocument* d = doc();
    if (d->layerCount() == 0)
        return false;
    const Layer layer = d->layerAt(d->currentLayerIndex());
    if (index < 0 || index >= layer.effects.size())
        return false;
    if (layer.locked) {
        setStatus(tr("A camada atual está bloqueada."));
        return false;
    }
    cancelTransform();
    if (filtering_)
        endFilterSession();
    if (!editor_->prepareForEdit())
        return false;
    filtering_ = true;
    editIndex_ = index;
    target_ = QStringLiteral("layer");
    effect_ = layer.effects[index];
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

// ------------------------------------------------------------------------------------------------ chaves (keyframes)
int SelectionController::currentFrameNumber() const
{
    return doc()->currentIndex() + 1;
}

bool SelectionController::filterKeyable() const
{
    return filtering_ && target_ == QLatin1String("layer") && !effects::fieldsOf(effect_.type).isEmpty();
}

LayerEffect* SelectionController::keyedDraft()
{
    return filterKeyable() ? &effect_ : nullptr;
}

QVariantList SelectionController::filterKeys() const
{
    QVariantList out;
    const int current = doc()->currentIndex();
    for (const EffectKey& k : effect_.keys) {
        QVariantMap m;
        m.insert(QStringLiteral("frame"), k.frame);
        m.insert(QStringLiteral("label"), QString::number(k.frame + 1));
        m.insert(QStringLiteral("current"), k.frame == current);
        m.insert(QStringLiteral("ease"), kEases.value(int(k.ease)));
        out << m;
    }
    return out;
}

bool SelectionController::keyHere() const
{
    return keyIndexAt(effect_, doc()->currentIndex()) >= 0;
}

QString SelectionController::keyEase() const
{
    const qsizetype at = keyIndexAt(effect_, doc()->currentIndex());
    return at >= 0 ? kEases.value(int(effect_.keys[at].ease)) : QString();
}

void SelectionController::setKeyEase(const QString& ease)
{
    const qsizetype at = keyIndexAt(effect_, doc()->currentIndex());
    const int e = int(kEases.indexOf(ease));
    if (!filtering_ || at < 0 || e < 0 || int(effect_.keys[at].ease) == e)
        return;
    effect_.keys[at].ease = EffectKey::Ease(e);
    emit filterChanged();
    schedulePreview();
}

QStringList SelectionController::keyEases() const
{
    return kEases;
}

QStringList SelectionController::keyEaseLabels() const
{
    return {tr("Linear"), tr("Suave"), tr("Manter")};
}

bool SelectionController::recordKey()
{
    LayerEffect* e = keyedDraft();
    if (!e)
        return false;
    const int frame = doc()->currentIndex();
    if (!putKey(*e, frame, keyedValuesAt(*e, frame))) {
        setStatus(tr("Este efeito já tem %1 chaves.").arg(LayerEffect::kMaxKeys));
        return false;
    }
    emit filterChanged();
    schedulePreview();
    return true;
}

bool SelectionController::removeKey()
{
    LayerEffect* e = keyedDraft();
    if (!e)
        return false;
    const int frame = doc()->currentIndex();
    const qsizetype at = keyIndexAt(*e, frame);
    if (at < 0)
        return false;
    if (e->keys.size() == 1) // a última chave: o efeito fica parado no valor dela
        e->setValues(e->keys.first().values);
    e->keys.removeAt(at);
    refreshFilterControls();
    emit filterChanged();
    schedulePreview();
    return true;
}

void SelectionController::clearKeys()
{
    LayerEffect* e = keyedDraft();
    if (!e || e->keys.isEmpty())
        return;
    e->setValues(keyedValuesAt(*e, doc()->currentIndex())); // fica o valor que aparece agora
    e->keys.clear();
    refreshFilterControls();
    emit filterChanged();
    schedulePreview();
}

void SelectionController::goToKey(int frameIndex)
{
    if (frameIndex >= 0 && frameIndex < doc()->frameCount())
        editor_->selectFrame(frameIndex);
}

void SelectionController::editDraftValue(const QString& key, double value)
{
    const int field = fieldIndex(key);
    if (field >= 0 && !effect_.keys.isEmpty() && filterKeyable()) {
        // animado: o valor novo vira a chave deste quadro (os outros quadros seguem as chaves deles)
        const int frame = doc()->currentIndex();
        std::array<float, EffectKey::kValues> v = keyedValuesAt(effect_, frame);
        v[size_t(field)] = float(value);
        if (!putKey(effect_, frame, v))
            setStatus(tr("Este efeito já tem %1 chaves.").arg(LayerEffect::kMaxKeys));
    } else {
        effectui::setValue(effect_, key, value);
    }
    updateFilterAllowed();
    emit filterChanged();
    schedulePreview();
}

void SelectionController::refreshFilterControls()
{
    LayerEffect shown = effect_;
    shown.setValues(keyedValuesAt(effect_, doc()->currentIndex()));
    for (const auto& c : filterControls_)
        c->setValue(effectui::value(shown, c->key()));
}

void SelectionController::onFilterFrameChanged()
{
    if (effect_.keys.isEmpty())
        return;
    refreshFilterControls();
    emit filterChanged(); // a chave "deste quadro" mudou
}

// ------------------------------------------------------------------------------------------------ linha viva em desenhos
int SelectionController::applyBrushLineAnimation(QObject* brushes)
{
    const auto* b = qobject_cast<BrushController*>(brushes);
    if (!b)
        return 0;
    return applyLineAnimation(b->currentAnimation());
}

int SelectionController::applyLineAnimation(const StrokeAnimation& animation)
{
    cancelFilter();
    cancelTransform();
    if (!editor_->prepareForEdit())
        return 0;
    AnimationDocument* d = doc();
    const Layer layer = d->layerAt(d->currentLayerIndex());
    if (layer.locked) {
        setStatus(tr("A camada atual está bloqueada."));
        return 0;
    }
    const bool limited = !mask_.isEmpty();
    // um traço "está na seleção" quando a maior parte dos pontos dele está dentro
    const auto inside = [this](const Stroke& s) {
        int in = 0;
        for (const StrokePoint& p : s.points)
            if (mask_.coverageAt(QPoint(int(std::floor(p.x)), int(std::floor(p.y)))) > 127)
                ++in;
        return in * 2 >= int(s.points.size());
    };
    const EditIds edit = ids();
    const QList<AnimationFrame> before = d->scene().frames;
    QList<AnimationFrame> after = before;
    QHash<const CelContent*, CelPtr> done;
    int strokes = 0;
    for (int i : scopeIndexes()) {
        if (i < 0 || i >= after.size())
            continue;
        const CelPtr cel = after[i].cel(layer.id);
        if (!cel)
            continue;
        auto it = done.find(cel.get());
        if (it == done.end()) {
            QList<Stroke> list = cel->strokes();
            int changed = 0;
            for (Stroke& s : list) {
                Stroke probe = s;
                probe.brush.animation = StrokeAnimation::preset(LineAnimation::LineBoil);
                if (!probe.isAnimated() || (limited && !inside(s)) || s.brush.animation == animation)
                    continue; // só traços de pincel/borracha (mistura, balde e texto não se movem)
                s.brush.animation = animation;
                s.id = edit.stroke();
                ++changed;
            }
            strokes += changed;
            it = done.insert(cel.get(), changed ? CelContent::create(edit.content(), list) : cel);
        }
        after[i].setCel(layer.id, it.value());
    }
    if (strokes == 0) {
        setStatus(limited ? tr("Nenhum traço de pincel dentro da seleção.")
                          : tr("Nenhum traço de pincel neste desenho (imagens e preenchimentos: use Linha viva na camada)."));
        return 0;
    }
    applying_ = true;
    const QString text = animation.isStatic() ? later("Parar linha viva") : later("Aplicar linha viva");
    editor_->undoStack()->push(std::make_unique<FramesCommand>(d, text, before, d->currentFrameId(), after, d->currentFrameId()));
    applying_ = false;
    setStatus(animation.isStatic() ? (strokes == 1 ? tr("Linha viva parada em 1 traço.") : tr("Linha viva parada em %n traços.", nullptr, strokes))
                                   : (strokes == 1 ? tr("Linha viva em 1 traço.") : tr("Linha viva em %n traços.", nullptr, strokes)));
    return strokes;
}

int SelectionController::convertLineAnimation()
{
    cancelFilter();
    cancelTransform();
    if (!editor_->prepareForEdit())
        return 0;
    AnimationDocument* d = doc();
    const Layer layer = d->layerAt(d->currentLayerIndex());
    if (layer.locked) {
        setStatus(tr("A camada atual está bloqueada."));
        return 0;
    }
    const EditIds edit = ids();
    const QList<AnimationFrame> before = d->scene().frames;
    QList<AnimationFrame> after = before;
    int frames = 0;
    for (int i : scopeIndexes()) {
        if (i < 0 || i >= after.size())
            continue;
        const CelPtr cel = after[i].cel(layer.id);
        if (!cel || !cel->isAnimated())
            continue;
        // cada quadro recebe o seu desenho (mesmo um desenho exposto em vários quadros): a variação daquele quadro, parada
        QList<Stroke> list = cel->strokes();
        for (Stroke& s : list) {
            if (!s.isAnimated())
                continue;
            s = boil::animate(s, i);
            s.brush.animation = StrokeAnimation{};
            s.id = edit.stroke();
        }
        after[i].setCel(layer.id, CelContent::create(edit.content(), list));
        ++frames;
    }
    if (frames == 0) {
        setStatus(tr("Nada com linha viva nos quadros escolhidos."));
        return 0;
    }
    applying_ = true;
    editor_->undoStack()->push(std::make_unique<FramesCommand>(d, later("Converter linha viva em desenhos"), before, d->currentFrameId(),
                                                               after, d->currentFrameId()));
    applying_ = false;
    setStatus(frames == 1 ? tr("1 quadro com desenho próprio, parado e editável.") : tr("%n quadros com desenho próprio, parado e editável.", nullptr, frames));
    return frames;
}

} // namespace flippad
