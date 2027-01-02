#include "brushes/ColorLibrary.h"

#include <algorithm>
#include <cmath>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include "domain/Language.h"
#include "domain/MathConstants.h"

namespace flippad {

namespace {
QColor normalized(const QColor& c)
{
    return QColor::fromRgba(c.rgba());
}
} // namespace

// idiomas: textos desta tabela
QList<ColorPalette> ColorLibrary::factoryPalettes()
{
    const auto list = [](std::initializer_list<const char*> hex) {
        QList<QColor> out;
        for (const char* h : hex)
            out << QColor(QString::fromLatin1(h));
        return out;
    };
    return {
        ColorPalette{QStringLiteral("FlipPad"), list({"#1B1B1B", "#6B6B6B", "#BDBDBD", "#FFFFFF", "#E8453C", "#FFC107", "#8BC34A",
                                                      "#26C281", "#B66DFF", "#3F8CFF", "#35D0F5", "#1F63FF", "#FF69B4", "#FF8FD0",
                                                      "#A55EEA", "#7B8CFF", "#B5774E", "#8A5A3C", "#4B4B4B", "#CFCFCF"})},
        ColorPalette{QStringLiteral("Céu e terra"), list({"#0B1D3A", "#1E4A7A", "#4F8FC0", "#A7D3F2", "#F2E6C9", "#D9A066", "#8C5A2B",
                                                          "#4E6B2F", "#87A84A", "#C9D98A"})},
    };
}
// idiomas: fim

ColorLibrary::ColorLibrary()
    : palettes_(factoryPalettes())
{
}

bool ColorLibrary::pushRecent(const QColor& color)
{
    if (!color.isValid())
        return false;
    const QColor c = normalized(color);
    if (!recent_.isEmpty() && recent_.first() == c)
        return false;
    recent_.removeAll(c);
    recent_.prepend(c);
    while (recent_.size() > kMaxRecent)
        recent_.removeLast();
    return true;
}

int ColorLibrary::addPalette(const QString& name)
{
    if (palettes_.size() >= kMaxPalettes)
        return -1;
    const QString clean = name.trimmed().isEmpty() ? say("Paleta %1").arg(palettes_.size() + 1) : name.trimmed().left(40);
    palettes_ << ColorPalette{clean, {}};
    return int(palettes_.size()) - 1;
}

bool ColorLibrary::removePalette(int index)
{
    if (index < 0 || index >= palettes_.size())
        return false;
    palettes_.removeAt(index);
    return true;
}

bool ColorLibrary::renamePalette(int index, const QString& name)
{
    if (index < 0 || index >= palettes_.size() || name.trimmed().isEmpty())
        return false;
    palettes_[index].name = name.trimmed().left(40);
    return true;
}

bool ColorLibrary::addColor(int palette, const QColor& color)
{
    if (palette < 0 || palette >= palettes_.size() || !color.isValid() || palettes_[palette].colors.size() >= kMaxPaletteColors)
        return false;
    if (palettes_[palette].colors.contains(normalized(color)))
        return false; // a mesma cor duas vezes na paleta só ocupa espaço
    palettes_[palette].colors << normalized(color);
    return true;
}

bool ColorLibrary::removeColor(int palette, int colorIndex)
{
    if (palette < 0 || palette >= palettes_.size() || colorIndex < 0 || colorIndex >= palettes_[palette].colors.size())
        return false;
    palettes_[palette].colors.removeAt(colorIndex);
    return true;
}

QByteArray ColorLibrary::serialize() const
{
    QJsonObject root;
    root["format"] = QStringLiteral("flippad-colors");
    root["version"] = 1;
    QJsonArray recent;
    for (const QColor& c : recent_)
        recent.append(c.name(QColor::HexArgb));
    root["recent"] = recent;
    QJsonArray palettes;
    for (const ColorPalette& p : palettes_) {
        QJsonArray colors;
        for (const QColor& c : p.colors)
            colors.append(c.name(QColor::HexArgb));
        palettes.append(QJsonObject{{"name", p.name}, {"colors", colors}});
    }
    root["palettes"] = palettes;
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

bool ColorLibrary::load(const QByteArray& data, QString* error)
{
    const auto fail = [error](const QString& why) {
        if (error)
            *error = why;
        return false;
    };
    if (data.size() > 1024 * 1024)
        return fail(say("arquivo de cores grande demais"));
    const QJsonDocument doc = QJsonDocument::fromJson(data);
    const QJsonObject root = doc.object();
    if (!doc.isObject() || root.value(QLatin1String("format")).toString() != QLatin1String("flippad-colors"))
        return fail(say("não é um arquivo de cores do FlipPad"));
    if (root.value(QLatin1String("version")).toInt() != 1)
        return fail(say("versão de cores desconhecida"));
    QList<QColor> recent;
    for (const QJsonValue& v : root.value(QLatin1String("recent")).toArray()) {
        const QColor c(v.toString());
        if (c.isValid() && recent.size() < kMaxRecent && !recent.contains(normalized(c)))
            recent << normalized(c);
    }
    QList<ColorPalette> palettes;
    for (const QJsonValue& v : root.value(QLatin1String("palettes")).toArray()) {
        if (palettes.size() >= kMaxPalettes)
            break;
        const QJsonObject o = v.toObject();
        ColorPalette p{o.value(QLatin1String("name")).toString().trimmed().left(40), {}};
        if (p.name.isEmpty())
            p.name = say("Paleta %1").arg(palettes.size() + 1);
        for (const QJsonValue& cv : o.value(QLatin1String("colors")).toArray()) {
            const QColor c(cv.toString());
            if (c.isValid() && p.colors.size() < kMaxPaletteColors)
                p.colors << normalized(c);
        }
        palettes << p;
    }
    recent_ = recent;
    palettes_ = palettes;
    return true;
}

// ---------------------------------------------------------------------------------------------------- disco cromático
namespace colorwheel {

Geometry geometry(double size)
{
    Geometry g;
    g.center = QPointF(size / 2, size / 2);
    g.outer = size / 2 - 1;
    g.inner = g.outer * 0.80;
    const double half = g.inner * 0.68; // o quadrado cabe dentro do anel com folga
    g.square = QRectF(g.center.x() - half, g.center.y() - half, 2 * half, 2 * half);
    return g;
}

Hit hitTest(const Geometry& g, QPointF p)
{
    const double d = std::hypot(p.x() - g.center.x(), p.y() - g.center.y());
    if (d >= g.inner - 2 && d <= g.outer + 4)
        return Hit::Ring;
    if (g.square.adjusted(-6, -6, 6, 6).contains(p))
        return Hit::Square;
    return Hit::None;
}

double hueAt(const Geometry& g, QPointF p)
{
    // 0 no topo, crescendo no sentido horário (a tela tem y para baixo)
    double a = std::atan2(p.x() - g.center.x(), -(p.y() - g.center.y())) / (2 * flippad::kPi);
    if (a < 0)
        a += 1.0;
    return std::clamp(a, 0.0, 1.0);
}

QPointF saturationValueAt(const Geometry& g, QPointF p)
{
    const double s = (p.x() - g.square.left()) / g.square.width();
    const double v = 1.0 - (p.y() - g.square.top()) / g.square.height();
    return QPointF(std::clamp(s, 0.0, 1.0), std::clamp(v, 0.0, 1.0));
}

QPointF hueHandle(const Geometry& g, double hue)
{
    const double r = (g.outer + g.inner) / 2, a = hue * 2 * flippad::kPi;
    return QPointF(g.center.x() + r * std::sin(a), g.center.y() - r * std::cos(a));
}

QPointF saturationValueHandle(const Geometry& g, double saturation, double value)
{
    return QPointF(g.square.left() + std::clamp(saturation, 0.0, 1.0) * g.square.width(),
                   g.square.top() + (1.0 - std::clamp(value, 0.0, 1.0)) * g.square.height());
}

} // namespace colorwheel

} // namespace flippad
