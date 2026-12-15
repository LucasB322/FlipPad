#include "brand/SvgArt.h"

#include <QFile>
#include <QHash>
#include <QMutex>
#include <QPainter>
#include <QPolygonF>
#include <QXmlStreamReader>

#include <algorithm>
#include <cmath>
#include <optional>

#include "domain/MathConstants.h"

namespace flippad::brand {

namespace {

// ------------------------------------------------------------------ números e listas
bool isSeparator(QChar c) { return c.isSpace() || c == u','; }

void skipSeparators(const QString& s, int& i)
{
    while (i < s.size() && isSeparator(s.at(i)))
        ++i;
}

// Lê um número SVG ("-1.5e2", ".5", "1.5.5" = 1.5 e .5). Devolve false se não há número em `i`.
bool readNumber(const QString& s, int& i, double& out)
{
    skipSeparators(s, i);
    const int start = i;
    if (i < s.size() && (s.at(i) == u'+' || s.at(i) == u'-'))
        ++i;
    bool digits = false;
    while (i < s.size() && s.at(i).isDigit()) {
        ++i;
        digits = true;
    }
    if (i < s.size() && s.at(i) == u'.') {
        ++i;
        while (i < s.size() && s.at(i).isDigit()) {
            ++i;
            digits = true;
        }
    }
    if (!digits) {
        i = start;
        return false;
    }
    if (i < s.size() && (s.at(i) == u'e' || s.at(i) == u'E')) {
        int j = i + 1;
        if (j < s.size() && (s.at(j) == u'+' || s.at(j) == u'-'))
            ++j;
        if (j < s.size() && s.at(j).isDigit()) {
            while (j < s.size() && s.at(j).isDigit())
                ++j;
            i = j;
        }
    }
    bool ok = false;
    out = QStringView(s).mid(start, i - start).toDouble(&ok);
    return ok;
}

// Bandeiras dos arcos: um único caractere 0 ou 1 (podem vir colados: "a1 1 0 011 1").
bool readFlag(const QString& s, int& i, bool& out)
{
    skipSeparators(s, i);
    if (i < s.size() && (s.at(i) == u'0' || s.at(i) == u'1')) {
        out = s.at(i) == u'1';
        ++i;
        return true;
    }
    return false;
}

QVector<double> numberList(const QString& s)
{
    QVector<double> out;
    int i = 0;
    double v = 0;
    while (readNumber(s, i, v))
        out.push_back(v);
    return out;
}

// Arco elíptico SVG -> curvas cúbicas (notas de implementação do SVG, F.6.5), em pedaços de até 90°.
void arcTo(QPainterPath& path, QPointF p1, double rx, double ry, double angleDeg, bool largeArc, bool sweep, QPointF p2)
{
    if (p1 == p2)
        return;
    rx = std::abs(rx);
    ry = std::abs(ry);
    if (rx < 1e-9 || ry < 1e-9) {
        path.lineTo(p2);
        return;
    }
    const double phi = angleDeg * kPi / 180.0;
    const double cosPhi = std::cos(phi);
    const double sinPhi = std::sin(phi);
    const double dx2 = (p1.x() - p2.x()) / 2.0;
    const double dy2 = (p1.y() - p2.y()) / 2.0;
    const double x1p = cosPhi * dx2 + sinPhi * dy2;
    const double y1p = -sinPhi * dx2 + cosPhi * dy2;
    const double lambda = (x1p * x1p) / (rx * rx) + (y1p * y1p) / (ry * ry);
    if (lambda > 1.0) {
        rx *= std::sqrt(lambda);
        ry *= std::sqrt(lambda);
    }
    const double num = rx * rx * ry * ry - rx * rx * y1p * y1p - ry * ry * x1p * x1p;
    const double den = rx * rx * y1p * y1p + ry * ry * x1p * x1p;
    double coef = den > 0 ? std::sqrt(std::max(0.0, num / den)) : 0.0;
    if (largeArc == sweep)
        coef = -coef;
    const double cxp = coef * rx * y1p / ry;
    const double cyp = -coef * ry * x1p / rx;
    const double cx = cosPhi * cxp - sinPhi * cyp + (p1.x() + p2.x()) / 2.0;
    const double cy = sinPhi * cxp + cosPhi * cyp + (p1.y() + p2.y()) / 2.0;
    const auto angle = [](double ux, double uy, double vx, double vy) {
        return std::atan2(ux * vy - uy * vx, ux * vx + uy * vy);
    };
    const double ux = (x1p - cxp) / rx;
    const double uy = (y1p - cyp) / ry;
    const double vx = (-x1p - cxp) / rx;
    const double vy = (-y1p - cyp) / ry;
    const double theta1 = angle(1, 0, ux, uy);
    double delta = angle(ux, uy, vx, vy);
    if (!sweep && delta > 0)
        delta -= 2 * kPi;
    else if (sweep && delta < 0)
        delta += 2 * kPi;
    const int segments = std::max(1, int(std::ceil(std::abs(delta) / (kPi / 2) - 1e-9)));
    const double step = delta / segments;
    const auto map = [&](double u, double v) {
        return QPointF(cx + rx * cosPhi * u - ry * sinPhi * v, cy + rx * sinPhi * u + ry * cosPhi * v);
    };
    double a = theta1;
    for (int k = 0; k < segments; ++k) {
        const double b = a + step;
        const double t = 4.0 / 3.0 * std::tan((b - a) / 4.0);
        const double ca = std::cos(a), sa = std::sin(a), cb = std::cos(b), sb = std::sin(b);
        const QPointF c1 = map(ca - t * sa, sa + t * ca);
        const QPointF c2 = map(cb + t * sb, sb - t * cb);
        const QPointF end = k == segments - 1 ? p2 : map(cb, sb);
        path.cubicTo(c1, c2, end);
        a = b;
    }
}

// ------------------------------------------------------------------ estilo
struct Style {
    QColor fill = Qt::black; // padrão do SVG: preenchimento preto, sem contorno
    QColor stroke = Qt::transparent;
    double strokeWidth = 1.0;
    Qt::PenCapStyle cap = Qt::FlatCap;
    Qt::PenJoinStyle join = Qt::MiterJoin;
    double opacity = 1.0;
    double fillOpacity = 1.0;
    double strokeOpacity = 1.0;
    QTransform transform;
    QString group;
};

QHash<QString, QString> styleMap(const QXmlStreamAttributes& attrs)
{
    QHash<QString, QString> map;
    static const char* const kNames[] = {"fill", "stroke", "stroke-width", "stroke-linecap", "stroke-linejoin", "opacity",
                                         "fill-opacity", "stroke-opacity"};
    for (const char* name : kNames) {
        const QString key = QString::fromLatin1(name);
        if (attrs.hasAttribute(key))
            map.insert(key, attrs.value(key).toString().trimmed());
    }
    // style="..." vale mais que os atributos de apresentação (regra do CSS)
    const QString style = attrs.value(QStringLiteral("style")).toString();
    for (const QString& decl : style.split(u';', Qt::SkipEmptyParts)) {
        const int colon = decl.indexOf(u':');
        if (colon > 0)
            map.insert(decl.left(colon).trimmed(), decl.mid(colon + 1).trimmed());
    }
    return map;
}

double clamp01(double v) { return std::clamp(v, 0.0, 1.0); }

} // namespace

// ------------------------------------------------------------------ cores, transformações e caminhos
QColor SvgArt::parseColor(const QString& text, bool* ok)
{
    const QString t = text.trimmed();
    if (ok)
        *ok = true;
    if (t.isEmpty() || t == QLatin1String("none") || t == QLatin1String("transparent"))
        return Qt::transparent;
    if (t.startsWith(QLatin1String("rgb("), Qt::CaseInsensitive) && t.endsWith(u')')) {
        const QStringList parts = t.mid(4, t.size() - 5).split(u',');
        if (parts.size() == 3) {
            int rgb[3] = {0, 0, 0};
            for (int k = 0; k < 3; ++k) {
                QString p = parts.at(k).trimmed();
                const bool percent = p.endsWith(u'%');
                if (percent)
                    p.chop(1);
                const double v = p.toDouble();
                rgb[k] = std::clamp(int(std::lround(percent ? v * 2.55 : v)), 0, 255);
            }
            return QColor(rgb[0], rgb[1], rgb[2]);
        }
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 4, 0)
    QColor c = QColor::fromString(t);
#else
    QColor c(t); // Qt 6.2 (Ubuntu 22.04, onde o AppImage é gerado) ainda não tem fromString
#endif
    if (!c.isValid()) {
        if (ok)
            *ok = false;
        return Qt::transparent;
    }
    return c;
}

QTransform SvgArt::parseTransform(const QString& text, bool* ok)
{
    QTransform result;
    bool good = true;
    int i = 0;
    const QString s = text;
    while (i < s.size()) {
        skipSeparators(s, i);
        const int nameStart = i;
        while (i < s.size() && s.at(i).isLetter())
            ++i;
        const QString name = s.mid(nameStart, i - nameStart);
        if (name.isEmpty())
            break;
        skipSeparators(s, i);
        if (i >= s.size() || s.at(i) != u'(') {
            good = false;
            break;
        }
        const int close = s.indexOf(u')', i);
        if (close < 0) {
            good = false;
            break;
        }
        const QVector<double> v = numberList(s.mid(i + 1, close - i - 1));
        i = close + 1;
        QTransform t;
        if (name == QLatin1String("matrix") && v.size() == 6)
            t = QTransform(v[0], v[1], v[2], v[3], v[4], v[5]);
        else if (name == QLatin1String("translate") && !v.isEmpty())
            t.translate(v[0], v.size() > 1 ? v[1] : 0.0);
        else if (name == QLatin1String("scale") && !v.isEmpty())
            t.scale(v[0], v.size() > 1 ? v[1] : v[0]);
        else if (name == QLatin1String("rotate") && !v.isEmpty()) {
            if (v.size() == 3) {
                t.translate(v[1], v[2]);
                t.rotate(v[0]);
                t.translate(-v[1], -v[2]);
            } else {
                t.rotate(v[0]);
            }
        } else if (name == QLatin1String("skewX") && v.size() == 1)
            t.shear(std::tan(v[0] * kPi / 180.0), 0);
        else if (name == QLatin1String("skewY") && v.size() == 1)
            t.shear(0, std::tan(v[0] * kPi / 180.0));
        else
            good = false;
        // a lista do SVG se aplica da direita para a esquerda: a primeira transformação é a mais externa
        result = t * result;
    }
    if (ok)
        *ok = good;
    return result;
}

QPainterPath SvgArt::parsePathData(const QString& d, bool* ok)
{
    QPainterPath path;
    bool good = true;
    QPointF current;
    QPointF subpathStart;
    QPointF lastControl; // para S/s e T/t
    QChar lastCommand;
    QChar command;
    int i = 0;
    const auto point = [&](bool relative, double x, double y) { return relative ? current + QPointF(x, y) : QPointF(x, y); };
    while (true) {
        skipSeparators(d, i);
        if (i >= d.size())
            break;
        const QChar c = d.at(i);
        if (c.isLetter()) {
            command = c;
            ++i;
        } else if (command.isNull()) {
            good = false;
            break;
        }
        const bool rel = command.isLower();
        const QChar up = command.toUpper();
        if (up == u'Z') {
            path.closeSubpath();
            current = subpathStart;
            lastCommand = command;
            command = QChar(); // Z não se repete sem letra
            continue;
        }
        double v[7] = {};
        const int need = up == u'M' || up == u'L' || up == u'T' ? 2 : up == u'H' || up == u'V' ? 1 : up == u'C' ? 6
                       : up == u'S' || up == u'Q' ? 4 : up == u'A' ? 7 : -1;
        if (need < 0) {
            good = false;
            break;
        }
        bool read = true;
        if (up == u'A') {
            bool large = false, sweep = false;
            read = readNumber(d, i, v[0]) && readNumber(d, i, v[1]) && readNumber(d, i, v[2]) && readFlag(d, i, large)
                && readFlag(d, i, sweep) && readNumber(d, i, v[5]) && readNumber(d, i, v[6]);
            v[3] = large ? 1 : 0;
            v[4] = sweep ? 1 : 0;
        } else {
            for (int k = 0; k < need && read; ++k)
                read = readNumber(d, i, v[k]);
        }
        if (!read) {
            good = false;
            break;
        }
        if (up == u'M') {
            current = point(rel, v[0], v[1]);
            subpathStart = current;
            path.moveTo(current);
            command = rel ? QChar(u'l') : QChar(u'L'); // pares seguintes são "lineto"
        } else if (up == u'L') {
            current = point(rel, v[0], v[1]);
            path.lineTo(current);
        } else if (up == u'H') {
            current = QPointF(rel ? current.x() + v[0] : v[0], current.y());
            path.lineTo(current);
        } else if (up == u'V') {
            current = QPointF(current.x(), rel ? current.y() + v[0] : v[0]);
            path.lineTo(current);
        } else if (up == u'C') {
            const QPointF c1 = point(rel, v[0], v[1]);
            const QPointF c2 = point(rel, v[2], v[3]);
            const QPointF end = point(rel, v[4], v[5]);
            path.cubicTo(c1, c2, end);
            lastControl = c2;
            current = end;
        } else if (up == u'S') {
            const QChar lu = lastCommand.toUpper();
            const QPointF c1 = (lu == u'C' || lu == u'S') ? current * 2 - lastControl : current;
            const QPointF c2 = point(rel, v[0], v[1]);
            const QPointF end = point(rel, v[2], v[3]);
            path.cubicTo(c1, c2, end);
            lastControl = c2;
            current = end;
        } else if (up == u'Q') {
            const QPointF c = point(rel, v[0], v[1]);
            const QPointF end = point(rel, v[2], v[3]);
            path.quadTo(c, end);
            lastControl = c;
            current = end;
        } else if (up == u'T') {
            const QChar lu = lastCommand.toUpper();
            const QPointF c = (lu == u'Q' || lu == u'T') ? current * 2 - lastControl : current;
            const QPointF end = point(rel, v[0], v[1]);
            path.quadTo(c, end);
            lastControl = c;
            current = end;
        } else if (up == u'A') {
            const QPointF end = point(rel, v[5], v[6]);
            arcTo(path, current, v[0], v[1], v[2], v[3] != 0, v[4] != 0, end);
            current = end;
        }
        lastCommand = up == u'M' ? (rel ? QChar(u'm') : QChar(u'M')) : command;
    }
    if (ok)
        *ok = good;
    return path;
}

namespace {

QVector<QPainterPath> splitSubpaths(const QPainterPath& path)
{
    QVector<QPainterPath> out;
    QPainterPath cur;
    for (int k = 0; k < path.elementCount(); ++k) {
        const QPainterPath::Element e = path.elementAt(k);
        if (e.isMoveTo()) {
            if (!cur.isEmpty())
                out.push_back(cur);
            cur = QPainterPath();
            cur.moveTo(e.x, e.y);
        } else if (e.isLineTo()) {
            cur.lineTo(e.x, e.y);
        } else if (e.isCurveTo() && k + 2 < path.elementCount()) {
            const QPainterPath::Element c2 = path.elementAt(k + 1);
            const QPainterPath::Element end = path.elementAt(k + 2);
            cur.cubicTo(QPointF(e.x, e.y), QPointF(c2.x, c2.y), QPointF(end.x, end.y));
            k += 2;
        }
    }
    if (!cur.isEmpty())
        out.push_back(cur);
    return out;
}

std::optional<QPainterPath> shapePath(const QStringView name, const QXmlStreamAttributes& a, bool* ok)
{
    const auto num = [&](const char* key, double fallback = 0.0) {
        const QString v = a.value(QString::fromLatin1(key)).toString();
        bool good = false;
        const double d = v.toDouble(&good);
        return good ? d : fallback;
    };
    QPainterPath p;
    *ok = true;
    if (name == u"path") {
        p = SvgArt::parsePathData(a.value(QStringLiteral("d")).toString(), ok);
    } else if (name == u"rect") {
        const double w = num("width"), h = num("height");
        double rx = num("rx", -1), ry = num("ry", -1);
        if (rx < 0)
            rx = ry < 0 ? 0 : ry;
        if (ry < 0)
            ry = rx;
        if (w <= 0 || h <= 0)
            return std::nullopt;
        p.addRoundedRect(QRectF(num("x"), num("y"), w, h), std::min(rx, w / 2), std::min(ry, h / 2));
    } else if (name == u"circle") {
        const double r = num("r");
        if (r <= 0)
            return std::nullopt;
        p.addEllipse(QPointF(num("cx"), num("cy")), r, r);
    } else if (name == u"ellipse") {
        const double rx = num("rx"), ry = num("ry");
        if (rx <= 0 || ry <= 0)
            return std::nullopt;
        p.addEllipse(QPointF(num("cx"), num("cy")), rx, ry);
    } else if (name == u"line") {
        p.moveTo(num("x1"), num("y1"));
        p.lineTo(num("x2"), num("y2"));
    } else if (name == u"polyline" || name == u"polygon") {
        const QVector<double> v = numberList(a.value(QStringLiteral("points")).toString());
        for (int k = 0; k + 1 < v.size(); k += 2) {
            if (k == 0)
                p.moveTo(v[k], v[k + 1]);
            else
                p.lineTo(v[k], v[k + 1]);
        }
        if (name == u"polygon")
            p.closeSubpath();
    } else {
        return std::nullopt;
    }
    return p;
}

Style applyStyle(Style s, const QXmlStreamAttributes& attrs, QStringList& warnings)
{
    const QHash<QString, QString> m = styleMap(attrs);
    const auto color = [&](const QString& key, QColor& target) {
        if (!m.contains(key))
            return;
        const QString v = m.value(key);
        if (v.startsWith(QLatin1String("url("))) {
            warnings << QStringLiteral("%1 usa um gradiente ou padrão (%2): não suportado, ficou sem cor").arg(key, v);
            target = Qt::transparent;
            return;
        }
        if (v == QLatin1String("inherit"))
            return;
        bool ok = true;
        target = SvgArt::parseColor(v, &ok);
        if (!ok)
            warnings << QStringLiteral("cor inválida em %1: %2").arg(key, v);
    };
    color(QStringLiteral("fill"), s.fill);
    color(QStringLiteral("stroke"), s.stroke);
    if (m.contains(QStringLiteral("stroke-width"))) {
        QString w = m.value(QStringLiteral("stroke-width"));
        if (w.endsWith(QLatin1String("px")))
            w.chop(2);
        s.strokeWidth = std::max(0.0, w.toDouble());
    }
    const QString cap = m.value(QStringLiteral("stroke-linecap"));
    if (cap == QLatin1String("round"))
        s.cap = Qt::RoundCap;
    else if (cap == QLatin1String("square"))
        s.cap = Qt::SquareCap;
    else if (cap == QLatin1String("butt"))
        s.cap = Qt::FlatCap;
    const QString join = m.value(QStringLiteral("stroke-linejoin"));
    if (join == QLatin1String("round"))
        s.join = Qt::RoundJoin;
    else if (join == QLatin1String("bevel"))
        s.join = Qt::BevelJoin;
    else if (join == QLatin1String("miter"))
        s.join = Qt::MiterJoin;
    if (m.contains(QStringLiteral("opacity")))
        s.opacity *= clamp01(m.value(QStringLiteral("opacity")).toDouble());
    if (m.contains(QStringLiteral("fill-opacity")))
        s.fillOpacity = clamp01(m.value(QStringLiteral("fill-opacity")).toDouble());
    if (m.contains(QStringLiteral("stroke-opacity")))
        s.strokeOpacity = clamp01(m.value(QStringLiteral("stroke-opacity")).toDouble());
    if (attrs.hasAttribute(QStringLiteral("transform"))) {
        bool ok = true;
        const QTransform t = SvgArt::parseTransform(attrs.value(QStringLiteral("transform")).toString(), &ok);
        if (!ok)
            warnings << QStringLiteral("transformação não reconhecida: %1").arg(attrs.value(QStringLiteral("transform")).toString());
        s.transform = t * s.transform;
    }
    const QString cls = attrs.value(QStringLiteral("class")).toString().trimmed();
    if (!cls.isEmpty())
        s.group = cls;
    return s;
}

} // namespace

SvgArt SvgArt::parse(const QByteArray& svg, QString* error)
{
    SvgArt art;
    QXmlStreamReader xml(svg);
    QVector<Style> stack{Style{}};
    bool sawRoot = false;
    while (!xml.atEnd()) {
        const QXmlStreamReader::TokenType token = xml.readNext();
        if (token == QXmlStreamReader::EndElement) {
            if (xml.name() == u"g" || xml.name() == u"svg" || xml.name() == u"a") {
                if (stack.size() > 1)
                    stack.pop_back();
            }
            continue;
        }
        if (token != QXmlStreamReader::StartElement)
            continue;
        const QStringView name = xml.name();
        const QXmlStreamAttributes attrs = xml.attributes();
        if (!xml.namespaceUri().isEmpty() && xml.namespaceUri() != u"http://www.w3.org/2000/svg") {
            xml.skipCurrentElement(); // metadados de editores (Inkscape, Sodipodi...)
            continue;
        }
        if (name == u"svg") {
            if (!sawRoot) {
                const QVector<double> vb = numberList(attrs.value(QStringLiteral("viewBox")).toString());
                if (vb.size() == 4 && vb[2] > 0 && vb[3] > 0) {
                    art.viewBox_ = QRectF(vb[0], vb[1], vb[2], vb[3]);
                } else {
                    const double w = attrs.value(QStringLiteral("width")).toString().remove(QStringLiteral("px")).toDouble();
                    const double h = attrs.value(QStringLiteral("height")).toString().remove(QStringLiteral("px")).toDouble();
                    if (w > 0 && h > 0)
                        art.viewBox_ = QRectF(0, 0, w, h);
                }
                sawRoot = true;
            }
            stack.push_back(applyStyle(stack.last(), attrs, art.warnings_));
            continue;
        }
        if (name == u"g" || name == u"a") {
            stack.push_back(applyStyle(stack.last(), attrs, art.warnings_));
            continue;
        }
        if (name == u"defs" || name == u"title" || name == u"desc" || name == u"metadata" || name == u"style") {
            xml.skipCurrentElement();
            continue;
        }
        bool ok = true;
        const std::optional<QPainterPath> shape = shapePath(name, attrs, &ok);
        if (!shape) {
            if (name != u"path" && name != u"rect" && name != u"circle" && name != u"ellipse")
                art.warnings_ << QStringLiteral("elemento <%1> ignorado (converta em caminho)").arg(name.toString());
            xml.skipCurrentElement();
            continue;
        }
        if (!ok)
            art.warnings_ << QStringLiteral("caminho com erro em <%1 id=\"%2\">: desenhado até o erro").arg(name.toString(),
                                                                                                         attrs.value(QStringLiteral("id")).toString());
        const Style s = applyStyle(stack.last(), attrs, art.warnings_);
        ArtElement e;
        e.id = attrs.value(QStringLiteral("id")).toString();
        e.group = s.group;
        e.path = s.transform.map(*shape);
        e.subpaths = splitSubpaths(e.path);
        e.fill = s.fill;
        e.fill.setAlphaF(float(e.fill.alphaF() * s.fillOpacity * s.opacity));
        e.stroke = s.stroke;
        e.stroke.setAlphaF(float(e.stroke.alphaF() * s.strokeOpacity * s.opacity));
        e.strokeWidth = s.strokeWidth * std::sqrt(std::abs(s.transform.determinant()));
        e.cap = s.cap;
        e.join = s.join;
        for (const QPainterPath& sp : e.subpaths)
            e.length += sp.length();
        if (!e.hasFill() && !e.hasStroke())
            continue;
        art.elements_.push_back(std::move(e));
        xml.skipCurrentElement();
    }
    if (xml.hasError()) {
        if (error)
            *error = QStringLiteral("SVG inválido (linha %1): %2").arg(xml.lineNumber()).arg(xml.errorString());
        return SvgArt{};
    }
    if (art.viewBox_.isEmpty()) {
        QRectF bounds;
        for (const ArtElement& e : art.elements_)
            bounds = bounds.united(e.path.boundingRect());
        art.viewBox_ = bounds;
    }
    if (error)
        *error = art.elements_.isEmpty() ? QStringLiteral("o SVG não tem nada desenhável") : QString();
    return art;
}

SvgArt SvgArt::load(const QString& path, QString* error)
{
    static QMutex mutex;
    static QHash<QString, SvgArt> cache;
    {
        QMutexLocker lock(&mutex);
        const auto it = cache.constFind(path);
        if (it != cache.constEnd()) {
            if (error)
                error->clear();
            return *it;
        }
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("não foi possível ler %1").arg(path);
        return SvgArt{};
    }
    SvgArt art = parse(f.readAll(), error);
    if (!art.isNull()) {
        QMutexLocker lock(&mutex);
        cache.insert(path, art);
    }
    return art;
}

QRectF SvgArt::boundsOf(const QString& group) const
{
    QRectF r;
    for (const ArtElement& e : elements_) {
        if (e.group == group) {
            const double grow = e.hasStroke() ? e.strokeWidth / 2 : 0.0;
            r = r.united(e.path.boundingRect().adjusted(-grow, -grow, grow, grow));
        }
    }
    return r;
}

QTransform SvgArt::fitTransform(const QRectF& target) const
{
    if (viewBox_.isEmpty() || target.isEmpty())
        return {};
    const double s = std::min(target.width() / viewBox_.width(), target.height() / viewBox_.height());
    QTransform t;
    t.translate(target.center().x(), target.center().y());
    t.scale(s, s);
    t.translate(-viewBox_.center().x(), -viewBox_.center().y());
    return t;
}

void SvgArt::paint(QPainter& painter, const QRectF& target, double reveal, const QString& group) const
{
    paintWith(painter, fitTransform(target), reveal, group);
}

void SvgArt::paintWith(QPainter& painter, const QTransform& transform, double reveal, const QString& group) const
{
    paintFiltered(painter, transform, reveal, [&group](const ArtElement& e) { return group.isEmpty() || e.group == group; });
}

void SvgArt::paintFaded(QPainter& painter, const QTransform& transform, double opacity,
                        const std::function<bool(const ArtElement&)>& include) const
{
    if (opacity <= 0.0)
        return;
    painter.save();
    painter.setOpacity(painter.opacity() * std::min(1.0, opacity));
    paintFiltered(painter, transform, 1.0, include ? include : [](const ArtElement&) { return true; });
    painter.restore();
}

void SvgArt::paintFiltered(QPainter& painter, const QTransform& transform, double reveal,
                           const std::function<bool(const ArtElement&)>& include) const
{
    if (elements_.isEmpty() || reveal <= 0.0)
        return;
    // fatia de cada elemento no tempo: contornos pelo comprimento; preenchimentos sem contorno, por ~1/3 do perímetro
    QVector<double> weight;
    weight.reserve(elements_.size());
    double total = 0.0;
    for (const ArtElement& e : elements_) {
        double w = 0.0;
        if (include(e))
            w = std::max(1e-3, e.hasStroke() ? e.length : e.length * 0.35);
        weight.push_back(w);
        total += w;
    }
    if (total <= 0.0)
        return;
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setTransform(transform, true);
    const double t = std::clamp(reveal, 0.0, 1.0) * total;
    double start = 0.0;
    for (int k = 0; k < elements_.size(); ++k) {
        const double w = weight[k];
        if (w <= 0.0)
            continue;
        const ArtElement& e = elements_[k];
        const double local = reveal >= 1.0 ? 1.0 : clamp01((t - start) / w);
        start += w;
        if (local <= 0.0)
            break; // os seguintes ainda não começaram
        if (e.hasFill()) {
            // com contorno, a tinta entra quando o lápis termina a volta; sem contorno, aparece aos poucos
            const double f = e.hasStroke() ? clamp01((local - 0.55) / 0.45) : local;
            if (f > 0.0) {
                QColor c = e.fill;
                c.setAlphaF(float(c.alphaF() * f));
                painter.fillPath(e.path, c);
            }
        }
        if (!e.hasStroke())
            continue;
        QPen pen(e.stroke, e.strokeWidth, Qt::SolidLine, e.cap, e.join);
        if (local >= 1.0) {
            painter.strokePath(e.path, pen);
            continue;
        }
        double remaining = local * e.length;
        for (const QPainterPath& sp : e.subpaths) {
            if (remaining <= 0.0)
                break;
            const double len = sp.length();
            if (remaining >= len) {
                painter.strokePath(sp, pen);
            } else {
                QPen partial = pen;
                const double unit = std::max(1e-6, e.strokeWidth);
                partial.setDashPattern({std::max(1e-3, remaining / unit), (len + unit) / unit});
                painter.strokePath(sp, partial);
            }
            remaining -= len;
        }
    }
    painter.restore();
}

// ------------------------------------------------------------------ traço "à mão"
QString sketchPathData(const QString& d, quint32 seed, double amplitude, double step)
{
    bool ok = true;
    const QPainterPath path = SvgArt::parsePathData(d, &ok);
    if (!ok || path.isEmpty())
        return d;
    const auto num = [](double v) { return QString::number(std::round(v * 100.0) / 100.0, 'g', 7); };
    QString out;
    const QList<QPolygonF> polys = path.toSubpathPolygons();
    int index = 0;
    for (const QPolygonF& poly : polys) {
        ++index;
        if (poly.size() < 2)
            continue;
        const bool closed = poly.size() > 2 && poly.isClosed();
        // comprimento acumulado
        QVector<double> acc{0.0};
        for (int k = 1; k < poly.size(); ++k)
            acc.push_back(acc.last() + QLineF(poly[k - 1], poly[k]).length());
        const double length = acc.last();
        if (length < 0.2) { // bolinha (traço de comprimento ~0 com ponta redonda): fica igual
            out += QStringLiteral("M%1 %2h0.01").arg(num(poly.first().x()), num(poly.first().y()));
            continue;
        }
        const int n = std::max(closed ? 6 : 2, int(std::ceil(length / step)));
        const int samples = closed ? n : n + 1;
        // pontos igualmente espaçados ao longo do contorno
        QVector<QPointF> pts;
        QVector<QPointF> tangents;
        int seg = 1;
        for (int k = 0; k < samples; ++k) {
            const double s = length * k / n;
            while (seg < acc.size() - 1 && acc[seg] < s)
                ++seg;
            const double segLen = acc[seg] - acc[seg - 1];
            const double f = segLen > 1e-9 ? (s - acc[seg - 1]) / segLen : 0.0;
            pts.push_back(poly[seg - 1] + (poly[seg] - poly[seg - 1]) * f);
            QPointF tan = poly[seg] - poly[seg - 1];
            const double tl = std::hypot(tan.x(), tan.y());
            tangents.push_back(tl > 1e-9 ? tan / tl : QPointF(1, 0));
        }
        // oscilação suave e periódica (contornos fechados emendam sem degrau)
        quint32 h = seed * 2654435761u + quint32(index) * 40503u + 0x9E3779B9u;
        const auto rnd = [&h]() {
            h ^= h << 13;
            h ^= h >> 17;
            h ^= h << 5;
            return double(h % 10000) / 10000.0;
        };
        const double phase1 = rnd() * 2 * kPi;
        const double phase2 = rnd() * 2 * kPi;
        const int k1 = std::max(1, int(std::lround(length / 9.0)));
        const int k2 = k1 * 2 + 1;
        for (int k = 0; k < pts.size(); ++k) {
            const double u = double(k) / n; // 0..1 ao longo do contorno
            const double wob = amplitude * (0.65 * std::sin(2 * kPi * k1 * u + phase1) + 0.35 * std::sin(2 * kPi * k2 * u + phase2));
            const QPointF normal(-tangents[k].y(), tangents[k].x());
            pts[k] += normal * wob;
        }
        // Catmull-Rom -> cúbicas
        const int count = int(pts.size());
        const auto at = [&](int k) {
            if (closed)
                return pts[(k % count + count) % count];
            return pts[std::clamp(k, 0, count - 1)];
        };
        out += QStringLiteral("M%1 %2").arg(num(pts[0].x()), num(pts[0].y()));
        const int segments = closed ? count : count - 1;
        for (int k = 0; k < segments; ++k) {
            const QPointF p0 = at(k - 1), p1 = at(k), p2 = at(k + 1), p3 = at(k + 2);
            const QPointF c1 = p1 + (p2 - p0) / 6.0;
            const QPointF c2 = p2 - (p3 - p1) / 6.0;
            out += QStringLiteral("C%1 %2 %3 %4 %5 %6").arg(num(c1.x()), num(c1.y()), num(c2.x()), num(c2.y()), num(p2.x()), num(p2.y()));
        }
        if (closed)
            out += u'Z';
    }
    return out;
}

} // namespace flippad::brand
