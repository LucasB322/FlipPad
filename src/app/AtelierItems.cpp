#include "app/AtelierItems.h"
#include "app/IconTable.h"

#include <QFileInfo>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

#include "brand/Textures.h"
#include "domain/Language.h"

namespace flippad {

// ------------------------------------------------------------------ ArtItem
ArtItem::ArtItem(QQuickItem* parent) : DensePaintedItem(parent)
{
    setAntialiasing(true);
}

QString ArtItem::resolve(const QString& source)
{
    if (source.isEmpty() || source.startsWith(u':') || source.startsWith(u'/') || QFileInfo(source).isAbsolute())
        return source;
    if (source.startsWith(QLatin1String("qrc:")))
        return source.mid(3);
    return QStringLiteral(":/branding/") + source;
}

void ArtItem::setSource(const QString& source)
{
    if (source == source_)
        return;
    source_ = source;
    art_ = source.isEmpty() ? brand::SvgArt{} : brand::SvgArt::load(resolve(source));
    emit sourceChanged();
    update();
}

void ArtItem::setReveal(qreal reveal)
{
    reveal = std::clamp(reveal, 0.0, 1.0);
    if (qFuzzyCompare(reveal, reveal_))
        return;
    reveal_ = reveal;
    emit revealChanged();
    update();
}

void ArtItem::setGroup(const QString& group)
{
    if (group == group_)
        return;
    group_ = group;
    emit groupChanged();
    update();
}

qreal ArtItem::aspectRatio() const
{
    const QRectF vb = art_.viewBox();
    return vb.height() > 0 ? vb.width() / vb.height() : 1.0;
}

void ArtItem::paint(QPainter* painter)
{
    if (art_.isNull() || reveal_ <= 0.0)
        return;
    art_.paint(*painter, boundingRect(), reveal_, group_);
}

// ------------------------------------------------------------------ PaperCard
PaperCard::PaperCard(QQuickItem* parent) : DensePaintedItem(parent)
{
    setAntialiasing(true);
}

#define FLIPPAD_SETTER(Name, member, Type)                                                                                \
    void PaperCard::Name(Type v)                                                                                          \
    {                                                                                                                     \
        if (member == v)                                                                                                  \
            return;                                                                                                       \
        member = v;                                                                                                       \
        emit styleChanged();                                                                                              \
        update();                                                                                                         \
    }
FLIPPAD_SETTER(setColor, color_, const QColor&)
FLIPPAD_SETTER(setEdgeColor, edge_, const QColor&)
FLIPPAD_SETTER(setEdgeWidth, edgeWidth_, qreal)
FLIPPAD_SETTER(setRadius, radius_, qreal)
FLIPPAD_SETTER(setWobble, wobble_, qreal)
FLIPPAD_SETTER(setShadow, shadow_, qreal)
FLIPPAD_SETTER(setTextured, textured_, bool)
FLIPPAD_SETTER(setSeedKey, seedKey_, const QString&)
FLIPPAD_SETTER(setTexture, texture_, const QString&)
FLIPPAD_SETTER(setColor2, color2_, const QColor&)
#undef FLIPPAD_SETTER

void PaperCard::setThickness(qreal t)
{
    t = std::max<qreal>(0.0, t);
    if (qFuzzyCompare(t + 1, thickness_ + 1))
        return;
    thickness_ = t;
    emit styleChanged();
    update();
}

void PaperCard::setPress(qreal p)
{
    p = std::clamp<qreal>(p, 0.0, 1.0);
    if (qFuzzyCompare(p + 1, press_ + 1))
        return;
    press_ = p;
    emit styleChanged();
    update();
}

void PaperCard::setSideColor(const QColor& c)
{
    if (c == side_)
        return;
    side_ = c;
    emit styleChanged();
    update();
}

void PaperCard::setHighlight(bool h)
{
    if (h == highlight_)
        return;
    highlight_ = h;
    emit styleChanged();
    update();
}

// Papel de verdade (dez/2026, as imagens de referência da interface): sem contorno de tinta e sem tremor — a borda é o
// fio do próprio papel (um tom mais escuro que a face), a face tem luz em cima e um leve degradê, a espessura aparece
// embaixo como papelão e a sombra é macia (camadas translúcidas, pintadas uma vez por tamanho). Uma borda COLORIDA
// (o azul da seleção, o laranja do quadro atual) continua colorida, só fina; a borda escura de antes (o contorno de
// tinta) vira o fio do papel. `wobble` não entorta mais nada (fica para compatibilidade).
void PaperCard::paint(QPainter* painter)
{
    const qreal w = width(), h = height();
    if (w < 4 || h < 4)
        return;
    painter->setRenderHint(QPainter::Antialiasing, true);
    const qreal shadow = std::clamp<qreal>(shadow_, 0.0, h / 5.0);
    const qreal thick = std::clamp<qreal>(thickness_, 0.0, h / 4.0);
    const qreal mx = 1.0 + std::min<qreal>(shadow * 0.3, 2.0);
    const QRectF r(mx, 1.0, w - 2 * mx, h - 1.5 - shadow - thick);
    if (r.width() <= 2 || r.height() <= 2)
        return;
    const qreal rad = std::min(radius_, std::min(r.width(), r.height()) / 2);
    const QRectF body = r.adjusted(0, 0, 0, thick); // a face e a espessura embaixo dela
    painter->setPen(Qt::NoPen);
    if (shadow > 0.0 && color_.alpha() > 0) { // sombra macia na mesa (mais escura perto da peça)
        constexpr int kLayers = 5;
        for (int i = 0; i < kLayers; ++i) {
            const qreal k = qreal(i + 1) / kLayers;
            const qreal grow = shadow * 0.45 * k + 0.3;
            painter->setBrush(QColor(78, 50, 22, int(28 * (1.15 - k) * color_.alphaF())));
            painter->drawRoundedRect(body.adjusted(-grow, -grow * 0.3, grow, grow).translated(0, shadow * (0.25 + 0.6 * k)),
                                     rad + grow, rad + grow);
        }
    }
    const bool darkFace = color_.lightnessF() < 0.45;
    if (thick > 0.0 && color_.alpha() > 0) { // a espessura: papelão do mesmo papel, num tom mais escuro
        QColor side = side_.isValid() ? side_ : color_.darker(darkFace ? 138 : 118);
        if (!side_.isValid())
            side.setAlpha(color_.alpha());
        painter->setBrush(side);
        painter->drawRoundedRect(body, rad, rad);
        painter->setPen(QPen(side.darker(114), 1.0)); // o corte do papelão, um fio mais escuro
        painter->setBrush(Qt::NoBrush);
        painter->drawRoundedRect(body.adjusted(0.5, 0.5, -0.5, -0.5), rad, rad);
        painter->setPen(Qt::NoPen);
    }
    const QRectF face = r.translated(0, press_ * thick); // a face afunda na espessura
    QPainterPath shape;
    shape.addRoundedRect(face, rad, rad);
    if (color_.alpha() > 0) {
        QLinearGradient light(face.topLeft(), face.bottomLeft());
        light.setColorAt(0, color_.lighter(darkFace ? 112 : 104));
        light.setColorAt(1, color_.darker(103));
        painter->fillPath(shape, light);
    }
    const QString kind = !texture_.isEmpty() ? texture_ : (textured_ ? QStringLiteral("papel") : QString());
    if (!kind.isEmpty() && color_.alpha() > 0) {
        const QImage tex = TextureItem::texture(kind, color_, kind == QLatin1String("papel") ? color_ : color2_, 1.0);
        painter->save();
        painter->setClipPath(shape);
        painter->fillRect(r, QBrush(tex));
        painter->restore();
    }
    if ((highlight_ || thick > 0.0) && color_.alpha() > 0) { // luz na borda de cima: a peça tem volume
        painter->save();
        painter->setClipPath(shape);
        painter->setPen(QPen(QColor(255, 255, 255, highlight_ ? (darkFace ? 90 : 170) : 110), 1.3));
        painter->setBrush(Qt::NoBrush);
        painter->drawRoundedRect(face.adjusted(0.7, 0.7, -0.7, -0.7).translated(0, 0.7), rad, rad);
        painter->restore();
    }
    if (edgeWidth_ > 0.0 && edge_.alpha() > 0) { // o fio do papel (ou a borda colorida de uma seleção)
        QColor rim = edge_;
        qreal rimW = std::min<qreal>(edgeWidth_, 2.0);
        if (rim.lightnessF() < 0.3 && rim.hsvSaturationF() < 0.5) { // o antigo contorno de tinta: vira o fio do papel
            rim = color_.darker(darkFace ? 125 : 130);
            rim.setAlpha(std::min(color_.alpha(), 210));
            rimW = 1.0;
        } else if (rim.hsvSaturationF() < 0.45) { // um fio neutro (bege, marrom): fino
            rimW = std::min<qreal>(edgeWidth_, 1.2);
        }
        painter->setPen(QPen(rim, rimW));
        painter->setBrush(Qt::NoBrush);
        painter->drawRoundedRect(face.adjusted(rimW / 2, rimW / 2, -rimW / 2, -rimW / 2), rad, rad);
    }
}

// ------------------------------------------------------------------ PaperNotebook
PaperNotebook::PaperNotebook(QQuickItem* parent) : DensePaintedItem(parent)
{
    setAntialiasing(true);
}

void PaperNotebook::setColor(const QColor& c)
{
    if (c == color_)
        return;
    color_ = c;
    emit styleChanged();
    update();
}

void PaperNotebook::setMetal(const QString& m)
{
    if (m == metal_)
        return;
    metal_ = m;
    emit styleChanged();
    update();
}

void PaperNotebook::setRingPitch(qreal p)
{
    p = std::max<qreal>(10.0, p);
    if (qFuzzyCompare(p, pitch_))
        return;
    pitch_ = p;
    emit styleChanged();
    update();
}

void PaperNotebook::setRingRise(qreal r)
{
    r = std::max<qreal>(4.0, r);
    if (qFuzzyCompare(r, rise_))
        return;
    rise_ = r;
    emit styleChanged();
    update();
}

void PaperNotebook::setRadius(qreal r)
{
    if (qFuzzyCompare(r + 1, radius_ + 1))
        return;
    radius_ = r;
    emit styleChanged();
    update();
}

void PaperNotebook::setPages(int n)
{
    n = std::clamp(n, 0, 4);
    if (n == pages_)
        return;
    pages_ = n;
    emit styleChanged();
    update();
}

QRectF PaperNotebook::pageRect() const
{
    return QRectF(3.0, rise_, width() - 6.0, height() - rise_ - pages_ * 2.5 - 6.0);
}

void PaperNotebook::paint(QPainter* painter)
{
    const QRectF page = pageRect();
    if (page.width() < 20 || page.height() < 20)
        return;
    painter->setRenderHint(QPainter::Antialiasing, true);
    const qreal rad = std::min(radius_, page.height() / 4);
    painter->setPen(Qt::NoPen);
    // a sombra do caderno na mesa (macia) e as folhas de baixo aparecendo (a grossura do caderno)
    const QRectF stack = page.adjusted(0, 0, 0, pages_ * 2.5);
    for (int i = 0; i < 5; ++i) {
        const qreal k = qreal(i + 1) / 5, grow = 4.0 * k;
        painter->setBrush(QColor(78, 50, 22, int(26 * (1.15 - k))));
        painter->drawRoundedRect(stack.adjusted(-grow * 0.6, 0, grow * 0.6, grow).translated(0, 2.0 + 2.5 * k), rad + grow, rad + grow);
    }
    for (int k = pages_; k >= 1; --k) {
        const QRectF under = page.translated(0, k * 2.5).adjusted(k * 1.4, 0, -k * 1.4, 0);
        painter->setBrush(color_.darker(103 + 3 * k));
        painter->setPen(QPen(color_.darker(128), 1.0));
        painter->drawRoundedRect(under.adjusted(0.5, 0.5, -0.5, -0.5), rad, rad);
    }
    // a folha de cima: papel creme com fibras, luz em cima e o fio do papel
    QPainterPath face;
    face.addRoundedRect(page, rad, rad);
    painter->fillPath(face, color_);
    painter->save();
    painter->setClipPath(face);
    painter->fillRect(page, QBrush(TextureItem::texture(QStringLiteral("papel"), color_, color_, 1.0)));
    painter->setPen(QPen(QColor(255, 255, 255, 160), 1.3));
    painter->setBrush(Qt::NoBrush); // (só a luz da borda: o pincel das folhas de baixo ainda estava valendo)
    painter->drawRoundedRect(page.adjusted(0.7, 1.4, -0.7, -0.7), rad, rad);
    painter->restore();
    painter->setPen(QPen(color_.darker(126), 1.0));
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(page.adjusted(0.5, 0.5, -0.5, -0.5), rad, rad);

    // a espiral: furos na folha e duas voltas de arame por furo, passando por cima da borda (pintadas como metal)
    const bool copper = metal_ == QLatin1String("cobre");
    const QColor dark = copper ? QColor(0x7A, 0x4E, 0x2A) : QColor(0x5C, 0x58, 0x53);
    const QColor mid = copper ? QColor(0xB9, 0x7E, 0x48) : QColor(0x9D, 0x97, 0x8F);
    const QColor light = copper ? QColor(0xF4, 0xD1, 0xA4) : QColor(0xEE, 0xEA, 0xE3);
    const qreal holeY = page.top() + std::min<qreal>(9.0, rise_ * 0.8);
    const qreal top = page.top() - rise_ + 2.0;
    const int rings = std::max(0, int((page.width() - 28) / pitch_));
    const qreal x0 = page.left() + (page.width() - (rings - 1) * pitch_) / 2;
    for (int i = 0; i < rings; ++i) {
        const qreal x = x0 + i * pitch_;
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(70, 48, 26, 170)); // o furo
        painter->drawEllipse(QRectF(x - 5.0, holeY - 2.8, 10.0, 5.6));
        painter->setBrush(QColor(255, 255, 255, 120)); // a beira de baixo do furo, na luz
        painter->drawEllipse(QRectF(x - 4.2, holeY + 0.8, 8.4, 2.0));
        for (const qreal dx : {-2.8, 2.8}) {
            const qreal lx = x + dx;
            QPainterPath loop; // sai de trás da folha (borda de cima), sobe e entra no furo
            loop.moveTo(lx - 2.4, page.top() + 0.8);
            loop.cubicTo(lx - 3.0, top, lx + 2.0, top, lx + 1.2, holeY);
            painter->setBrush(Qt::NoBrush);
            painter->setPen(QPen(dark, 3.1, Qt::SolidLine, Qt::RoundCap));
            painter->drawPath(loop);
            painter->setPen(QPen(mid, 2.0, Qt::SolidLine, Qt::RoundCap));
            painter->drawPath(loop);
            painter->setPen(QPen(light, 0.9, Qt::SolidLine, Qt::RoundCap)); // o brilho do arame
            painter->drawPath(loop.translated(-0.6, 0));
        }
    }
}

// ------------------------------------------------------------------ PaperShadow
PaperShadow::PaperShadow(QQuickItem* parent) : DensePaintedItem(parent) {}

void PaperShadow::setRadius(qreal r)
{
    if (qFuzzyCompare(r + 1, radius_ + 1))
        return;
    radius_ = r;
    emit styleChanged();
    update();
}

void PaperShadow::setSpread(qreal s)
{
    s = std::max<qreal>(1.0, s);
    if (qFuzzyCompare(s + 1, spread_ + 1))
        return;
    spread_ = s;
    emit styleChanged();
    update();
}

void PaperShadow::setColor(const QColor& c)
{
    if (c == color_)
        return;
    color_ = c;
    emit styleChanged();
    update();
}

void PaperShadow::paint(QPainter* painter)
{
    const qreal w = width(), h = height();
    if (w < 2 * spread_ + 2 || h < 2 * spread_ + 2)
        return;
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    // esfumado sem desfoque: camadas concêntricas, cada uma um pouco mais escura (somam como uma sombra macia)
    constexpr int kSteps = 10;
    for (int i = 0; i < kSteps; ++i) {
        const qreal inset = spread_ * (1.0 - qreal(i + 1) / kSteps);
        QColor c = color_;
        c.setAlphaF(color_.alphaF() / kSteps * 1.6);
        painter->setBrush(c);
        const QRectF r = QRectF(0, 0, w, h).adjusted(inset, inset, -inset, -inset);
        const qreal rr = radius_ + inset * 0.6;
        painter->drawRoundedRect(r, std::min(rr, r.height() / 2), std::min(rr, r.height() / 2));
    }
}

// ------------------------------------------------------------------ TextureItem
TextureItem::TextureItem(QQuickItem* parent) : DensePaintedItem(parent)
{
    setOpaquePainting(true);
}

void TextureItem::setKind(const QString& k)
{
    if (k == kind_)
        return;
    kind_ = k;
    emit styleChanged();
    update();
}

void TextureItem::setColor(const QColor& c)
{
    if (c == color_)
        return;
    color_ = c;
    emit styleChanged();
    update();
}

void TextureItem::setColor2(const QColor& c)
{
    if (c == color2_)
        return;
    color2_ = c;
    emit styleChanged();
    update();
}

void TextureItem::setStrength(qreal s)
{
    if (qFuzzyCompare(s, strength_))
        return;
    strength_ = s;
    emit styleChanged();
    update();
}

QImage TextureItem::texture(const QString& kind, const QColor& color, const QColor& color2, qreal strength)
{
    return brand::sharedTexture(kind, color, color2, strength);
}

void TextureItem::paint(QPainter* painter)
{
    painter->fillRect(boundingRect(), QBrush(texture(kind_, color_, color2_, strength_)));
}

// ------------------------------------------------------------------ Atelier
// pass < 0: o traço limpo, sem tremor (a interface de papel de dez/2026: ícones recortados, não rabiscados)
Atelier::Atelier(QObject* parent) : QObject(parent) { onLanguageChange(this, &Atelier::languageChanged); }
int Atelier::language() const { return LanguageNotifier::instance()->revision(); }
QString Atelier::number(double value, int decimals) const { return localNumber(value, decimals); }
QString Atelier::icon(const QString& name, int pass) { return pass < 0 ? icons::outline(name) : sketch(name, icons::outline(name), pass); }
QString Atelier::iconFill(const QString& name) { return icons::solid(name); }
QString Atelier::iconLabel(const QString& name) const { return icons::spokenName(name); }

QString Atelier::sketch(const QString& key, const QString& path, int pass)
{
    if (path.isEmpty())
        return path;
    const QString cacheKey = key + u'#' + QString::number(pass) + u'#' + path;
    const auto it = cache_.constFind(cacheKey);
    if (it != cache_.constEnd())
        return *it;
    const quint32 seed = brand::stableSeed(key) + quint32(pass) * 7919u;
    const QString out = brand::sketchPathData(path, seed, pass == 0 ? 0.32 : 0.55, 2.0);
    cache_.insert(cacheKey, out);
    return out;
}

} // namespace flippad
