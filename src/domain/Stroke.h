#pragma once
#include <QByteArray>
#include <QColor>
#include <QList>
#include <QMetaType>
#include <QPoint>
#include <QRect>
#include <QSize>

#include "domain/Ids.h"
#include "domain/TextElement.h"

namespace flippad {

// Brush = pintar, Eraser = apagar, Smudge = misturar pixels, Fill = preencher região (soltar uma cor no desenho),
// Text = texto editável (V.3 fase 7; o traço guarda o TextElement e não tem pontos).
enum class ToolType : quint8 { Brush = 0, Eraser = 1, Smudge = 2, Fill = 3, Text = 4 };

// Classic = o motor vetorial original do FlipPad (curvas com QPainter; pixel a pixel igual às versões anteriores).
// Dab = motor de carimbos (formato, dureza, textura, inclinação), usado pelos pincéis novos e pela mistura.
enum class BrushEngine : quint8 { Classic = 0, Dab = 1 };
enum class BrushShape : quint8 { Round = 0, Square = 1, Chisel = 2, Grain = 3 };

// Um ponto do traço em coordenadas de pixel do canvas. Pressão e inclinação são
// opcionais: quando o dispositivo não informa, ficam nos valores padrão.
struct StrokePoint {
    float x = 0.f;
    float y = 0.f;
    float pressure = 1.f; // 0..1; 1 quando o dispositivo não informa pressão
    float tiltX = 0.f;    // graus; 0 quando desconhecida
    float tiltY = 0.f;
    friend bool operator==(const StrokePoint&, const StrokePoint&) = default;
};

struct BrushSettings {
    // Limites da espessura. O arquivo aceita até kMaxWidth; a interface limita a kMaxUiWidth. O gravador e o
    // leitor usam as MESMAS constantes: o que o editor salva sempre reabre.
    static constexpr float kMinWidth = 0.5f;
    static constexpr float kMaxWidth = 1000.f;
    static constexpr float kMaxUiWidth = 200.f;
    static constexpr float kMinRoundness = 0.05f;

    ToolType tool = ToolType::Brush;
    QColor color = QColor(0x1b, 0x1b, 0x1b);
    float width = 6.f; // pixels do canvas, com pressão máxima
    bool pressureSensitive = true;

    // --- formato v2 (todos os padrões reproduzem o comportamento do formato v1) ----------------------------
    float opacity = 1.f;            // 0..1, do traço inteiro (sobreposições do mesmo traço não escurecem)
    BrushEngine engine = BrushEngine::Classic;
    BrushShape shape = BrushShape::Round;
    float hardness = 1.f;           // 0 = borda macia (aerógrafo) .. 1 = borda dura
    float spacing = 0.1f;           // distância entre carimbos, em fração do diâmetro
    float angle = 0.f;              // graus (formatos chato/quadrado)
    float roundness = 1.f;          // 1 = circular; menor = achatado (ponta chata)
    float pressureSize = 0.85f;     // quanto a pressão afina (0 = nada; o motor clássico usa 0,85)
    float pressureOpacity = 0.f;    // quanto a pressão clareia (0 = nada)
    bool tiltAngle = false;         // a ponta gira com a direção da inclinação da caneta
    float tiltSize = 0.f;           // quanto a caneta deitada engrossa o traço (0..2)
    float grain = 0.f;              // textura de papel (0..1)
    float strength = 0.6f;          // mistura: quanto da cor é arrastada (0..1)

    // Os parâmetros novos estão nos valores padrão (o traço pode ser gravado no formato v1)?
    bool hasDefaultExtras() const;
    // Fator de espessura por pressão e inclinação (1 = largura nominal). Usado pelos dois motores.
    float sizeFactor(float pressure, float tiltX, float tiltY) const;
    // Maior raio que um carimbo deste pincel pode ter (pressão 1, inclinação máxima), em pixels.
    float maxRadius() const;
    // Folga em volta dos pontos que cobre tudo o que o traço pode pintar (a MESMA conta no motor ao vivo e na caixa).
    double boundsMargin() const;

    friend bool operator==(const BrushSettings&, const BrushSettings&) = default;
};

// Pixels prontos (ARGB32 PRÉ-MULTIPLICADO, linhas contíguas de 4*largura bytes) que substituem um retângulo da
// célula. É como a mistura (smudge) e o preenchimento ficam guardados: o resultado é exato e não depende de refazer
// a operação sobre pixels que podem mudar (ex.: área de trabalho menor). O domínio não conhece QImage: só bytes.
struct RasterPatch {
    QPoint origin;
    QSize size;
    QByteArray pixels;
    bool isEmpty() const { return size.isEmpty() || pixels.isEmpty(); }
    QRect rect() const { return QRect(origin, size); }
    bool isValid() const { return !isEmpty() && pixels.size() == qsizetype(size.width()) * size.height() * 4; }
    friend bool operator==(const RasterPatch&, const RasterPatch&) = default;
};

// Traço completo: pincel usado + pontos amostrados (+ remendo raster, na mistura e no preenchimento). É a fonte de
// verdade do desenho; o raster (QImage) da célula é apenas um cache derivado dos traços.
struct Stroke {
    StrokeId id = kInvalidStrokeId;
    BrushSettings brush;
    QList<StrokePoint> points;
    RasterPatch patch;
    TextElement text; // só nos traços de texto (brush.tool == Text)
    bool isText() const { return brush.tool == ToolType::Text; }
    bool isEmpty() const { return points.isEmpty() && patch.isEmpty() && text.isEmpty(); }
    friend bool operator==(const Stroke&, const Stroke&) = default;
};

} // namespace flippad

Q_DECLARE_METATYPE(flippad::Stroke)
