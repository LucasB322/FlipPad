#include "CraftSurface.h"
#include "LegibleLook.h"

#include <QPainter>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <QTimerEvent>

#include <algorithm>
#include <array>
#include <cmath>

#include "brand/Textures.h"

namespace flippad::papercraft {

namespace {

// Duas mudanças de tamanho em menos de 120 ms = sem parar. As peças grandes esticam já na primeira (o começo do arraste não
// pode engasgar); as pequenas são remontadas na hora, que custa quase nada.
constexpr int kLiveMs = 120, kSettleMs = 90;
constexpr double kLargePiece = 30000; // px² lógicos

// O nó de uma peça: a imagem inteira ou, esticando, a mesma imagem em nove partes (este nó é a primeira).
class PieceNode : public QSGSimpleTextureNode {
public:
    PieceNode()
    {
        setOwnsTexture(true);
        setFiltering(QSGTexture::Linear);
    }
    ~PieceNode() override { whole(); }
    // `margins`: o que sai para fora da face; `corner`: até onde vão os cantos (px do aparelho)
    void place(QSGTexture* texture, const QRectF& area, QSize face, QMargins margins, int corner, double k, bool complete)
    {
        whole();
        setTexture(texture);
        setSourceRect(QRectF(QPointF(0, 0), QSizeF(texture->textureSize())));
        setRect(area);
        face_ = face;
        margins_ = margins;
        corner_ = corner;
        k_ = k;
        complete_ = complete;
    }
    bool stretch(QSizeF to)
    {
        const QSize now(int(std::lround(to.width() * k_)), int(std::lround(to.height() * k_)));
        const QMargins fixed = margins_ + QMargins(corner_, corner_, corner_, corner_);
        const auto fits = [this](int was, int is) { // o meio de um lado estica no máximo 2,5 vezes
            if (was == is)
                return true;
            const double a = was - 2 * corner_, b = is - 2 * corner_;
            return a >= 4 && b >= 1 && b / a < 2.5 && b / a > 0.4;
        };
        if (!complete_ || !texture() || !fits(face_.width(), now.width()) || !fits(face_.height(), now.height()))
            return false;
        const auto cuts = [](int total, int first, int last) {
            const int a = std::clamp(first, 0, total), b = std::clamp(total - last, a, total);
            return std::array<int, 4>{0, a, b, total};
        };
        const int extraW = margins_.left() + margins_.right(), extraH = margins_.top() + margins_.bottom();
        const auto sx = cuts(face_.width() + extraW, fixed.left(), fixed.right()), sy = cuts(face_.height() + extraH, fixed.top(), fixed.bottom());
        const auto tx = cuts(now.width() + extraW, fixed.left(), fixed.right()), ty = cuts(now.height() + extraH, fixed.top(), fixed.bottom());
        for (size_t i = 0; i < 9; ++i) {
            QSGSimpleTextureNode* part = this;
            if (i > 0) {
                if (!parts_[i - 1]) {
                    parts_[i - 1] = new QSGSimpleTextureNode;
                    parts_[i - 1]->setOwnsTexture(false);
                    parts_[i - 1]->setTexture(texture());
                    parts_[i - 1]->setFiltering(QSGTexture::Linear);
                    appendChildNode(parts_[i - 1]);
                }
                part = parts_[i - 1];
            }
            const size_t x = i % 3, y = i / 3;
            part->setSourceRect(QRectF(sx[x], sy[y], sx[x + 1] - sx[x], sy[y + 1] - sy[y]));
            part->setRect(QRectF((tx[x] - margins_.left()) / k_, (ty[y] - margins_.top()) / k_, (tx[x + 1] - tx[x]) / k_, (ty[y + 1] - ty[y]) / k_));
        }
        return true;
    }

private:
    void whole()
    {
        for (QSGSimpleTextureNode*& part : parts_) {
            if (!part)
                continue;
            removeChildNode(part);
            delete part;
            part = nullptr;
        }
    }
    std::array<QSGSimpleTextureNode*, 8> parts_{};
    QSize face_;
    QMargins margins_;
    int corner_ = 0;
    double k_ = 1;
    bool complete_ = false; // a imagem tem a peça inteira (não só a parte visível)
};

} // namespace

// px do aparelho por px do item: a densidade da tela e a ampliação da interface (Acessibilidade > Tamanho da interface)
static double pieceDensity(const QQuickWindow* window) { return window->effectiveDevicePixelRatio() * PaintDensity::scale(); }

CraftSurface::CraftSurface(QQuickItem* parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
    setAntialiasing(true);
    connect(PaintDensity::instance(), &PaintDensity::changed, this, [this] { repaint(); });
    connect(LegibleLook::instance(), &LegibleLook::changed, this, [this] { repaint(); });
}

// Peças escondidas (painéis fechados, o editor atrás da abertura) não são pintadas: o Qt pintaria todas, e a primeira
// entrada no editor pagaria por cada painel que ainda nem abriu. Elas só mandam preparar o molde em segundo plano
// (updatePolish, chamado também para itens escondidos, com o layout já assentado) e são montadas quando aparecem.
void CraftSurface::repaint(bool mould)
{
    dirty_ = true;
    if (mould) {
        newMould_ = true;
        polish();
    }
    if (isVisible())
        update();
}

void CraftSurface::updatePolish()
{
    if (!newMould_ || !window())
        return;
    newMould_ = false;
    warmSlab(size(), style_, pieceDensity(window()));
}

void CraftSurface::setMaterial(const QString& m)
{
    if (m == materialName_)
        return;
    materialName_ = m;
    style_.material = materialFromName(m);
    repaint();
    emit styleChanged();
}

void CraftSurface::setPress(qreal p)
{
    p = std::clamp<qreal>(p, 0, 1);
    if (qFuzzyCompare(p + 1, press_ + 1))
        return;
    press_ = p;
    repaint(false);
    emit pressChanged();
}

void CraftSurface::setVisibleArea(const QRectF& area)
{
    if (area == visible_)
        return;
    visible_ = area;
    repaint(false);
}

void CraftSurface::geometryChange(const QRectF& now, const QRectF& before)
{
    QQuickItem::geometryChange(now, before);
    if (now.size() == before.size())
        return;
    const bool unbroken = lastResize_.isValid() && lastResize_.elapsed() < kLiveMs;
    lastResize_.start();
    if (dirty_ || !isVisible() || (!unbroken && now.width() * now.height() < kLargePiece)) {
        repaint();
        return;
    }
    stretching_ = true;
    settle_.start(kSettleMs, this);
    update();
}

void CraftSurface::timerEvent(QTimerEvent* event)
{
    if (event->timerId() != settle_.timerId()) {
        QQuickItem::timerEvent(event);
        return;
    }
    settle_.stop();
    stretching_ = false;
    repaint();
}

void CraftSurface::itemChange(ItemChange change, const ItemChangeData& data)
{
    QQuickItem::itemChange(change, data);
    if (change == ItemDevicePixelRatioHasChanged || change == ItemSceneChange)
        repaint();
    else if (change == ItemVisibleHasChanged && data.boolValue && dirty_)
        update();
}

QImage CraftSurface::render(qreal k, QRectF* area) const
{
    const QMarginsF m = slabMargins(style_);
    const int w = int(std::lround(width() * k)), h = int(std::lround(height() * k));
    const int l = int(std::ceil(m.left() * k)), t = int(std::ceil(m.top() * k)), r = int(std::ceil(m.right() * k)), b = int(std::ceil(m.bottom() * k));
    QRect full(-l, -t, w + l + r, h + t + b);
    if (!visible_.isNull())
        full = full.intersected(QRectF(visible_.x() * k, visible_.y() * k, visible_.width() * k, visible_.height() * k).toAlignedRect());
    if (w < 2 || h < 2 || full.isEmpty())
        return {};
    QImage img(full.size(), QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    {
        QPainter p(&img);
        p.translate(-full.topLeft());
        p.scale(k, k);
        paintSlab(&p, QRectF(0, 0, w / k, h / k), style_, press_, k);
    }
    if (area)
        *area = QRectF(full.x() / k, full.y() / k, full.width() / k, full.height() / k);
    return img;
}

QSGNode* CraftSurface::updatePaintNode(QSGNode* old, UpdatePaintNodeData*)
{
    auto* node = static_cast<PieceNode*>(old);
    if (!isVisible() || (node && !dirty_ && (!stretching_ || node->stretch(size()))))
        return node;
    dirty_ = false;
    QRectF area;
    const double k = pieceDensity(window());
    const QImage img = render(k, &area);
    if (img.isNull()) {
        delete node;
        return nullptr;
    }
    if (!node)
        node = new PieceNode;
    // peças pequenas (botões, fichas) dividem o atlas do Qt: menos trocas de textura por quadro
    QQuickWindow::CreateTextureOptions options = QQuickWindow::TextureHasAlphaChannel;
    if (img.width() <= 512 && img.height() <= 256)
        options |= QQuickWindow::TextureCanUseAtlas;
    const QMarginsF m = slabMargins(style_);
    const QMargins margins(int(std::ceil(m.left() * k)), int(std::ceil(m.top() * k)), int(std::ceil(m.right() * k)), int(std::ceil(m.bottom() * k)));
    const QSize face(int(std::lround(width() * k)), int(std::lround(height() * k)));
    const bool complete = img.width() == face.width() + margins.left() + margins.right() && img.height() == face.height() + margins.top() + margins.bottom();
    node->place(window()->createTextureFromImage(img, options), area, face, margins, slabCorner(style_, k), k, complete);
    return node;
}

// --------------------------------------------------------------- StageFrame
StageFrame::StageFrame(QQuickItem* parent) : CraftSurface(parent)
{
    setMaterial(QStringLiteral("madeira"));
    setTransformOrigin(TopLeft);
    style_.recess = 8;
    style_.rim = 16;
    style_.thickness = 10;
    style_.radius = 6;
    connect(this, &CraftSurface::styleChanged, this, &StageFrame::follow);
}

// (e não uma ligação com `parentChanged`: o QQuickItem solta o pai ao ser destruído, com a moldura já desmontada)
void StageFrame::itemChange(ItemChange change, const ItemChangeData& data)
{
    CraftSurface::itemChange(change, data);
    if (change == ItemParentHasChanged)
        follow();
}

void StageFrame::setViewport(StageViewport* v)
{
    if (v == viewport_)
        return;
    if (viewport_)
        viewport_->disconnect(this);
    viewport_ = v;
    if (viewport_) {
        connect(viewport_, &StageViewport::changed, this, &StageFrame::follow);
        fitMargin_ = -1;
    }
    follow();
    emit viewportChanged();
}

namespace {
constexpr double kNear = 2.5; // do quadro à moldura, embaixo e à direita (sem paredes à vista)
double shadowReach(double recess) { return 3.2 + recess * 0.43; } // a maciez da sombra e o ondulado do recorte
}

double StageFrame::gapLeft() const { return style_.recess * (kWallX + kThrowX) + shadowReach(style_.recess); }
double StageFrame::gapTop() const { return style_.recess * (kWallY + kThrowY) + shadowReach(style_.recess); }

void StageFrame::refit()
{
    // O "ajustar" do StageView tem uma folga só, igual dos quatro lados. Aqui sai a menor em que a moldura inteira ainda
    // cabe na vista: o quadro fica do maior tamanho possível, limitado pela altura ou pela largura.
    const QQuickItem* view = parentItem();
    const QSize stage = viewport_->view().stageSize();
    const double x = std::max(gapLeft(), kNear + style_.thickness * kWallX) + style_.rim + 1;
    const double y = std::max(gapTop(), kNear + style_.thickness * kWallY) + style_.rim + 1;
    const double w = view->width(), h = view->height();
    if (w <= 2 * x + 8 || h <= 2 * y + 8)
        return;
    const double zoom = std::min((w - 2 * x) / stage.width(), (h - 2 * y) / stage.height());
    const double margin = std::min((w - zoom * stage.width()) / 2, (h - zoom * stage.height()) / 2);
    if (std::abs(margin - fitMargin_) < 0.01)
        return;
    fitMargin_ = margin;
    viewport_->setFitPadding(margin); // avisa pelo `changed`: a moldura acompanha
    emit viewportChanged();
}

void StageFrame::follow()
{
    if (!viewport_ || !parentItem())
        return;
    refit();
    const StageView& v = viewport_->view();
    const double rim = style_.rim, left = gapLeft(), top = gapTop();
    const double w = v.stageSize().width() * v.zoom(), h = v.stageSize().height() * v.zoom();
    const double a = v.rotation() * 3.14159265358979323846 / 180;
    const QPointF corner = v.toViewport(QPointF(0, 0));
    const QPointF out(-(left + rim), -(top + rim));
    setRotation(v.rotation());
    setPosition(corner + QPointF(out.x() * std::cos(a) - out.y() * std::sin(a), out.x() * std::sin(a) + out.y() * std::cos(a)));
    setSize(QSizeF(w + left + kNear + 2 * rim, h + top + kNear + 2 * rim));
    // Enquanto cabe na vista, a moldura é pintada inteira. Com muito zoom, só o pedaço à vista, com sobra: arrastar a vista
    // não repinta a cada passo; e nada, quando ela sai toda da tela.
    const QQuickItem* item = parentItem();
    const QRectF view = mapRectFromItem(item, QRectF(0, 0, item->width(), item->height())).adjusted(-2, -2, 2, 2);
    static const QRectF kNothing(-1e6, -1e6, 1, 1);
    if (width() <= view.width() * 1.3 && height() <= view.height() * 1.3)
        setVisibleArea(QRectF());
    else if (QRectF(0, 0, width(), height()).adjusted(rim + 2, rim + 2, -rim - 2, -rim - 2).contains(view))
        setVisibleArea(kNothing);
    else if (visibleArea().isNull() || !visibleArea().contains(view) || visibleArea().width() > view.width() * 2)
        setVisibleArea(view.adjusted(-view.width() / 4, -view.height() / 4, view.width() / 4, view.height() / 4));
}

// --------------------------------------------------------------- CraftWedge
CraftWedge::CraftWedge(QQuickItem* parent) : DensePaintedItem(parent)
{
    setAntialiasing(true);
    connect(this, &CraftWedge::changed, this, [this] { update(); });
}

void CraftWedge::paint(QPainter* p)
{
    const double len = vertical_ ? height() : width(), across = vertical_ ? width() : height();
    if (len < 4 || across < 4)
        return;
    const double c = across / 2 - 1; // sobra 1 px para a espessura e a sombra
    // a cunha até a fração `f` do comprimento, da ponta fina para a grossa
    const auto shape = [&](double f, double grow) {
        const double a = thin_ / 2 + grow, b = thin_ / 2 + (thick_ - thin_) / 2 * f + grow, end = 1 + (len - 5) * f;
        QPolygonF poly{QPointF(1, c - a), QPointF(1, c + a), QPointF(end, c + b), QPointF(end, c - b)};
        if (vertical_)
            for (QPointF& q : poly)
                q = QPointF(q.y(), len - 3 - q.x());
        return poly;
    };
    p->setRenderHint(QPainter::Antialiasing, true);
    p->setPen(Qt::NoPen);
    p->setBrush(QColor(60, 34, 10, 60));
    p->drawPolygon(shape(1, 0.4).translated(1.6, 2.6));
    p->setBrush(QColor(0xA8, 0x7F, 0x4E));
    p->drawPolygon(shape(1, 0).translated(0.7, 1.7)); // a espessura
    const double scale = std::max(0.25, p->transform().m11());
    QBrush wood(materialTexture(Material::Wood, QColor(0xDE, 0xBE, 0x90), scale));
    QTransform t;
    if (vertical_)
        t.rotate(90);
    t.scale(1 / std::min(scale, 1.5), 1 / std::min(scale, 1.5));
    wood.setTransform(t);
    p->setRenderHint(QPainter::SmoothPixmapTransform, true);
    p->setBrush(wood);
    p->setPen(QPen(edge_, 1));
    p->drawPolygon(shape(1, 0));
    if (position_ > 0.002) { // a tinta até a alça
        p->setPen(Qt::NoPen);
        p->setBrush(ink_);
        p->drawPolygon(shape(std::clamp<double>(position_, 0, 1), -0.2));
    }
}

// --------------------------------------------------------------- CraftCard
QSGNode* CraftCard::updatePaintNode(QSGNode* old, UpdatePaintNodeData* data)
{
    skipped_ = !isVisible(); // como em CraftSurface: escondida, espera
    return skipped_ ? old : PaperCard::updatePaintNode(old, data);
}

void CraftCard::geometryChange(const QRectF& now, const QRectF& before)
{
    PaperCard::geometryChange(now, before);
    if (now.size() != before.size())
        polish();
}

void CraftCard::itemChange(ItemChange change, const ItemChangeData& data)
{
    PaperCard::itemChange(change, data);
    if (change == ItemVisibleHasChanged && data.boolValue && skipped_)
        update();
}

void CraftCard::updatePolish()
{
    SlabStyle style;
    QRectF face;
    if (window() && slab(&style, &face))
        warmSlab(face.size(), style, pieceDensity(window()));
}

bool CraftCard::slab(SlabStyle* style, QRectF* area) const
{
    const double w = width(), h = height();
    if (w < 8 || h < 8 || color().alphaF() < 0.5 || texture() == QLatin1String("xadrez"))
        return false;
    SlabStyle& s = *style;
    const QColor c = color().alpha() == 255 ? color() : QColor(color().rgb());
    const double hue = c.hslHueF() * 360, sat = c.hslSaturationF(), light = c.lightnessF();
    const bool kraft = textured() && hue > 22 && hue < 50 && sat > 0.22 && light > 0.35 && light < 0.8;
    s.material = texture() == QLatin1String("madeira") ? Material::Wood : (kraft ? Material::Kraft : Material::Card);
    s.face = c;
    s.side = sideColor();
    const double room = h / 4;
    s.thickness = std::clamp(thickness() > 0 ? thickness() * 1.25 : 2.2, 1.6, std::max(1.6, room));
    s.radius = radius();
    s.roughness = std::min(0.6, wobble() * 0.5 + 0.25);
    s.shadow = PaperCard::shadow() > 0 ? std::clamp(0.55 + PaperCard::shadow() * 0.12, 0.6, 1.0) : 0;
    s.variant = int(brand::stableSeed(seedKey()) & 3);
    const QColor e = edgeColor();
    if (edgeWidth() > 1.2 && e.alpha() > 0 && e.hsvSaturationF() > 0.45 && e.lightnessF() > 0.3) { // borda colorida = seleção
        s.accent = e;
        s.accentWidth = std::min<double>(edgeWidth(), 2.2);
    }
    // a face, as paredes e a sombra cabem dentro do item (o layout das telas reaproveitadas não muda)
    const double reach = s.shadow > 0 ? std::min(4.0, 1.0 + PaperCard::shadow()) : 0.5;
    *area = QRectF(2, 1.5, w - 4 - s.thickness * kWallX, h - 2 - s.thickness * kWallY - reach);
    return area->width() >= 6 && area->height() >= 6;
}

void CraftCard::paint(QPainter* painter)
{
    SlabStyle style;
    QRectF face;
    if (slab(&style, &face))
        paintSlab(painter, face, style, press(), std::max(0.25, painter->transform().m11()));
    else
        PaperCard::paint(painter); // transparências e o xadrez da opacidade continuam como eram
}

} // namespace flippad::papercraft
