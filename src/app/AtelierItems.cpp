#include "app/AtelierItems.h"
#include "app/IconTable.h"

#include <QFileInfo>
#include <QPainter>

#include <algorithm>
#include <cmath>

#include "brand/Textures.h"

namespace flippad {

// ------------------------------------------------------------------ ArtItem
ArtItem::ArtItem(QQuickItem* parent) : QQuickPaintedItem(parent)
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
PaperCard::PaperCard(QQuickItem* parent) : QQuickPaintedItem(parent)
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

void PaperCard::paint(QPainter* painter)
{
    const qreal w = width(), h = height();
    if (w < 4 || h < 4)
        return;
    painter->setRenderHint(QPainter::Antialiasing, true);
    const qreal margin = std::max(edgeWidth_ / 2.0 + wobble_, 0.5) + 0.5;
    const qreal shadow = std::min(shadow_, h / 6.0);
    const QRectF r(margin, margin, w - 2 * margin, h - 2 * margin - shadow);
    if (r.width() <= 2 || r.height() <= 2)
        return;
    const quint32 seed = brand::stableSeed(seedKey_.isEmpty() ? QStringLiteral("%1x%2").arg(int(w)).arg(int(h)) : seedKey_);
    const QPainterPath shape = brand::handDrawnRoundedRect(r, radius_, wobble_, seed);
    if (shadow > 0.0)
        painter->fillPath(shape.translated(0, shadow), QColor(56, 38, 14, 40));
    painter->fillPath(shape, color_);
    const QString kind = !texture_.isEmpty() ? texture_ : (textured_ ? QStringLiteral("papel") : QString());
    if (!kind.isEmpty() && color_.alpha() > 0) {
        const QImage tex = TextureItem::texture(kind, color_, kind == QLatin1String("papel") ? color_ : color2_, 1.0);
        painter->save();
        painter->setClipPath(shape);
        painter->fillRect(r, QBrush(tex));
        painter->restore();
    }
    if (edgeWidth_ > 0.0 && edge_.alpha() > 0) {
        painter->setPen(QPen(edge_, edgeWidth_, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(shape);
    }
}

// ------------------------------------------------------------------ TextureItem
TextureItem::TextureItem(QQuickItem* parent) : QQuickPaintedItem(parent)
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
QString Atelier::icon(const QString& name, int pass) { return sketch(name, icons::outline(name), pass); }
QString Atelier::iconFill(const QString& name) { return sketch(name, icons::solid(name), 0); }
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
