#include "SceneReader.h"

#include <QStringList>

#include <algorithm>
#include <cmath>

#include "app/BrushController.h"
#include "app/EditorController.h"
#include "app/SliderControl.h"
#include "app/StageController.h"
#include "app/TimelineController.h"
#include "domain/AnimationDocument.h"
#include "domain/Language.h"

namespace flippad::papercraft {

namespace {

// Onde fica, no quadro, o centro do que está desenhado: nove lugares.
QString whereabouts(const QRectF& r, const QSizeF& canvas)
{
    const double x = r.center().x() / canvas.width(), y = r.center().y() / canvas.height();
    const int col = x < 0.36 ? 0 : (x > 0.64 ? 2 : 1), row = y < 0.36 ? 0 : (y > 0.64 ? 2 : 1);
    static const char* const names[3][3] = {
        // idiomas: textos desta tabela
        {"em cima, à esquerda", "em cima, no meio", "em cima, à direita"},
        {"à esquerda", "no centro", "à direita"},
        {"embaixo, à esquerda", "embaixo, no meio", "embaixo, à direita"},
        // idiomas: fim
    };
    return say(names[row][col]);
}

QString strokesText(qsizetype n) { return n == 1 ? say("1 traço") : say("%n traços", int(n)); }

} // namespace

SceneReader::SceneReader(EditorController* editor, StageController* stage, TimelineController* timeline, BrushController* brushes, QObject* parent)
    : QObject(parent), editor_(editor), stage_(stage), timeline_(timeline), brushes_(brushes)
{
}

QString SceneReader::colorName(const QColor& color)
{
    const QColor c = color.toHsl();
    const double l = c.lightnessF(), s = color.hsvSaturationF(), v = color.valueF();
    if (v < 0.13)
        return say("preto");
    if (s < 0.10 || (l > 0.955))
        return l > 0.94 ? say("branco") : l > 0.72 ? say("cinza-claro") : l > 0.36 ? say("cinza") : say("cinza-escuro");
    const int h = std::max(0, c.hslHue());
    // tons quentes escuros são marrons; claros e pouco vivos, beges
    if (h >= 12 && h < 48 && v < 0.62)
        return say("marrom");
    if (h >= 18 && h < 55 && s < 0.42 && l > 0.66)
        return say("bege");
    struct Hue { int to; const char* plain; const char* light; const char* dark; };
    static const Hue hues[] = {
        // idiomas: textos desta tabela
        {14, "vermelho", "vermelho-claro", "vermelho-escuro"},
        {44, "laranja", "laranja-claro", "laranja-escuro"},
        {68, "amarelo", "amarelo-claro", "amarelo-escuro"},
        {160, "verde", "verde-claro", "verde-escuro"},
        {195, "azul-turquesa", "turquesa-claro", "turquesa-escuro"},
        {252, "azul", "azul-claro", "azul-escuro"},
        {290, "roxo", "lilás", "roxo-escuro"},
        {338, "rosa", "rosa-claro", "vinho"},
        {361, "vermelho", "rosa", "vermelho-escuro"},
        // idiomas: fim
    };
    for (const Hue& hue : hues)
        if (h < hue.to)
            return say(l > 0.74 ? hue.light : (l < 0.28 ? hue.dark : hue.plain));
    return say("vermelho");
}

void SceneReader::stepLayer(int step)
{
    if (!editor_)
        return;
    const AnimationDocument& doc = *editor_->document();
    const int to = std::clamp(doc.currentLayerIndex() + step, 0, doc.layerCount() - 1);
    editor_->selectLayer(doc.layerAt(to).id);
}

int SceneReader::strokes() const
{
    if (!editor_)
        return 0;
    const AnimationDocument& doc = *editor_->document();
    qsizetype n = 0;
    for (int f = 0; f < doc.frameCount(); ++f)
        for (int l = 0; l < doc.layerCount(); ++l)
            if (const CelPtr cel = doc.cel(doc.frameAt(f).id(), doc.layerAt(l).id))
                n += cel->strokeCount();
    return int(n);
}

int SceneReader::hiddenLayers() const
{
    int n = 0;
    for (int l = 0; editor_ && l < editor_->document()->layerCount(); ++l)
        n += editor_->document()->layerAt(l).visible ? 0 : 1;
    return n;
}

int SceneReader::layerEffects() const
{
    qsizetype n = 0;
    for (int l = 0; editor_ && l < editor_->document()->layerCount(); ++l)
        n += editor_->document()->layerAt(l).effects.size();
    return int(n);
}

QString SceneReader::content(int layerIndex) const
{
    const AnimationDocument& doc = *editor_->document();
    const Layer& layer = doc.layerAt(layerIndex);
    const CelPtr cel = doc.cel(doc.currentFrameId(), layer.id);
    if (!cel || cel->strokeCount() == 0)
        return say("vazia");
    const QSizeF canvas(doc.settings().canvasWidth, doc.settings().canvasHeight);
    const QRectF r = QRectF(cel->bounds());
    QStringList colors;
    qsizetype drawn = 0;
    for (const Stroke& s : cel->strokes()) {
        if (s.brush.tool == ToolType::Eraser)
            continue;
        ++drawn;
        const QString name = colorName(s.brush.color);
        if (!colors.contains(name) && colors.size() < 4)
            colors << name;
    }
    const auto share = [](double part, double whole) { return int(std::lround(100.0 * std::clamp(part / whole, 0.0, 1.0))); };
    const QRectF inside = r.intersected(QRectF(QPointF(0, 0), canvas));
    QString text = inside.isEmpty() ? strokesText(drawn) + QStringLiteral(", ") + say("fora do quadro, no Backstage")
                                    : say("%1, %2, %3% da largura e %4% da altura")
                                          .arg(strokesText(drawn), whereabouts(inside, canvas))
                                          .arg(share(inside.width(), canvas.width())).arg(share(inside.height(), canvas.height()));
    if (!colors.isEmpty())
        text += QStringLiteral("; ") + colors.join(QStringLiteral(", "));
    return text;
}

QString SceneReader::layer() const
{
    if (!editor_)
        return {};
    const AnimationDocument& doc = *editor_->document();
    const Layer& l = doc.layerAt(doc.currentLayerIndex());
    QStringList parts{say("Camada %1, %2 de %3").arg(l.name).arg(doc.layerCount() - doc.currentLayerIndex()).arg(doc.layerCount())};
    if (!l.visible)
        parts << say("oculta");
    if (l.locked)
        parts << say("bloqueada");
    if (l.opacity < 0.995f)
        parts << say("opacidade %1%").arg(int(std::lround(l.opacity * 100)));
    return parts.join(QStringLiteral(", "));
}

QString SceneReader::place() const
{
    if (!editor_)
        return {};
    const AnimationDocument& doc = *editor_->document();
    const CelPtr cel = doc.cel(doc.currentFrameId(), doc.currentLayerId());
    const QString state = !cel || cel->strokeCount() == 0 ? say("sem desenho nesta camada") : strokesText(cel->strokeCount());
    return say("Quadro %1 de %2").arg(doc.currentIndex() + 1).arg(doc.frameCount()) + QStringLiteral(", ") + state;
}

QString SceneReader::frame() const
{
    if (!editor_)
        return {};
    const AnimationDocument& doc = *editor_->document();
    QStringList lines{say("Quadro %1 de %2").arg(doc.currentIndex() + 1).arg(doc.frameCount())};
    for (int i = doc.layerCount() - 1; i >= 0; --i) {
        const Layer& l = doc.layerAt(i);
        QString line = l.name + QStringLiteral(": ") + content(i);
        if (!l.visible)
            line += QStringLiteral(" (") + say("oculta") + u')';
        if (i == doc.currentLayerIndex())
            line += QStringLiteral(" (") + say("camada atual") + u')';
        lines << line;
    }
    return lines.join(QStringLiteral(". ")) + u'.';
}

QString SceneReader::timeline() const
{
    if (!editor_ || !timeline_)
        return {};
    const AnimationDocument& doc = *editor_->document();
    const double seconds = double(doc.totalHoldCount()) / std::max(1, doc.framesPerSecond());
    QStringList lines;
    lines << say("%1 quadros a %2 por segundo, %3 s de animação").arg(doc.frameCount()).arg(doc.framesPerSecond()).arg(localNumber(seconds, -1));
    lines << say("Você está no quadro %1; exposição: %2").arg(doc.currentIndex() + 1).arg(doc.frameAt(doc.currentIndex()).holdCount());
    QStringList blank;
    for (int i = 0; i < doc.frameCount(); ++i) {
        const CelPtr cel = doc.cel(doc.frameAt(i).id(), doc.currentLayerId());
        if (!cel || cel->strokeCount() == 0)
            blank << QString::number(i + 1);
    }
    const QString name = doc.layerAt(doc.currentLayerIndex()).name;
    if (blank.isEmpty())
        lines << say("Todos os quadros da camada %1 têm desenho").arg(name);
    else if (blank.size() == doc.frameCount())
        lines << say("A camada %1 ainda está vazia").arg(name);
    else
        lines << say("Quadros vazios na camada %1: %2").arg(name, blank.mid(0, 30).join(QStringLiteral(", ")));
    if (timeline_->selectionCount() > 1)
        lines << timeline_->selectionLabel();
    return lines.join(QStringLiteral(". ")) + u'.';
}

QString SceneReader::toolName() const
{
    static const struct { const char* id; const char* name; } tools[] = {
        // idiomas: textos desta tabela
        {"pencil", "Pincel"},
        {"eraser", "Borracha"},
        {"smudge", "Misturar"},
        {"bucket", "Balde de tinta"},
        {"select", "Seleção"},
        {"move", "Mover desenho"},
        {"hand", "Mão"},
        {"text", "Texto"},
        {"eyedropper", "Conta-gotas"},
        {"transform", "Transformar"},
        // idiomas: fim
    };
    const QString id = stage_ ? stage_->tool() : QString();
    for (const auto& t : tools)
        if (id == QLatin1String(t.id))
            return say(t.name);
    return id;
}

QString SceneReader::tool() const
{
    if (!stage_ || !brushes_)
        return {};
    QStringList parts{say("Ferramenta: %1").arg(toolName())};
    const QString id = stage_->tool();
    if (id == QLatin1String("pencil") || id == QLatin1String("eraser") || id == QLatin1String("smudge"))
        parts << say("%1, tamanho %2, opacidade %3").arg(brushes_->presetName(), brushes_->sizeControl()->text(), brushes_->opacityControl()->text());
    if (id == QLatin1String("pencil") || id == QLatin1String("bucket") || id == QLatin1String("text"))
        parts << say("Cor: %1").arg(colorName(brushes_->color()));
    return parts.join(QStringLiteral(". ")) + u'.';
}

} // namespace flippad::papercraft
