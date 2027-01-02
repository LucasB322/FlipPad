#include "app/SelectionController.h"
#include <algorithm>
#include <functional>

#include <cmath>

#include <QHash>

#include "app/EditorController.h"
#include "app/StageController.h"
#include "app/TimelineController.h"
#include "domain/Language.h"
#include "drawing/Filters.h"
#include "history/BatchCommands.h"
#include "history/Commands.h"
#include "timeline/FrameSelection.h"

namespace flippad {

namespace {
const QStringList kModes = {QStringLiteral("auto"), QStringLiteral("lasso"), QStringLiteral("rect"), QStringLiteral("ellipse")};
const QStringList kOps = {QStringLiteral("replace"), QStringLiteral("add"), QStringLiteral("subtract")};
double normalizedDegrees(double d)
{
    d = std::fmod(d, 360.0);
    if (d > 180.0)
        d -= 360.0;
    if (d <= -180.0)
        d += 360.0;
    return d;
}

} // namespace

SelectionController::SelectionController(EditorController* editor, StageController* stage, QObject* parent)
    : QObject(parent)
    , editor_(editor)
    , stage_(stage)
    , tolerance_(std::make_unique<SliderControl>(QStringLiteral("tolerance"), SAY_NOOP("Tolerância"), 0, 100, SliderControl::Scale::Linear,
                                                 SliderControl::Format::Plain))
{
    onLanguageChange(this, &SelectionController::languageChanged);
    onLanguageChange(this, [this] { setStatus(QString()); }); // um aviso antigo não fica no idioma de antes
    onLanguageChange(this, &SelectionController::filterChanged);
    onLanguageChange(this, &SelectionController::layerChanged);
    onLanguageChange(this, &SelectionController::selectionChanged);
    onLanguageChange(this, &SelectionController::transformChanged);
    tolerance_->setValue(24);
    previewTimer_.setSingleShot(true);
    previewTimer_.setInterval(0); // junta várias mudanças do mesmo ciclo numa só pré-visualização
    connect(&previewTimer_, &QTimer::timeout, this, &SelectionController::updatePreview);
    connect(editor_, &EditorController::sessionChanged, this, &SelectionController::onSessionChanged);
    connect(stage_, &StageController::toolChanged, this, &SelectionController::onToolChanged);
    connect(stage_, &StageController::workspaceChanged, this, [this] {
        cancelTransform();
        mask_.setArea(workspace());
        selectionEdited();
    });
    StageViewport* vp = stage_->viewport();
    connect(vp, &StageViewport::editPointerEvent, this, &SelectionController::pointer);
    connect(vp, &StageViewport::editHoverEvent, this, &SelectionController::hover);
    connect(vp, &StageViewport::changed, this, [this] { // zoom: as alças continuam do mesmo tamanho na tela
        if (transforming_)
            refreshOverlay();
    });
    onSessionChanged();
}

SelectionController::~SelectionController()
{
    previewTimer_.stop();
}

void SelectionController::setTimeline(TimelineController* timeline)
{
    if (timeline_)
        disconnect(timeline_, nullptr, this, nullptr);
    timeline_ = timeline;
    if (timeline_)
        connect(timeline_, &TimelineController::selectionChanged, this, &SelectionController::scopeChanged);
    emit scopeChanged();
}

AnimationDocument* SelectionController::doc() const
{
    return editor_->document();
}

QRect SelectionController::workspace() const
{
    return editor_->engine()->workspaceRect();
}

QRectF SelectionController::stageRect() const
{
    return QRectF(0, 0, doc()->settings().canvasWidth, doc()->settings().canvasHeight);
}

EditIds SelectionController::ids() const
{
    AnimationDocument* d = doc();
    return EditIds{[d] { return d->allocateContentId(); }, [d] { return d->allocateStrokeId(); }};
}

void SelectionController::onSessionChanged()
{
    for (const auto& c : sessionConnections_)
        disconnect(c);
    sessionConnections_.clear();
    transforming_ = false;
    filtering_ = false;
    floating_ = {};
    raster_ = {};
    editor_->renderer()->clearPreviewOverride();
    editor_->renderer()->clearDraftEffects();
    mask_ = SelectionMask(workspace());
    AnimationDocument* d = doc();
    sessionConnections_ << connect(d, &AnimationDocument::currentFrameChanged, this, [this] {
        if (transforming_)
            cancelTransform(); // o conteúdo solto é do quadro de antes
        if (filtering_ && target_ == QLatin1String("selection"))
            schedulePreview();
        if (filtering_)
            onFilterFrameChanged(); // com chaves, os controles mostram os valores deste quadro
    });
    sessionConnections_ << connect(d, &AnimationDocument::currentLayerChanged, this, [this] {
        cancelTransform();
        cancelFilter();
        emit layerChanged();
    });
    sessionConnections_ << connect(d, &AnimationDocument::layerChanged, this, [this](quint64 id) {
        if (LayerId(id) == doc()->currentLayerId()) {
            emit layerChanged();
            if (filtering_)
                schedulePreview();
        }
    });
    sessionConnections_ << connect(d, &AnimationDocument::celChanged, this, [this](quint64 frame, quint64 layer) {
        if (applying_)
            return;
        if (transforming_ && FrameId(frame) == frame_ && LayerId(layer) == layer_) {
            cancelTransform(); // o desenho mudou por baixo (desfazer, outra ferramenta): a prévia ficaria velha
            setStatus(tr("O desenho mudou: transformação cancelada."));
        }
        if (filtering_ && target_ == QLatin1String("selection"))
            schedulePreview();
    });
    sessionConnections_ << connect(editor_->engine(), &DrawingEngine::workspaceChanged, this, [this](const QRect& area) {
        cancelTransform();
        mask_.setArea(area);
        selectionEdited();
    });
    selectionEdited();
    emit transformChanged();
    emit filterChanged();
    emit layerChanged();
}

void SelectionController::setStatus(const QString& text)
{
    if (text == status_)
        return;
    status_ = text;
    emit statusChanged();
}

// ------------------------------------------------------------------------------------------------ seleção
void SelectionController::setMode(const QString& mode)
{
    if (mode == mode_ || !kModes.contains(mode))
        return;
    mode_ = mode;
    emit optionsChanged();
}

void SelectionController::setOp(const QString& op)
{
    if (op == op_ || !kOps.contains(op))
        return;
    op_ = op;
    emit optionsChanged();
}

void SelectionController::setContiguous(bool contiguous)
{
    if (contiguous == contiguous_)
        return;
    contiguous_ = contiguous;
    emit optionsChanged();
}

QString SelectionController::selectionLabel() const
{
    if (mask_.isEmpty())
        return tr("Sem seleção");
    const QRect b = mask_.bounds();
    return tr("%1 × %2 px").arg(b.width()).arg(b.height());
}

void SelectionController::selectionEdited()
{
    outline_ = mask_.outline();
    emit selectionChanged();
    refreshOverlay();
    if (filtering_) {
        updateFilterAllowed();
        schedulePreview();
    }
}

void SelectionController::selectAll()
{
    if (transforming_)
        return;
    mask_.selectAll();
    selectionEdited();
}

void SelectionController::clear()
{
    if (transforming_)
        return;
    mask_.clear();
    if (filtering_ && target_ == QLatin1String("selection"))
        setFilterTarget(QStringLiteral("layer"));
    selectionEdited();
}

void SelectionController::invert()
{
    if (transforming_)
        return;
    mask_.invert();
    selectionEdited();
}

SelectionMask::Op SelectionController::gestureOp(int modifiers) const
{
    if (modifiers & Qt::AltModifier)
        return SelectionMask::Op::Subtract;
    if (modifiers & Qt::ShiftModifier)
        return SelectionMask::Op::Add;
    return op_ == QLatin1String("add") ? SelectionMask::Op::Add : op_ == QLatin1String("subtract") ? SelectionMask::Op::Subtract
                                                                                                    : SelectionMask::Op::Replace;
}

void SelectionController::pointer(int phase, QPointF p, int modifiers)
{
    const double zoom = std::max(1e-6, stage_->viewport()->zoom());
    if (transforming_) {
        switch (phase) {
        case StageViewport::EditPress:
            handle_ = transform::hitTest(state_, p, StageViewport::kHandleRadius / zoom, StageViewport::kRotateOffset / zoom);
            dragStart_ = state_;
            dragFrom_ = p;
            break;
        case StageViewport::EditDrag: {
            if (handle_ == TransformHandle::None)
                break;
            TransformDragOptions o;
            o.uniform = uniform_ != bool(modifiers & Qt::ShiftModifier); // Shift troca uniforme <-> livre
            o.snap = snap_ != bool(modifiers & Qt::ControlModifier);     // Ctrl troca o encaixe
            o.stage = stageRect();
            o.snapDistance = 8 / zoom;
            setTransformState(transform::drag(dragStart_, handle_, dragFrom_, p, o));
            break;
        }
        case StageViewport::EditCancel:
            if (handle_ != TransformHandle::None)
                setTransformState(dragStart_);
            handle_ = TransformHandle::None;
            break;
        default:
            handle_ = TransformHandle::None;
            break;
        }
        return;
    }
    if (stage_->tool() != QLatin1String("select"))
        return;
    switch (phase) {
    case StageViewport::EditPress:
        gesture_ = true;
        gestureOp_ = gestureOp(modifiers);
        pressPoint_ = p;
        lasso_ = QPainterPath(p);
        draft_ = QPainterPath();
        if (mode_ == QLatin1String("auto")) {
            gesture_ = false;
            const QPoint seed(int(std::floor(p.x())), int(std::floor(p.y())));
            if (!mask_.area().contains(seed))
                return;
            const AnimationDocument* d = doc();
            mask_.combineSimilar(editor_->engine()->celRaster(d->currentFrameId(), d->currentLayerId()), seed,
                                 int(std::lround(tolerance_->value())), contiguous_, gestureOp_);
            selectionEdited();
        }
        return;
    case StageViewport::EditDrag:
        if (!gesture_)
            return;
        if (mode_ == QLatin1String("lasso")) {
            lasso_.lineTo(p);
            draft_ = lasso_;
        } else {
            draft_ = QPainterPath();
            const QRectF r = QRectF(pressPoint_, p).normalized();
            if (mode_ == QLatin1String("ellipse"))
                draft_.addEllipse(r);
            else
                draft_.addRect(QRectF(QPointF(std::floor(r.left()), std::floor(r.top())), QPointF(std::ceil(r.right()), std::ceil(r.bottom()))));
        }
        refreshOverlay();
        return;
    case StageViewport::EditRelease: {
        if (!gesture_)
            return;
        gesture_ = false;
        const bool tiny = draft_.isEmpty() || draft_.boundingRect().width() < 1.0 || draft_.boundingRect().height() < 1.0;
        if (tiny) { // toque sem arrastar: com "substituir", desfaz a seleção
            if (gestureOp_ == SelectionMask::Op::Replace)
                mask_.clear();
        } else if (mode_ == QLatin1String("lasso")) {
            lasso_.closeSubpath();
            mask_.combine(lasso_, gestureOp_, true);
        } else if (mode_ == QLatin1String("ellipse")) {
            mask_.combineEllipse(draft_.boundingRect(), gestureOp_);
        } else {
            mask_.combineRect(draft_.boundingRect(), gestureOp_);
        }
        draft_ = QPainterPath();
        selectionEdited();
        return;
    }
    case StageViewport::EditCancel:
    default:
        gesture_ = false;
        draft_ = QPainterPath();
        refreshOverlay();
        return;
    }
}

void SelectionController::hover(QPointF p)
{
    if (!transforming_) {
        stage_->viewport()->setEditCursor(Qt::CrossCursor);
        return;
    }
    const double zoom = std::max(1e-6, stage_->viewport()->zoom());
    Qt::CursorShape shape = Qt::ArrowCursor;
    switch (transform::hitTest(state_, p, StageViewport::kHandleRadius / zoom, StageViewport::kRotateOffset / zoom)) {
    case TransformHandle::Move:
        shape = Qt::SizeAllCursor;
        break;
    case TransformHandle::Anchor:
        shape = Qt::CrossCursor;
        break;
    case TransformHandle::Rotate:
        shape = Qt::PointingHandCursor;
        break;
    case TransformHandle::ScaleTopLeft:
    case TransformHandle::ScaleBottomRight:
        shape = Qt::SizeFDiagCursor;
        break;
    case TransformHandle::ScaleTopRight:
    case TransformHandle::ScaleBottomLeft:
        shape = Qt::SizeBDiagCursor;
        break;
    case TransformHandle::ScaleTop:
    case TransformHandle::ScaleBottom:
        shape = Qt::SizeVerCursor;
        break;
    case TransformHandle::ScaleLeft:
    case TransformHandle::ScaleRight:
        shape = Qt::SizeHorCursor;
        break;
    case TransformHandle::None:
        break;
    }
    stage_->viewport()->setEditCursor(shape);
}

void SelectionController::refreshOverlay()
{
    StageViewport* vp = stage_->viewport();
    StageViewport::EditOverlay o;
    if (vp->mode() == StageViewport::Edit || filtering_) {
        if (transforming_) {
            if (!wholeLayer_)
                o.selection = state_.matrix().map(outline_);
            o.box = true;
            o.quad = state_.quad();
            o.anchor = state_.anchorOnCanvas();
        } else {
            o.selection = outline_;
        }
        o.draft = draft_;
    }
    vp->setEditOverlay(o);
}

void SelectionController::onToolChanged()
{
    const QString tool = stage_->tool();
    if (tool == QLatin1String("transform")) {
        if (!transforming_ && !beginTransform())
            stage_->selectTool(QStringLiteral("select"));
    } else if (transforming_) {
        cancelTransform(); // trocar de ferramenta não grava nada: só "Confirmar" grava
    }
    if (tool == QLatin1String("select"))
        stage_->viewport()->setEditCursor(Qt::CrossCursor);
    refreshOverlay();
}

// ------------------------------------------------------------------------------------------------ escopo e gravação
QList<int> SelectionController::scopeIndexes() const
{
    const int current = doc()->currentIndex();
    if (allFrames_ && timeline_ && timeline_->selection() && timeline_->selection()->count() > 1)
        return timeline_->selection()->indexes();
    return {current};
}

bool SelectionController::applyToFrames(const QString& text, LayerId layer, const QList<int>& indexes,
                                        const std::function<CelEdit(const CelPtr&, const CelRaster&)>& edit, int* vector, int* pixels)
{
    AnimationDocument* d = doc();
    const QList<AnimationFrame> before = d->scene().frames;
    QList<AnimationFrame> after = before;
    QHash<const CelContent*, CelPtr> done; // um desenho exposto em vários quadros é editado uma vez
    bool changed = false;
    for (int i : indexes) {
        if (i < 0 || i >= after.size())
            continue;
        const CelPtr cel = after[i].cel(layer);
        if (!cel)
            continue;
        auto it = done.find(cel.get());
        if (it == done.end()) {
            const CelEdit e = edit(cel, editor_->engine()->celRaster(after[i].id(), layer));
            if (e.path == EditPath::Vector && vector)
                ++*vector;
            if (e.path == EditPath::Pixels && pixels)
                ++*pixels;
            it = done.insert(cel.get(), e.content);
        }
        if (it.value() != cel) {
            after[i].setCel(layer, it.value());
            changed = true;
        }
    }
    if (!changed)
        return false;
    applying_ = true;
    editor_->undoStack()->push(std::make_unique<FramesCommand>(d, text, before, d->currentFrameId(), after, d->currentFrameId()));
    applying_ = false;
    return true;
}

void SelectionController::pushLayer(const Layer& after, const QString& text)
{
    AnimationDocument* d = doc();
    const Layer* before = d->layerById(after.id);
    if (!before)
        return;
    applying_ = true;
    editor_->undoStack()->push(std::make_unique<UpdateLayerCommand>(d, after.id, *before, after, text));
    applying_ = false;
}

// ------------------------------------------------------------------------------------------------ transformação
void SelectionController::setUniform(bool uniform)
{
    if (uniform == uniform_)
        return;
    uniform_ = uniform;
    emit optionsChanged();
}

void SelectionController::setSnap(bool snap)
{
    if (snap == snap_)
        return;
    snap_ = snap;
    emit optionsChanged();
}

void SelectionController::setAllSelectedFrames(bool all)
{
    if (all == allFrames_)
        return;
    allFrames_ = all;
    emit optionsChanged();
    emit scopeChanged();
}

QString SelectionController::transformLabel() const
{
    if (!transforming_)
        return {};
    const QString scale = std::abs(state_.scaleX - state_.scaleY) < 1e-9
                              ? tr("%1%").arg(state_.scaleX * 100, 0, 'f', 0)
                              : tr("%1% × %2%").arg(state_.scaleX * 100, 0, 'f', 0).arg(state_.scaleY * 100, 0, 'f', 0);
    return tr("%1 · %2°").arg(scale).arg(state_.rotation, 0, 'f', 0);
}

bool SelectionController::beginTransform()
{
    if (transforming_)
        return true;
    if (const Layer* l = doc()->layerById(doc()->currentLayerId()); l && l->isMedia())
        return beginMediaTransform(); // Mega Update: imagem ou vídeo — a caixa mexe na colocação, não em pixels
    if (!editor_->prepareForEdit())
        return false;
    cancelFilter();
    DrawingEngine* engine = editor_->engine();
    if (!engine->canDraw()) {
        setStatus(tr("A camada atual está bloqueada ou oculta."));
        return false;
    }
    AnimationDocument* d = doc();
    frame_ = d->currentFrameId();
    layer_ = d->currentLayerId();
    raster_ = engine->celRaster(frame_, layer_);
    wholeLayer_ = mask_.isEmpty();
    transformMask_ = mask_;
    if (wholeLayer_)
        transformMask_.selectAll(); // sem seleção: todo o desenho da camada neste quadro
    floating_ = FloatingSelection(raster_, transformMask_, workspace());
    if (floating_.isEmpty()) {
        floating_ = {};
        raster_ = {};
        setStatus(wholeLayer_ ? tr("Nada desenhado nesta camada.") : tr("Nada desenhado dentro da seleção."));
        return false;
    }
    state_ = TransformState::forSource(QRectF(floating_.sourceRect()));
    handle_ = TransformHandle::None;
    transforming_ = true;
    setStatus(QString());
    emit transformChanged();
    if (stage_->tool() != QLatin1String("transform"))
        stage_->selectTool(QStringLiteral("transform"));
    refreshOverlay();
    schedulePreview();
    return true;
}

void SelectionController::setTransformState(const TransformState& state)
{
    if (!transforming_)
        return;
    TransformState s = state;
    s.scaleX = std::clamp(s.scaleX, TransformState::kMinScale, TransformState::kMaxScale);
    s.scaleY = std::clamp(s.scaleY, TransformState::kMinScale, TransformState::kMaxScale);
    s.rotation = normalizedDegrees(s.rotation);
    if (s == state_)
        return;
    state_ = s;
    emit transformChanged();
    refreshOverlay();
    schedulePreview();
}

void SelectionController::resetTransform()
{
    if (transforming_)
        setTransformState(TransformState::forSource(state_.source));
}

void SelectionController::flip(bool horizontal)
{
    TransformState s = state_;
    (horizontal ? s.flipH : s.flipV) = !(horizontal ? s.flipH : s.flipV);
    setTransformState(s);
}

void SelectionController::rotateBy(double degrees)
{
    TransformState s = state_;
    s.rotation += degrees;
    setTransformState(s);
}

void SelectionController::scaleBy(double factor)
{
    if (!(factor > 0))
        return;
    TransformState s = state_;
    s.scaleX *= factor;
    s.scaleY *= factor;
    setTransformState(s);
}

void SelectionController::nudge(int dx, int dy)
{
    TransformState s = state_;
    s.translate += QPointF(dx, dy);
    setTransformState(s);
}

void SelectionController::align(const QString& where)
{
    setTransformState(transform::align(state_, where, stageRect()));
}

void SelectionController::endTransformSession()
{
    previewTimer_.stop();
    transforming_ = false;
    if (placement_.active) {
        placement_ = Placement();
        stage_->viewport()->setPlacementPreview(QImage(), QTransform());
    }
    handle_ = TransformHandle::None;
    floating_ = {};
    raster_ = {};
    editor_->renderer()->clearPreviewOverride();
    emit transformChanged();
    if (stage_->tool() == QLatin1String("transform"))
        stage_->selectTool(QStringLiteral("select"));
    refreshOverlay();
}

void SelectionController::cancelTransform()
{
    if (!transforming_)
        return;
    const bool placing = placement_.active;
    endTransformSession();
    setStatus(placing ? tr("Importação cancelada.") : tr("Transformação cancelada."));
}

bool SelectionController::confirmTransform()
{
    if (!transforming_)
        return false;
    if (placement_.active)
        return confirmPlacement();
    if (state_.isIdentity()) {
        endTransformSession();
        setStatus(QString());
        return false;
    }
    if (!editor_->prepareForEdit())
        return false;
    const QTransform m = state_.matrix();
    const SelectionMask mask = transformMask_;
    const QRect limit = workspace();
    const EditIds edit = ids();
    int vector = 0, pixels = 0;
    const QList<int> indexes = scopeIndexes();
    const bool ok = applyToFrames(later("Transformar"), layer_, indexes,
                                  [&](const CelPtr& cel, const CelRaster& raster) { return transformCel(cel, raster, mask, m, limit, edit); },
                                  &vector, &pixels);
    const bool whole = wholeLayer_;
    endTransformSession();
    if (!whole) {
        mask_ = mask_.transformed(m); // a seleção acompanha o desenho
        selectionEdited();
    }
    if (ok)
        setStatus(indexes.size() > 1 ? tr("Transformado em %1 quadros.").arg(vector + pixels) : QString());
    return ok;
}

// ------------------------------------------------------------------------------------------------ pré-visualização
void SelectionController::schedulePreview()
{
    previewTimer_.start();
}

void SelectionController::flushPreview()
{
    if (previewTimer_.isActive()) {
        previewTimer_.stop();
        updatePreview();
    }
}

void SelectionController::updatePreview()
{
    FrameRenderer* r = editor_->renderer();
    if (transforming_) {
        if (placement_.active && placement_.newLayer) // camada que ainda não existe: a imagem é pintada por cima do quadro
            stage_->viewport()->setPlacementPreview(placement_.image, state_.matrix());
        else if (state_.isIdentity() && !placement_.active)
            r->clearPreviewOverride();
        else
            r->setPreviewOverride(frame_, layer_, pasted(raster_, floating_.compose(state_.matrix())));
        return;
    }
    if (!filtering_) {
        r->clearPreviewOverride();
        r->clearDraftEffects();
        return;
    }
    const AnimationDocument* d = doc();
    const Layer* layer = d->layerById(d->currentLayerId());
    if (!layer)
        return;
    if (target_ == QLatin1String("selection")) {
        r->clearDraftEffects();
        if (!filterAllowed_) {
            r->clearPreviewOverride();
            return;
        }
        const CelRaster base = editor_->engine()->celRaster(d->currentFrameId(), layer->id);
        const CelRaster out = filterWithinSelection(base, mask_, {effect_}, workspace());
        if (out.isNull())
            r->clearPreviewOverride();
        else
            r->setPreviewOverride(d->currentFrameId(), layer->id, pasted(base, out));
    } else {
        r->clearPreviewOverride();
        QList<LayerEffect> chain = layer->effects;
        if (filterAllowed_) {
            if (editIndex_ >= 0 && editIndex_ < chain.size())
                chain[editIndex_] = effect_; // ajustando um efeito da cadeia
            else
                chain << effect_;
        }
        r->setDraftEffects(layer->id, chain);
    }
}

} // namespace flippad
