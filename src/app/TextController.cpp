#include "app/TextController.h"
#include <functional>

#include <algorithm>
#include <cmath>

#include <QFontDatabase>
#include <QPainter>
#include <QUrl>

#include "app/EditorController.h"
#include "app/FontLibrary.h"
#include "app/StageController.h"
#include "domain/Language.h"
#include "drawing/StrokeRenderer.h"
#include "drawing/TextLayout.h"
#include "editing/CelEdit.h"
#include "history/BatchCommands.h"
#include "history/Commands.h"
#include "domain/MathConstants.h"

namespace flippad {

namespace {

QString localPath(const QString& pathOrUrl)
{
    const QUrl url(pathOrUrl);
    if (url.isLocalFile())
        return url.toLocalFile();
    return pathOrUrl; // caminho comum ou content:// (Android: o QFile abre)
}

Stroke textStroke(const TextElement& t, StrokeId id)
{
    Stroke s;
    s.id = id;
    s.brush.tool = ToolType::Text;
    s.brush.color = t.color;
    s.text = t;
    return s;
}

double normalized(double deg)
{
    deg = std::fmod(deg, 360.0);
    if (deg > 180.0)
        deg -= 360.0;
    if (deg <= -180.0)
        deg += 360.0;
    return deg;
}

} // namespace

TextController::TextController(EditorController* editor, StageController* stage, FontLibrary* fonts, QObject* parent)
    : QObject(parent)
    , editor_(editor)
    , stage_(stage)
    , fonts_(fonts)
{
    onLanguageChange(this, &TextController::fontsChanged);
    onLanguageChange(this, [this] { setStatus(QString()); }); // um aviso antigo não fica no idioma de antes
    style_.family = fonts_->defaultFamily();
    style_.pixelSize = 48.f;
    previewTimer_.setSingleShot(true);
    previewTimer_.setInterval(0);
    connect(&previewTimer_, &QTimer::timeout, this, &TextController::updatePreview);
    connect(editor_, &EditorController::sessionChanged, this, &TextController::onSessionChanged);
    connect(stage_, &StageController::toolChanged, this, &TextController::onToolChanged);
    connect(stage_->viewport(), &StageViewport::editPointerEvent, this, &TextController::pointer);
    connect(fonts_, &FontLibrary::changed, this, &TextController::fontsChanged);
    onSessionChanged();
}

TextController::~TextController()
{
    previewTimer_.stop();
}

AnimationDocument* TextController::doc() const
{
    return editor_->document();
}

void TextController::setStatus(const QString& text)
{
    if (text == status_)
        return;
    status_ = text;
    emit statusChanged();
}

void TextController::onSessionChanged()
{
    for (const auto& c : sessionConnections_)
        disconnect(c);
    sessionConnections_.clear();
    if (editing_) { // o documento antigo já não existe: nada a gravar
        editing_ = false;
        original_.reset();
        emit editingChanged();
    }
    stage_->viewport()->setGuide({});
    AnimationDocument* d = doc();
    fonts_->registerProjectFonts(d->fonts()); // fontes que vieram dentro do projeto (licença permite)
    const QStringList missing = fonts_->missingFamilies(*d);
    setStatus(missing.isEmpty() ? QString()
                                : tr("Fonte ausente neste aparelho: %1. O texto aparece com a fonte padrão até ela ser instalada.")
                                      .arg(missing.join(QStringLiteral(", "))));
    sessionConnections_ << connect(d, &AnimationDocument::currentFrameChanged, this, [this] {
        if (editing_ && doc()->currentFrameId() != frame_)
            confirm(); // trocar de quadro não perde o que foi digitado
    });
    sessionConnections_ << connect(d, &AnimationDocument::currentLayerChanged, this, [this] {
        if (editing_ && doc()->currentLayerId() != layer_)
            confirm();
    });
    sessionConnections_ << connect(d, &AnimationDocument::celChanged, this, [this](quint64 frame, quint64 layer) {
        if (applying_ || !editing_ || FrameId(frame) != frame_ || LayerId(layer) != layer_)
            return;
        end(); // o desenho mudou por baixo (desfazer, outra ferramenta): a edição ficaria velha
        setStatus(tr("O desenho mudou: edição do texto cancelada."));
    });
    emit fontsChanged();
}

void TextController::onToolChanged()
{
    if (editing_ && stage_->tool() != QLatin1String("text"))
        confirm();
}

// ------------------------------------------------------------------------------------------------ propriedades
int TextController::copies() const
{
    if (!editing_)
        return 0;
    const quint64 group = original_ ? original_->text.group : 0;
    if (scope_ == QLatin1String("layer") && group == 0)
        return doc()->frameCount();
    if (group == 0)
        return 1;
    int n = 0;
    for (int i = 0; i < doc()->frameCount(); ++i)
        if (const CelPtr cel = doc()->frameAt(i).cel(layer_))
            for (const Stroke& s : cel->strokes())
                if (s.isText() && s.text.group == group) {
                    ++n;
                    break;
                }
    return std::max(1, n);
}

void TextController::setContent(const QString& content)
{
    const QString c = content.left(TextElement::kMaxLength);
    if (c == draft_.content)
        return;
    draft_.content = c;
    changed();
}

void TextController::setFamily(const QString& family)
{
    if (family == draft_.family)
        return;
    draft_.family = family.left(TextElement::kMaxFamilyLength);
    if (!boldAvailable())
        draft_.bold = false;
    if (!italicAvailable())
        draft_.italic = false;
    changed();
}

void TextController::setSize(qreal size)
{
    const float s = float(std::clamp<double>(std::isfinite(size) ? size : 48.0, TextElement::kMinSize, TextElement::kMaxSize));
    if (s == draft_.pixelSize)
        return;
    draft_.pixelSize = s;
    changed();
}

void TextController::setColor(const QColor& color)
{
    if (!color.isValid() || color == draft_.color)
        return;
    draft_.color = color;
    changed();
}

void TextController::setAlign(const QString& align)
{
    const TextAlign a = align == QLatin1String("center") ? TextAlign::Center : align == QLatin1String("right") ? TextAlign::Right : TextAlign::Left;
    if (a == draft_.align)
        return;
    draft_.align = a;
    changed();
}

void TextController::setBold(bool bold)
{
    if (bold && !boldAvailable())
        return setStatus(tr("A fonte \"%1\" não tem negrito.").arg(draft_.family));
    if (bold == draft_.bold)
        return;
    draft_.bold = bold;
    changed();
}

void TextController::setItalic(bool italic)
{
    if (italic && !italicAvailable())
        return setStatus(tr("A fonte \"%1\" não tem itálico.").arg(draft_.family));
    if (italic == draft_.italic)
        return;
    draft_.italic = italic;
    changed();
}

bool TextController::boldAvailable() const
{
    const QString family = draft_.family.isEmpty() ? fonts_->defaultFamily() : draft_.family;
    const QStringList styles = QFontDatabase::styles(family);
    return std::any_of(styles.cbegin(), styles.cend(), [&](const QString& s) { return QFontDatabase::bold(family, s); });
}

bool TextController::italicAvailable() const
{
    const QString family = draft_.family.isEmpty() ? fonts_->defaultFamily() : draft_.family;
    const QStringList styles = QFontDatabase::styles(family);
    return std::any_of(styles.cbegin(), styles.cend(), [&](const QString& s) { return QFontDatabase::italic(family, s); });
}

void TextController::setLetterSpacing(qreal spacing)
{
    const float v = float(std::clamp<double>(std::isfinite(spacing) ? spacing : 0, TextElement::kMinLetterSpacing, TextElement::kMaxLetterSpacing));
    if (v == draft_.letterSpacing)
        return;
    draft_.letterSpacing = v;
    changed();
}

void TextController::setLineHeight(qreal factor)
{
    const float v = float(std::clamp<double>(std::isfinite(factor) ? factor : 1.2, TextElement::kMinLineHeight, TextElement::kMaxLineHeight));
    if (v == draft_.lineHeight)
        return;
    draft_.lineHeight = v;
    changed();
}

void TextController::setRotation(qreal degrees)
{
    if (!std::isfinite(degrees))
        return;
    const double r = normalized(degrees);
    if (std::abs(r - rotation_) < 1e-9)
        return;
    // gira em torno do centro da caixa (ele fica parado na tela)
    const QPointF c = draft_.box.center();
    const QPointF centerOnCanvas = draft_.transform.map(c);
    rotation_ = r;
    pos_ = QPointF(0, 0);
    rebuildTransform();
    pos_ = centerOnCanvas - draft_.transform.map(c);
    rebuildTransform();
    changed();
}

void TextController::setScope(const QString& scope)
{
    const QString s = scope == QLatin1String("layer") ? scope : QStringLiteral("frame");
    if (s == scope_)
        return;
    scope_ = s;
    emit textChanged();
    emit editingChanged(); // copies
}

QStringList TextController::families() const
{
    const QStringList all = fonts_->families();
    if (fontFilter_.trimmed().isEmpty())
        return all;
    QStringList out;
    for (const QString& f : all)
        if (f.contains(fontFilter_.trimmed(), Qt::CaseInsensitive))
            out << f;
    return out;
}

void TextController::setFontFilter(const QString& filter)
{
    if (filter == fontFilter_)
        return;
    fontFilter_ = filter;
    emit fontsChanged();
}

QVariantList TextController::importedFonts() const
{
    return fonts_->importedModel();
}

// ------------------------------------------------------------------------------------------------ transformação
void TextController::rebuildTransform()
{
    QTransform t;
    t.translate(pos_.x(), pos_.y());
    t.rotate(rotation_);
    t.scale(mirrored_ ? -scale_ : scale_, scale_);
    draft_.transform = t;
}

void TextController::loadTransform()
{
    const QTransform& m = draft_.transform;
    // coluna: x' = m11 x + m21 y + dx ; y' = m12 x + m22 y + dy
    const double det = m.m11() * m.m22() - m.m12() * m.m21();
    mirrored_ = det < 0;
    scale_ = std::max(1e-6, std::hypot(m.m11(), m.m12()));
    rotation_ = mirrored_ ? std::atan2(-m.m12(), -m.m11()) * 180.0 / flippad::kPi : std::atan2(m.m12(), m.m11()) * 180.0 / flippad::kPi;
    rotation_ = normalized(rotation_);
    pos_ = QPointF(m.dx(), m.dy());
}

// ------------------------------------------------------------------------------------------------ edição
bool TextController::beginAt(qreal x, qreal y)
{
    if (editing_ && !confirm() && editing_)
        return false;
    if (!editor_->prepareForEdit())
        return false;
    if (!editor_->engine()->canDraw()) {
        setStatus(tr("A camada atual está bloqueada ou oculta."));
        return false;
    }
    frame_ = doc()->currentFrameId();
    layer_ = doc()->currentLayerId();
    original_.reset();
    originalIndex_ = -1;
    draft_ = style_;
    draft_.content.clear();
    draft_.group = 0;
    draft_.color = editor_->brushColor();
    if (!fonts_->hasFamily(draft_.family))
        draft_.family = fonts_->defaultFamily();
    pos_ = QPointF(x, y);
    rotation_ = 0;
    scale_ = 1;
    mirrored_ = false;
    rebuildTransform();
    scope_ = QStringLiteral("frame");
    editing_ = true;
    setStatus(QString());
    emit editingChanged();
    changed();
    return true;
}

std::optional<int> TextController::hitText(const QList<Stroke>& strokes, QPointF p) const
{
    for (int i = int(strokes.size()) - 1; i >= 0; --i) {
        const Stroke& s = strokes[i];
        if (!s.isText())
            continue;
        bool ok = false;
        const QTransform inv = s.text.transform.inverted(&ok);
        if (!ok)
            continue;
        const double pad = 4.0 / std::max(0.05, std::hypot(s.text.transform.m11(), s.text.transform.m12()));
        if (s.text.box.adjusted(-pad, -pad, pad, pad).contains(inv.map(p)))
            return i;
    }
    return std::nullopt;
}

bool TextController::editAt(qreal x, qreal y)
{
    const CelPtr cel = doc()->cel(doc()->currentFrameId(), doc()->currentLayerId());
    if (!cel)
        return false;
    const std::optional<int> hit = hitText(cel->strokes(), QPointF(x, y));
    if (!hit)
        return false;
    if (editing_ && !confirm() && editing_)
        return false;
    if (!editor_->prepareForEdit())
        return false;
    if (!editor_->engine()->canDraw()) {
        setStatus(tr("A camada atual está bloqueada ou oculta."));
        return false;
    }
    frame_ = doc()->currentFrameId();
    layer_ = doc()->currentLayerId();
    const CelPtr now = doc()->cel(frame_, layer_);
    original_ = now->strokes().at(*hit);
    originalIndex_ = *hit;
    draft_ = original_->text;
    loadTransform();
    scope_ = draft_.group != 0 ? QStringLiteral("layer") : QStringLiteral("frame");
    editing_ = true;
    setStatus(QString());
    emit editingChanged();
    changed();
    return true;
}

void TextController::moveBy(qreal dx, qreal dy)
{
    if (!editing_ || !std::isfinite(dx) || !std::isfinite(dy))
        return;
    pos_ += QPointF(dx, dy);
    rebuildTransform();
    changed();
}

void TextController::pointer(int phase, QPointF p, int)
{
    if (stage_->tool() != QLatin1String("text"))
        return;
    switch (phase) {
    case StageViewport::EditPress: {
        if (editing_) {
            bool ok = false;
            const QTransform inv = draft_.transform.inverted(&ok);
            if (ok && draft_.box.adjusted(-6, -6, 6, 6).contains(inv.map(p))) {
                dragging_ = true;
                dragFrom_ = p;
                return;
            }
            confirm(); // tocar fora confirma (o próximo toque cria outro texto)
            return;
        }
        if (!editAt(p.x(), p.y()))
            beginAt(p.x(), p.y());
        return;
    }
    case StageViewport::EditDrag:
        if (dragging_) {
            moveBy(p.x() - dragFrom_.x(), p.y() - dragFrom_.y());
            dragFrom_ = p;
        }
        return;
    default:
        dragging_ = false;
        return;
    }
}

void TextController::changed()
{
    draft_.box = text::measure(draft_);
    emit textChanged();
    updateGuide();
    previewTimer_.start();
}

void TextController::updateGuide()
{
    if (!editing_) {
        stage_->viewport()->setGuide({});
        return;
    }
    const QRectF b = draft_.box.adjusted(-3, -3, 3, 3);
    stage_->viewport()->setGuide(draft_.transform.map(QPolygonF({b.topLeft(), b.topRight(), b.bottomRight(), b.bottomLeft()})));
}

void TextController::flushPreview()
{
    if (previewTimer_.isActive()) {
        previewTimer_.stop();
        updatePreview();
    }
}

void TextController::updatePreview()
{
    FrameRenderer* r = editor_->renderer();
    if (!editing_) {
        r->clearPreviewOverride();
        return;
    }
    const QRect workspace = editor_->engine()->workspaceRect();
    const Stroke s = textStroke(draft_, 0);
    const bool showText = !draft_.content.isEmpty();
    if (!original_) { // texto novo: o desenho atual (do cache) + o texto por cima
        const CelRaster base = editor_->engine()->celRaster(frame_, layer_);
        QRect area = base.isNull() ? QRect() : base.rect();
        if (showText)
            area |= CelContent::strokeBounds(s);
        area &= workspace;
        if (area.isEmpty()) {
            r->setPreviewOverride(frame_, layer_, CelRaster{});
            return;
        }
        QImage img(area.size(), QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        if (!base.isNull()) {
            QPainter p(&img);
            p.setCompositionMode(QPainter::CompositionMode_Source);
            p.drawImage(base.origin - area.topLeft(), base.image);
        }
        if (showText)
            StrokeRenderer::apply(img, area.topLeft(), s);
        r->setPreviewOverride(frame_, layer_, CelRaster{img, area.topLeft()});
        return;
    }
    // texto existente: refaz a célula com o texto editado no MESMO lugar da ordem dos traços
    const CelPtr cel = doc()->cel(frame_, layer_);
    QList<Stroke> list = cel ? cel->strokes() : QList<Stroke>();
    if (originalIndex_ >= 0 && originalIndex_ < list.size()) {
        if (showText)
            list[originalIndex_] = s;
        else
            list.removeAt(originalIndex_);
    }
    QRect area;
    for (const Stroke& st : list)
        area |= CelContent::strokeBounds(st);
    area &= workspace;
    if (area.isEmpty()) {
        r->setPreviewOverride(frame_, layer_, CelRaster{});
        return;
    }
    QImage img(area.size(), QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    StrokeRenderer::replayAt(img, area.topLeft(), list);
    r->setPreviewOverride(frame_, layer_, CelRaster{img, area.topLeft()});
}

void TextController::end()
{
    previewTimer_.stop();
    const bool was = editing_;
    editing_ = false;
    dragging_ = false;
    original_.reset();
    originalIndex_ = -1;
    editor_->renderer()->clearPreviewOverride();
    stage_->viewport()->setGuide({});
    if (was) {
        emit editingChanged();
        emit textChanged();
    }
}

void TextController::cancel()
{
    end();
}

void TextController::embedFontIfAllowed(const QString& family)
{
    if (const auto font = fonts_->embeddable(family))
        doc()->addFont(*font); // licença instalável/editável: vai dentro do projeto
}

bool TextController::applyToCopies(const QString& text, const std::function<CelPtr(const CelPtr&, int)>& edit)
{
    AnimationDocument* d = doc();
    const QList<AnimationFrame> before = d->scene().frames;
    QList<AnimationFrame> after = before;
    bool changedAny = false;
    for (int i = 0; i < after.size(); ++i) {
        const CelPtr cel = after[i].cel(layer_);
        const CelPtr next = edit(cel, i);
        if (next != cel) {
            after[i].setCel(layer_, next);
            changedAny = true;
        }
    }
    if (!changedAny)
        return false;
    applying_ = true;
    editor_->undoStack()->push(std::make_unique<FramesCommand>(d, text, before, d->currentFrameId(), after, d->currentFrameId()));
    applying_ = false;
    return true;
}

bool TextController::confirm()
{
    if (!editing_)
        return false;
    if (draft_.content.trimmed().isEmpty()) {
        if (original_)
            return remove(); // apagar todo o texto = excluir
        end();
        return false;
    }
    AnimationDocument* d = doc();
    const Layer* layer = d->layerById(layer_);
    if (d->indexOfFrame(frame_) < 0 || !layer || layer->locked) {
        end();
        setStatus(tr("O quadro ou a camada não aceita mais o texto."));
        return false;
    }
    if (!editor_->prepareForEdit())
        return false;
    if (original_ && original_->text == draft_ && scope_ == (draft_.group ? QStringLiteral("layer") : QStringLiteral("frame"))) {
        end(); // nada mudou
        return true;
    }
    embedFontIfAllowed(draft_.family);
    const auto newId = [d] { return d->allocateContentId(); };
    bool ok = false;
    const bool allFrames = scope_ == QLatin1String("layer");
    if (!original_ && !allFrames) { // texto novo, só neste quadro
        const CelPtr cel = d->cel(frame_, layer_);
        const Stroke s = textStroke(draft_, d->allocateStrokeId());
        const CelPtr after = cel ? cel->withStroke(newId(), s) : CelContent::create(newId(), {s});
        applying_ = true;
        editor_->undoStack()->push(std::make_unique<SetCelCommand>(d, frame_, layer_, cel, after, later("Texto")));
        applying_ = false;
        ok = true;
    } else if (!original_) { // texto novo em todos os quadros da camada (cópias ligadas)
        TextElement t = draft_;
        t.group = d->allocateStrokeId();
        const int current = d->indexOfFrame(frame_);
        ok = applyToCopies(later("Texto em todos os quadros"), [&](const CelPtr& cel, int) {
            const Stroke s = textStroke(t, d->allocateStrokeId());
            return cel ? cel->withStroke(newId(), s) : CelContent::create(newId(), {s});
        });
        Q_UNUSED(current);
    } else {
        // texto existente: o quadro atual recebe o rascunho inteiro; as cópias ligadas recebem conteúdo e estilo (cada
        // uma mantém a posição dela). "Na camada" num texto que era só deste quadro cria as cópias nos outros quadros.
        const quint64 oldGroup = original_->text.group;
        const quint64 group = allFrames ? (oldGroup ? oldGroup : d->allocateStrokeId()) : 0;
        const StrokeId originalId = original_->id;
        TextElement t = draft_;
        t.group = group;
        ok = applyToCopies(later("Editar texto"), [&](const CelPtr& cel, int index) -> CelPtr {
            const bool current = d->frameAt(index).id() == frame_;
            QList<Stroke> list = cel ? cel->strokes() : QList<Stroke>();
            bool touched = false;
            bool hasCopy = false;
            for (Stroke& s : list) {
                if (!s.isText())
                    continue;
                if (current && s.id == originalId) {
                    s = textStroke(t, d->allocateStrokeId());
                    touched = true;
                } else if (!current && oldGroup != 0 && s.text.group == oldGroup) {
                    hasCopy = true;
                    if (!allFrames) // virou "só neste quadro": as outras cópias continuam, desligadas
                        continue;
                    TextElement copy = t;
                    copy.transform = s.text.transform; // a posição de cada cópia é dela
                    copy.box = text::measure(copy);
                    s = textStroke(copy, d->allocateStrokeId());
                    touched = true;
                }
            }
            if (!current && allFrames && !hasCopy && oldGroup == 0) { // espalhar um texto que era só deste quadro
                list.append(textStroke(t, d->allocateStrokeId()));
                touched = true;
            }
            if (!touched)
                return cel;
            return CelContent::create(newId(), list);
        });
    }
    style_ = draft_;
    end();
    return ok;
}

bool TextController::remove()
{
    if (!editing_)
        return false;
    if (!original_) {
        end();
        return false;
    }
    if (!editor_->prepareForEdit())
        return false;
    AnimationDocument* d = doc();
    const quint64 group = original_->text.group;
    const StrokeId originalId = original_->id;
    const bool all = group != 0 && scope_ == QLatin1String("layer");
    const bool ok = applyToCopies(all ? later("Excluir texto em todos os quadros") : later("Excluir texto"), [&](const CelPtr& cel, int index) -> CelPtr {
        if (!cel)
            return cel;
        const bool current = d->frameAt(index).id() == frame_;
        QList<Stroke> list = cel->strokes();
        const qsizetype n = list.size();
        list.removeIf([&](const Stroke& s) { return s.isText() && ((current && s.id == originalId) || (all && s.text.group == group)); });
        if (list.size() == n)
            return cel;
        return list.isEmpty() ? CelPtr() : CelContent::create(d->allocateContentId(), list);
    });
    end();
    return ok;
}

bool TextController::convertToDrawing()
{
    if (!editing_ || draft_.content.trimmed().isEmpty())
        return false;
    const bool all = scope_ == QLatin1String("layer");
    // grava primeiro o que está na tela; depois troca o(s) texto(s) pelos pixels
    const LayerId layer = layer_;
    const FrameId frame = frame_;
    const quint64 group = original_ ? original_->text.group : 0;
    const qsizetype countBefore = doc()->cel(frame, layer) ? doc()->cel(frame, layer)->strokeCount() : 0;
    const StrokeId knownId = original_ ? original_->id : kInvalidStrokeId;
    if (!confirm())
        return false;
    AnimationDocument* d = doc();
    // o texto confirmado: o último traço (novo) ou o que tinha o mesmo grupo / estava na mesma posição
    const CelPtr now = d->cel(frame, layer);
    if (!now)
        return false;
    quint64 finalGroup = group;
    StrokeId target = kInvalidStrokeId;
    const QList<Stroke>& strokes = now->strokes();
    if (knownId == kInvalidStrokeId && strokes.size() > countBefore && strokes.last().isText()) {
        target = strokes.last().id;
        finalGroup = strokes.last().text.group;
    } else {
        for (const Stroke& s : strokes)
            if (s.isText() && ((group != 0 && s.text.group == group) || s.id == knownId))
                target = s.id, finalGroup = s.text.group;
    }
    if (target == kInvalidStrokeId)
        return false;
    layer_ = layer;
    const QRect workspace = editor_->engine()->workspaceRect();
    const EditIds ids{[d] { return d->allocateContentId(); }, [d] { return d->allocateStrokeId(); }};
    DrawingEngine* engine = editor_->engine();
    const bool ok = applyToCopies(later("Converter texto em desenho"), [&](const CelPtr& cel, int index) -> CelPtr {
        if (!cel)
            return cel;
        const FrameId fid = d->frameAt(index).id();
        const bool current = fid == frame;
        if (!current && !(all && finalGroup != 0))
            return cel;
        QList<Stroke> list = cel->strokes();
        QRect rect;
        const qsizetype n = list.size();
        list.removeIf([&](const Stroke& s) {
            const bool hit = s.isText() && ((current && s.id == target) || (all && finalGroup != 0 && s.text.group == finalGroup));
            if (hit)
                rect |= CelContent::strokeBounds(s);
            return hit;
        });
        if (list.size() == n)
            return cel;
        const CelRaster full = engine->celRaster(fid, layer); // a célula como está (com o texto)
        rect &= full.rect() & workspace;
        const CelPtr base = list.isEmpty() ? CelPtr() : CelContent::create(ids.content(), list);
        if (rect.isEmpty() || full.isNull())
            return base;
        return withPixels(base, CelRaster{full.image.copy(rect.translated(-full.origin)), rect.topLeft()}, ids);
    });
    if (ok)
        setStatus(tr("Texto convertido em desenho."));
    return ok;
}

// ------------------------------------------------------------------------------------------------ fontes
bool TextController::importFont(const QString& pathOrUrl)
{
    QString error;
    const QStringList families = fonts_->importFile(localPath(pathOrUrl), &error);
    if (families.isEmpty()) {
        setStatus(tr("Fonte não importada: %1").arg(error));
        return false;
    }
    const FontLibrary::Imported* i = fonts_->importedFamily(families.first());
    const QString license = i ? i->info.embeddingLabel() : QString();
    setStatus(i && i->info.canEmbed()
                  ? tr("Fonte \"%1\" importada (incorporação: %2; vai junto no projeto).").arg(families.join(QStringLiteral(", ")), license)
                  : tr("Fonte \"%1\" importada (incorporação: %2): a licença não permite levá-la dentro do projeto; em outro aparelho "
                       "o texto usa a fonte padrão até ela ser instalada.").arg(families.join(QStringLiteral(", ")), license));
    if (editing_)
        setFamily(families.first());
    emit fontsChanged();
    return true;
}

bool TextController::removeFont(const QString& family)
{
    const bool ok = fonts_->remove(family);
    if (ok)
        emit fontsChanged();
    return ok;
}

} // namespace flippad
