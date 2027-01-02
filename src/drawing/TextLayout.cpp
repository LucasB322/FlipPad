#include "drawing/TextLayout.h"

#include <algorithm>
#include <cmath>

#include <QStringList>

#include <QFontMetricsF>
#include <QPainter>
#include <QTextLayout>

namespace flippad::text {

QFont fontFor(const TextElement& t)
{
    QFont f;
    if (!t.family.isEmpty())
        f.setFamilies({t.family});
    f.setPixelSize(std::max(1, int(std::lround(t.pixelSize))));
    f.setBold(t.bold);
    f.setItalic(t.italic);
    f.setLetterSpacing(QFont::AbsoluteSpacing, double(t.letterSpacing));
    f.setKerning(true);
    f.setHintingPreference(QFont::PreferNoHinting); // o mesmo desenho em qualquer escala e plataforma
    f.setStyleStrategy(QFont::PreferAntialias);
    return f;
}

namespace {
double lineWidth(const QString& text, const QFont& font)
{
    if (text.isEmpty())
        return 0;
    QTextLayout layout(text, font);
    layout.beginLayout();
    QTextLine line = layout.createLine();
    layout.endLayout();
    return line.isValid() ? line.naturalTextWidth() : 0;
}
} // namespace

Layout layout(const TextElement& t)
{
    Layout out;
    const QFont font = fontFor(t);
    const QFontMetricsF fm(font);
    out.ascent = fm.ascent();
    const double advance = double(t.pixelSize) * double(t.lineHeight);
    const QStringList lines = t.content.split(QLatin1Char('\n'));
    double maxWidth = 0;
    for (int i = 0; i < lines.size(); ++i) {
        Line l;
        l.text = lines[i];
        l.width = lineWidth(l.text, font);
        l.baseline = fm.ascent() + i * advance;
        maxWidth = std::max(maxWidth, l.width);
        out.lines.append(l);
    }
    for (Line& l : out.lines)
        l.x = t.align == TextAlign::Center ? (maxWidth - l.width) / 2.0 : t.align == TextAlign::Right ? maxWidth - l.width : 0.0;
    const double height = fm.ascent() + fm.descent() + std::max<qsizetype>(0, lines.size() - 1) * advance;
    out.box = QRectF(0, 0, std::max(1.0, maxWidth), std::max(1.0, height));
    return out;
}

QRectF measure(const TextElement& t)
{
    return layout(t).box;
}

void paint(QPainter& p, const TextElement& t)
{
    if (t.isEmpty())
        return;
    const Layout l = layout(t);
    const QFont font = fontFor(t);
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);
    p.setTransform(t.transform, true);
    p.setFont(font);
    p.setPen(t.color);
    for (const Line& line : l.lines) {
        if (line.text.isEmpty())
            continue;
        QTextLayout tl(line.text, font);
        tl.beginLayout();
        QTextLine ql = tl.createLine();
        tl.endLayout();
        if (!ql.isValid())
            continue;
        tl.draw(&p, QPointF(line.x, line.baseline - ql.ascent()));
    }
    p.restore();
}

} // namespace flippad::text
