#include "app/TimelineController.h"

#include <cmath>

#include <QHash>
#include <QPainter>
#include <QSet>

#include "app/UiPreferences.h"
#include "domain/Language.h"
#include "drawing/LayerComposite.h"
#include "drawing/StrokeRenderer.h"
#include "history/BatchCommands.h"
#include "history/Commands.h"
#include "timeline/TickModel.h"
#include "timeline/TimelineModel.h"

namespace flippad {

namespace {
QList<AnimationFrame> framesOf(const AnimationDocument* doc)
{
    return doc->scene().frames; // cópia rasa: ids, exposições e ponteiros de conteúdo imutável
}

bool sameFrames(const QList<AnimationFrame>& a, const QList<AnimationFrame>& b)
{
    if (a.size() != b.size())
        return false;
    for (int i = 0; i < a.size(); ++i)
        if (a[i].id() != b[i].id() || a[i].holdCount() != b[i].holdCount() || a[i].cels() != b[i].cels())
            return false;
    return true;
}

} // namespace

TimelineController::TimelineController(EditorController* editor, const QString& settingsPath, QObject* parent)
    : QObject(parent)
    , editor_(editor)
    , settings_(settingsPath.isEmpty() ? UiPreferences::defaultPath() : settingsPath, QSettings::IniFormat)
    , onionOpacity_(std::make_unique<SliderControl>(QStringLiteral("onionOpacity"), SAY_NOOP("Opacidade"), 0.05, 1.0,
                                                    SliderControl::Scale::Linear, SliderControl::Format::Percent))
{
    onLanguageChange(this, &TimelineController::languageChanged);
    onLanguageChange(this, [this] { setStatus(QString()); }); // um aviso antigo não fica no idioma de antes
    onLanguageChange(this, &TimelineController::selectionChanged);
    // Preferências da vista (não do projeto): quantos fantasmas, opacidade, cor e zoom da timeline.
    settings_.beginGroup(QStringLiteral("timeline"));
    const auto readInt = [this](const char* key, int fallback, int lo, int hi) {
        bool ok = false;
        const int v = settings_.value(QLatin1String(key)).toInt(&ok);
        return ok ? qBound(lo, v, hi) : fallback;
    };
    onionBefore_ = readInt("onionBefore", 1, 0, kMaxOnionFrames);
    onionAfter_ = readInt("onionAfter", 1, 0, kMaxOnionFrames);
    onionTint_ = settings_.value(QStringLiteral("onionTint"), false).toBool();
    bool ok = false;
    const double opacity = settings_.value(QStringLiteral("onionOpacity")).toDouble(&ok);
    onionOpacity_->setValue(ok && std::isfinite(opacity) ? opacity : 0.35);
    const double cw = settings_.value(QStringLiteral("cellWidth")).toDouble(&ok);
    if (ok && std::isfinite(cw))
        cellWidth_ = qBound(kMinCellWidth, cw, kMaxCellWidth);
    const double rh = settings_.value(QStringLiteral("rowHeight")).toDouble(&ok);
    if (ok && std::isfinite(rh) && rh > 0)
        rowHeight_ = qBound(kMinRow, rh, kMaxRow);
    settings_.endGroup();
    connect(onionOpacity_.get(), &SliderControl::edited, this, [this] {
        saveOnion();
        emit onionChanged();
    });
    connect(editor_, &EditorController::sessionChanged, this, &TimelineController::onSessionChanged);
    onSessionChanged();
}

TimelineController::~TimelineController()
{
    if (editor_ && editor_->timeline())
        editor_->timeline()->setSelection(nullptr);
}

void TimelineController::onSessionChanged()
{
    for (const auto& c : std::as_const(sessionConnections_))
        disconnect(c);
    sessionConnections_.clear();
    if (selection_ && editor_->timeline())
        editor_->timeline()->setSelection(nullptr);
    clipboard_.clear(); // quadros de outro projeto apontam para camadas que não existem aqui
    // O modelo antigo só morre depois de a tela receber o novo. A lista da timeline reconhece o modelo pelo endereço: se o antigo
    // fosse apagado antes, o novo poderia nascer no mesmo lugar da memória, a lista acharia que nada mudou e continuaria
    // mostrando os quadros do projeto anterior (visto no Windows). Ele sai antes da seleção, para a qual aponta.
    const std::unique_ptr<FrameSelection> oldSelection = std::move(selection_);
    const std::unique_ptr<QAbstractItemModel> oldTicks = std::move(ticks_);
    selection_ = std::make_unique<FrameSelection>(doc());
    ticks_ = std::make_unique<TickModel>(doc(), selection_.get());
    emit sessionModelsChanged();
    editor_->timeline()->setSelection(selection_.get());
    AnimationDocument* d = doc();
    sessionConnections_ << connect(selection_.get(), &FrameSelection::changed, this, &TimelineController::selectionChanged);
    sessionConnections_ << connect(d, &AnimationDocument::currentFrameChanged, this, [this] {
        selection_->followCurrent();
        emit framesChanged();
    });
    const auto frames = [this] { emit framesChanged(); emit zoomChanged(); emit layersChanged(); };
    sessionConnections_ << connect(d, &AnimationDocument::frameInserted, this, frames);
    sessionConnections_ << connect(d, &AnimationDocument::frameRemoved, this, frames);
    sessionConnections_ << connect(d, &AnimationDocument::frameMoved, this, frames);
    sessionConnections_ << connect(d, &AnimationDocument::frameHoldChanged, this, frames);
    sessionConnections_ << connect(d, &AnimationDocument::playbackModeChanged, this, &TimelineController::playbackModeChanged);
    const auto layers = [this] { emit layersChanged(); };
    sessionConnections_ << connect(d, &AnimationDocument::layerChanged, this, layers);
    sessionConnections_ << connect(d, &AnimationDocument::currentLayerChanged, this, layers);
    sessionConnections_ << connect(d, &AnimationDocument::compositionChanged, this, layers);
    emit selectionChanged();
    emit clipboardChanged();
    emit framesChanged();
    emit zoomChanged();
    emit playbackModeChanged();
    emit layersChanged();
}

void TimelineController::setStatus(const QString& text)
{
    status_ = text;
    emit statusChanged();
}

QString TimelineController::selectionLabel() const
{
    const QList<int> idx = selection_->indexes();
    if (idx.isEmpty())
        return {};
    if (idx.size() == 1)
        return tr("Quadro %1").arg(idx.first() + 1);
    const bool contiguous = idx.last() - idx.first() + 1 == idx.size();
    return contiguous ? tr("Quadros %1–%2 (%3)").arg(idx.first() + 1).arg(idx.last() + 1).arg(idx.size())
                      : tr("%1 quadros").arg(idx.size());
}

int TimelineController::currentHold() const
{
    return doc()->frameAt(doc()->currentIndex()).holdCount();
}

int TimelineController::totalTicks() const
{
    return doc()->totalHoldCount();
}

bool TimelineController::commit(const QString& text, const QList<AnimationFrame>& after, FrameId currentAfter,
                                const QList<FrameId>& selectAfter, int mergeId)
{
    const QList<AnimationFrame> before = framesOf(doc());
    if (sameFrames(before, after)) {
        selection_->setIds(selectAfter, selectAfter.isEmpty() ? kInvalidFrameId : selectAfter.first());
        return false;
    }
    editor_->undoStack()->push(std::make_unique<FramesCommand>(doc(), text, before, doc()->currentFrameId(), after, currentAfter, mergeId));
    selection_->setIds(selectAfter, selectAfter.isEmpty() ? kInvalidFrameId : selectAfter.first());
    return true;
}

// ------------------------------------------------------------------------------------------------ seleção
void TimelineController::clickFrame(int index, int modifiers)
{
    if (index < 0 || index >= doc()->frameCount())
        return;
    if (modifiers & 1)
        selection_->extendTo(index);
    else if (modifiers & 2)
        selection_->toggle(index);
    else
        selection_->selectOnly(index);
    if (selection_->contains(doc()->frameAt(index).id()))
        editor_->selectFrame(index); // o quadro tocado vira o atual (a seleção já o contém)
}

QAbstractItemModel* TimelineController::ticks() const
{
    return ticks_.get();
}

void TimelineController::clickCell(int frameIndex, int row, int modifiers)
{
    const int layerIndex = doc()->layerCount() - 1 - row;
    if (layerIndex >= 0 && layerIndex < doc()->layerCount())
        editor_->selectLayer(doc()->layerAt(layerIndex).id);
    clickFrame(frameIndex, modifiers);
}

void TimelineController::dragSelectTo(int index)
{
    if (index < 0 || index >= doc()->frameCount())
        return;
    selection_->extendTo(index);
    editor_->selectFrame(index);
}

void TimelineController::selectRange(int first, int last)
{
    selection_->selectRange(first, last);
    const QList<int> idx = selection_->indexes();
    if (!idx.isEmpty() && !idx.contains(doc()->currentIndex()))
        editor_->selectFrame(idx.first());
}

void TimelineController::selectAll()
{
    selection_->selectAll();
}

void TimelineController::extendSelection(int delta)
{
    const int target = qBound(0, doc()->currentIndex() + delta, doc()->frameCount() - 1);
    selection_->extendTo(target);
    editor_->selectFrame(target);
}

void TimelineController::scrubTo(int index)
{
    editor_->selectFrame(qBound(0, index, doc()->frameCount() - 1));
}

bool TimelineController::isSelected(int index) const
{
    return index >= 0 && index < doc()->frameCount() && selection_->contains(doc()->frameAt(index).id());
}

// ------------------------------------------------------------------------------------------------ quadros
void TimelineController::addFrame()
{
    if (!editor_->prepareForEdit())
        return;
    QList<AnimationFrame> frames = framesOf(doc());
    const QList<int> idx = selection_->indexes();
    const int at = (idx.isEmpty() ? doc()->currentIndex() : idx.last()) + 1;
    const AnimationFrame fresh(doc()->allocateFrameId());
    frames.insert(at, fresh);
    commit(later("Novo quadro"), frames, fresh.id(), {fresh.id()});
}

void TimelineController::duplicateSelection()
{
    if (!editor_->prepareForEdit())
        return;
    QList<AnimationFrame> frames = framesOf(doc());
    QList<FrameId> copies;
    // de trás para frente: inserir não desloca os trechos que ainda faltam
    const auto runs = selection_->runs();
    for (auto run = runs.crbegin(); run != runs.crend(); ++run) {
        QList<AnimationFrame> block;
        for (int i = run->first; i <= run->second; ++i) {
            block << frames[i].duplicated(doc()->allocateFrameId());
            copies.prepend(block.last().id());
        }
        for (int k = 0; k < block.size(); ++k)
            frames.insert(run->second + 1 + k, block[k]);
    }
    // a ordem de `copies` deve seguir a timeline
    QList<FrameId> ordered;
    for (const AnimationFrame& f : frames)
        if (copies.contains(f.id()))
            ordered << f.id();
    commit(copies.size() == 1 ? later("Duplicar quadro") : later("Duplicar %1 quadros", copies.size()), frames, ordered.first(),
           ordered);
}

void TimelineController::deleteSelection()
{
    removeSelection(QString());
}

void TimelineController::removeSelection(const QString& text)
{
    if (!editor_->prepareForEdit())
        return;
    const QList<int> idx = selection_->indexes();
    if (idx.isEmpty())
        return;
    QList<AnimationFrame> frames = framesOf(doc());
    for (int k = int(idx.size()) - 1; k >= 0; --k)
        frames.removeAt(idx[k]);
    if (frames.isEmpty()) // excluir tudo: fica um quadro vazio (o flipbook nunca fica sem página)
        frames << AnimationFrame(doc()->allocateFrameId());
    const FrameId current = frames.at(qMin(idx.first(), int(frames.size()) - 1)).id();
    commit(!text.isEmpty() ? text : idx.size() == 1 ? later("Excluir quadro") : later("Excluir %1 quadros", idx.size()), frames, current,
           {current});
}

void TimelineController::copySelection()
{
    clipboard_.clear();
    for (int i : selection_->indexes())
        clipboard_ << doc()->frameAt(i);
    setStatus(clipboard_.size() == 1 ? tr("1 quadro copiado.") : tr("%1 quadros copiados.").arg(clipboard_.size()));
    emit clipboardChanged();
}

void TimelineController::cutSelection()
{
    if (editor_->isBusy())
        return;
    copySelection();
    const int n = int(clipboard_.size());
    removeSelection(n == 1 ? later("Recortar quadro") : later("Recortar %1 quadros", n)); // copiar + excluir, um passo
    setStatus(n == 1 ? tr("1 quadro recortado.") : tr("%1 quadros recortados.").arg(n));
}

void TimelineController::paste()
{
    if (clipboard_.isEmpty() || !editor_->prepareForEdit())
        return;
    QList<AnimationFrame> frames = framesOf(doc());
    const QList<int> idx = selection_->indexes();
    int at = (idx.isEmpty() ? doc()->currentIndex() : idx.last()) + 1;
    QList<FrameId> pasted;
    for (const AnimationFrame& f : std::as_const(clipboard_)) {
        AnimationFrame copy = f.duplicated(doc()->allocateFrameId()); // ids novos: dá para colar várias vezes
        frames.insert(at++, copy);
        pasted << copy.id();
    }
    commit(pasted.size() == 1 ? later("Colar quadro") : later("Colar %1 quadros", pasted.size()), frames, pasted.first(), pasted);
}

void TimelineController::moveSelectionTo(int gap)
{
    if (!editor_->prepareForEdit())
        return;
    const QList<int> idx = selection_->indexes();
    if (idx.isEmpty())
        return;
    QList<AnimationFrame> frames = framesOf(doc());
    gap = qBound(0, gap, int(frames.size()));
    QList<AnimationFrame> block;
    QList<FrameId> ids;
    int before = 0;
    for (int k = int(idx.size()) - 1; k >= 0; --k) {
        block.prepend(frames.takeAt(idx[k]));
        if (idx[k] < gap)
            ++before;
    }
    for (const AnimationFrame& f : block)
        ids << f.id();
    const int at = gap - before;
    for (int k = 0; k < block.size(); ++k)
        frames.insert(at + k, block[k]);
    commit(block.size() == 1 ? later("Mover quadro") : later("Mover %1 quadros", block.size()), frames, doc()->currentFrameId(), ids);
}

void TimelineController::moveSelectionBy(int delta)
{
    const QList<int> idx = selection_->indexes();
    if (idx.isEmpty() || delta == 0)
        return;
    if (delta < 0)
        moveSelectionTo(qMax(0, idx.first() + delta));
    else
        moveSelectionTo(qMin(doc()->frameCount(), idx.last() + 1 + delta));
}

void TimelineController::setSelectionHold(int hold)
{
    if (!editor_->prepareForEdit())
        return;
    hold = qBound(1, hold, AnimationDocument::kMaxHold);
    QList<AnimationFrame> frames = framesOf(doc());
    QList<FrameId> ids;
    for (int i : selection_->indexes()) {
        frames[i].setHoldCount(hold);
        ids << frames[i].id();
    }
    commit(later("Exposição: %1", hold), frames, doc()->currentFrameId(), ids);
}

void TimelineController::changeSelectionHold(int delta)
{
    if (!editor_->prepareForEdit())
        return;
    QList<AnimationFrame> frames = framesOf(doc());
    QList<FrameId> ids;
    for (int i : selection_->indexes()) {
        frames[i].setHoldCount(qBound(1, frames[i].holdCount() + delta, AnimationDocument::kMaxHold));
        ids << frames[i].id();
    }
    commit(delta > 0 ? later("Aumentar exposição") : later("Diminuir exposição"), frames, doc()->currentFrameId(), ids);
}

void TimelineController::dragHold(int index, int hold)
{
    if (index < 0 || index >= doc()->frameCount() || !editor_->prepareForEdit())
        return;
    if (holdDragId_ == 0)
        holdDragId_ = ++holdDragCounter_;
    QList<AnimationFrame> frames = framesOf(doc());
    frames[index].setHoldCount(qBound(1, hold, AnimationDocument::kMaxHold));
    QList<FrameId> ids;
    for (int i : selection_->indexes())
        ids << frames[i].id();
    commit(later("Ajustar exposição"), frames, doc()->currentFrameId(), ids, holdDragId_);
}

void TimelineController::endHoldDrag()
{
    holdDragId_ = 0; // o próximo arraste começa outro passo
}

// ------------------------------------------------------------------------------------------------ conteúdo
QList<LayerId> TimelineController::contentLayers(QString* refusal) const
{
    QList<LayerId> out;
    if (!scopeAll_) {
        const Layer& l = doc()->layerAt(doc()->currentLayerIndex());
        if (l.locked)
            *refusal = tr("A camada \"%1\" está bloqueada.").arg(l.name);
        else
            out << l.id;
        return out;
    }
    for (int i = 0; i < doc()->layerCount(); ++i)
        if (!doc()->layerAt(i).locked)
            out << doc()->layerAt(i).id;
    if (out.isEmpty())
        *refusal = tr("Todas as camadas estão bloqueadas.");
    return out;
}

void TimelineController::mirrorSelection(bool horizontal)
{
    if (!editor_->prepareForEdit())
        return;
    QString refusal;
    const QList<LayerId> layers = contentLayers(&refusal);
    if (layers.isEmpty()) {
        setStatus(refusal);
        return;
    }
    const QRect stage(0, 0, doc()->settings().canvasWidth, doc()->settings().canvasHeight);
    QList<AnimationFrame> frames = framesOf(doc());
    QHash<const CelContent*, CelPtr> done; // um desenho exposto em vários quadros vira UM desenho espelhado
    QList<FrameId> ids;
    AnimationDocument* d = doc();
    for (int i : selection_->indexes()) {
        ids << frames[i].id();
        for (LayerId layer : layers) {
            const CelPtr cel = frames[i].cel(layer);
            if (!cel)
                continue;
            CelPtr& mirrored = done[cel.get()];
            if (!mirrored)
                mirrored = cel->mirrored(d->allocateContentId(), horizontal ? Qt::Horizontal : Qt::Vertical, stage,
                                         [d] { return d->allocateStrokeId(); });
            frames[i].setCel(layer, mirrored);
        }
    }
    if (!commit(horizontal ? later("Espelhar na horizontal") : later("Espelhar na vertical"), frames, d->currentFrameId(), ids))
        setStatus(tr("Nada para espelhar na seleção."));
    else if (scopeAll_ && layers.size() < d->layerCount())
        setStatus(tr("Camadas bloqueadas ficaram como estavam."));
}

void TimelineController::clearSelection()
{
    if (!editor_->prepareForEdit())
        return;
    QString refusal;
    const QList<LayerId> layers = contentLayers(&refusal);
    if (layers.isEmpty()) {
        setStatus(refusal);
        return;
    }
    QList<AnimationFrame> frames = framesOf(doc());
    QList<FrameId> ids;
    for (int i : selection_->indexes()) {
        ids << frames[i].id();
        for (LayerId layer : layers)
            frames[i].setCel(layer, nullptr);
    }
    if (!commit(later("Limpar quadros"), frames, doc()->currentFrameId(), ids))
        setStatus(tr("A seleção já está vazia."));
}

// ------------------------------------------------------------------------------------------------ camadas
QStringList TimelineController::blendModes() const
{
    QStringList out;
    for (int i = 0; i <= int(LayerBlend::Add); ++i)
        out << layerBlendName(LayerBlend(i));
    return out;
}

QStringList TimelineController::blendLabels() const
{
    return {tr("Normal"), tr("Multiplicar"), tr("Tela"), tr("Sobrepor"), tr("Escurecer"), tr("Clarear"), tr("Adicionar")};
}

QString TimelineController::currentLayerBlend() const
{
    return layerBlendName(doc()->layerAt(doc()->currentLayerIndex()).blend);
}

bool TimelineController::canMergeDown() const
{
    return doc()->currentLayerIndex() > 0;
}

void TimelineController::duplicateLayer(qulonglong layerId)
{
    const int index = doc()->indexOfLayer(LayerId(layerId));
    if (index < 0 || !editor_->prepareForEdit())
        return;
    AnimationDocument::RemovedLayer copy;
    copy.layer = doc()->layerAt(index);
    copy.layer.id = doc()->allocateLayerId();
    copy.layer.name = tr("%1 (cópia)").arg(copy.layer.name).left(Layer::kMaxNameLength);
    copy.layer.locked = false;
    copy.index = index + 1; // logo acima da original
    for (int i = 0; i < doc()->frameCount(); ++i) {
        const AnimationFrame& f = doc()->frameAt(i);
        if (const CelPtr cel = f.cel(LayerId(layerId)))
            copy.cels.insert(f.id(), cel); // compartilhado até alguém editar
    }
    editor_->undoStack()->push(std::make_unique<InsertLayerCommand>(doc(), copy, later("Duplicar camada")));
}

CelPtr TimelineController::mergedCel(FrameId frame, const Layer& lower, const Layer& upper, bool vector)
{
    AnimationDocument* d = doc();
    const CelPtr a = d->cel(frame, lower.id);
    const CelPtr b = d->cel(frame, upper.id);
    if (!b)
        return a;
    if (vector) { // os traços de cima vão para o fim da lista de baixo: mesmo desenho, continua editável
        QList<Stroke> list = a ? a->strokes() : QList<Stroke>();
        for (Stroke s : b->strokes()) {
            s.id = d->allocateStrokeId();
            list << s;
        }
        return CelContent::create(d->allocateContentId(), std::move(list));
    }
    // Caso geral: compõe as duas camadas como a vista compõe (opacidade e mesclagem de cada uma) e grava o resultado
    // como pixels prontos. Fica igual ao que se via (a menos de arredondamento).
    const CelRaster ra = editor_->engine()->celRaster(frame, lower.id);
    const CelRaster rb = editor_->engine()->celRaster(frame, upper.id);
    QRect area = rb.isNull() ? QRect() : QRect(rb.origin, rb.image.size());
    if (!ra.isNull())
        area = area.united(QRect(ra.origin, ra.image.size()));
    if (area.isEmpty())
        return a;
    QImage out(area.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    {
        QPainter p(&out);
        p.translate(-area.topLeft());
        if (!ra.isNull()) {
            p.setOpacity(lower.opacity);
            p.drawImage(ra.origin, ra.image);
        }
        if (!rb.isNull()) {
            p.setOpacity(upper.opacity);
            p.setCompositionMode(compositionModeFor(upper.blend));
            p.drawImage(rb.origin, rb.image);
        }
    }
    Stroke s;
    s.id = d->allocateStrokeId();
    s.brush.tool = ToolType::Fill; // "pixels prontos": o mesmo caminho exato da mistura e do preenchimento
    s.brush.engine = BrushEngine::Dab;
    s.patch = StrokeRenderer::makePatch(out, area.topLeft(), area);
    return CelContent::create(d->allocateContentId(), {s});
}

bool TimelineController::mergeLayerDown(qulonglong layerId)
{
    AnimationDocument* d = doc();
    const int ui = d->indexOfLayer(LayerId(layerId));
    if (ui <= 0) {
        setStatus(tr("Não há camada abaixo para combinar."));
        return false;
    }
    const Layer upper = d->layerAt(ui);
    const Layer lower = d->layerAt(ui - 1);
    if (upper.locked || lower.locked) {
        setStatus(tr("Desbloqueie as duas camadas para combinar."));
        return false;
    }
    // V.3 fase 5: efeitos e máscaras dependem da camada (e da de baixo); combinar mudaria o resultado sem aviso.
    if (!upper.effects.isEmpty() || !lower.effects.isEmpty() || upper.mask != LayerMask::None || lower.mask != LayerMask::None) {
        setStatus(tr("Aplique ou remova os efeitos e as máscaras antes de combinar as camadas."));
        return false;
    }
    if (!upper.visible || !lower.visible) {
        setStatus(tr("Mostre as duas camadas para combinar (combinar junta o que está visível)."));
        return false;
    }
    if (!editor_->prepareForEdit())
        return false;
    // Traços simples numa camada normal e opaca sobre outra normal e opaca: juntar as listas dá o mesmo desenho.
    bool vector = upper.opacity >= 1.0 && lower.opacity >= 1.0 && upper.blend == LayerBlend::Normal && lower.blend == LayerBlend::Normal;
    for (int i = 0; vector && i < d->frameCount(); ++i)
        if (const CelPtr b = d->frameAt(i).cel(upper.id))
            for (const Stroke& s : b->strokes())
                vector = vector && s.brush.tool == ToolType::Brush && s.patch.isEmpty(); // borracha/mistura/pixels mexeriam embaixo
    QList<AnimationFrame> frames = framesOf(d);
    QHash<QPair<const CelContent*, const CelContent*>, CelPtr> done; // exposições continuam compartilhadas
    for (AnimationFrame& f : frames) {
        const CelPtr a = f.cel(lower.id), b = f.cel(upper.id);
        if (!b)
            continue;
        CelPtr& merged = done[qMakePair(a.get(), b.get())];
        if (!merged)
            merged = mergedCel(f.id(), lower, upper, vector);
        f.setCel(lower.id, merged);
    }
    auto composite = std::make_unique<CompositeCommand>(later("Combinar camadas"));
    composite->add(std::make_unique<FramesCommand>(d, QString(), framesOf(d), d->currentFrameId(), frames, d->currentFrameId()));
    if (!vector && lower.opacity < 1.0) { // a opacidade de baixo já foi aplicada aos pixels
        Layer after = lower;
        after.opacity = 1.0;
        composite->add(std::make_unique<UpdateLayerCommand>(d, lower.id, lower, after, QString()));
    }
    composite->add(std::make_unique<DeleteLayerCommand>(d, upper.id));
    editor_->undoStack()->push(std::move(composite));
    d->setCurrentLayerId(lower.id);
    setStatus(vector ? tr("Camadas combinadas (os traços continuam editáveis).")
                     : tr("Camadas combinadas como imagem (opacidade e mesclagem aplicadas)."));
    return true;
}

void TimelineController::setLayerBlend(qulonglong layerId, const QString& blend)
{
    const Layer* layer = doc()->layerById(LayerId(layerId));
    const auto mode = layerBlendFromName(blend);
    if (!layer || !mode || layer->blend == *mode || !editor_->prepareForEdit())
        return;
    Layer after = *layer;
    after.blend = *mode;
    editor_->undoStack()->push(std::make_unique<UpdateLayerCommand>(doc(), layer->id, *layer, after, later("Modo de mesclagem")));
}

// ------------------------------------------------------------------------------------------------ reprodução e onion
QString TimelineController::playbackMode() const
{
    return playbackModeName(doc()->playbackMode());
}

void TimelineController::setPlaybackMode(const QString& mode)
{
    if (const auto m = playbackModeFromName(mode))
        doc()->setPlaybackMode(*m);
}

void TimelineController::saveOnion()
{
    settings_.beginGroup(QStringLiteral("timeline"));
    settings_.setValue(QStringLiteral("onionBefore"), onionBefore_);
    settings_.setValue(QStringLiteral("onionAfter"), onionAfter_);
    settings_.setValue(QStringLiteral("onionTint"), onionTint_);
    settings_.setValue(QStringLiteral("onionOpacity"), onionOpacity_->value());
    settings_.setValue(QStringLiteral("cellWidth"), cellWidth_);
    settings_.setValue(QStringLiteral("rowHeight"), rowHeight_);
    settings_.endGroup();
}

void TimelineController::setOnionBefore(int count)
{
    count = qBound(0, count, kMaxOnionFrames);
    if (count == onionBefore_)
        return;
    onionBefore_ = count;
    saveOnion();
    emit onionChanged();
}

void TimelineController::setOnionAfter(int count)
{
    count = qBound(0, count, kMaxOnionFrames);
    if (count == onionAfter_)
        return;
    onionAfter_ = count;
    saveOnion();
    emit onionChanged();
}

void TimelineController::setOnionTint(bool tint)
{
    if (tint == onionTint_)
        return;
    onionTint_ = tint;
    saveOnion();
    emit onionChanged();
}

void TimelineController::setContentScope(const QString& scope)
{
    const bool all = scope == QLatin1String("all");
    if (all == scopeAll_)
        return;
    scopeAll_ = all;
    emit scopeChanged();
}

// ------------------------------------------------------------------------------------------------ vista
void TimelineController::setCellWidth(double width)
{
    if (!std::isfinite(width))
        return;
    width = qBound(kMinCellWidth, width, kMaxCellWidth);
    if (qFuzzyCompare(width, cellWidth_))
        return;
    cellWidth_ = width;
    saveOnion();
    emit zoomChanged();
}

void TimelineController::zoomBy(double factor)
{
    if (std::isfinite(factor) && factor > 0)
        setCellWidth(cellWidth_ * factor);
}

void TimelineController::fitAll(double viewWidth)
{
    if (viewWidth > 0)
        setCellWidth(viewWidth / qMax(1, totalTicks()));
}

double TimelineController::frameX(int index) const
{
    return editor_->timeline()->startTick(index) * cellWidth_;
}

double TimelineController::frameWidth(int index) const
{
    if (index < 0 || index >= doc()->frameCount())
        return 0;
    return doc()->frameAt(index).holdCount() * cellWidth_;
}

int TimelineController::frameAtX(double x) const
{
    if (!std::isfinite(x))
        return doc()->currentIndex();
    return editor_->timeline()->frameAtTick(int(std::floor(x / cellWidth_)));
}

int TimelineController::gapAtX(double x) const
{
    const int i = frameAtX(x);
    return x > frameX(i) + frameWidth(i) / 2 ? i + 1 : i;
}

double TimelineController::centeredContentX(int index, double viewWidth) const
{
    const double x = frameX(index) + frameWidth(index) / 2 - viewWidth / 2;
    return qBound(0.0, x, qMax(0.0, contentWidth() - viewWidth));
}

} // namespace flippad
