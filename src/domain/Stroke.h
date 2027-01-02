#pragma once
#include <array>

#include <QByteArray>
#include <QColor>
#include <QList>
#include <QMetaType>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QString>

#include "domain/Ids.h"
#include "domain/MaterialSettings.h"
#include "domain/TextElement.h"

namespace flippad {

// Brush = pintar, Eraser = apagar, Smudge = misturar pixels, Fill = preencher região (soltar uma cor no desenho),
// Text = texto editável (V.3 fase 7; o traço guarda o TextElement e não tem pontos).
enum class ToolType : quint8 { Brush = 0, Eraser = 1, Smudge = 2, Fill = 3, Text = 4 };

// Classic = o motor vetorial original do FlipPad (curvas com QPainter; pixel a pixel igual às versões anteriores).
// Dab = motor de carimbos (formato, dureza, textura, inclinação), usado pelos pincéis novos e pela mistura.
enum class BrushEngine : quint8 { Classic = 0, Dab = 1 };
enum class BrushShape : quint8 { Round = 0, Square = 1, Chisel = 2, Grain = 3 };

// Mega Update, Parte 2 — LINHA VIVA (Animated Brushes / Line Boil). O traço guardado nunca muda: a variação é calculada
// na hora de desenhar, a partir do quadro exibido, da semente e dos parâmetros (o mesmo projeto dá sempre o mesmo
// resultado, ao vivo, ao reabrir e na exportação). Os modos são predefinições dos parâmetros; Custom = os do usuário.
enum class LineAnimation : quint8 { Static = 0, HandDrawn, LineBoil, Organic, Custom };

struct StrokeAnimation {
    static constexpr int kMaxEvery = 24;
    LineAnimation mode = LineAnimation::Static;
    float amount = 0.5f;     // Boil Amount: intensidade geral (0..1)
    int every = 2;           // Frequency: uma variação nova a cada N quadros (0 = nunca muda: só a irregularidade)
    float line = 0.3f;       // Line Variation: espessura (0..1)
    float position = 0.5f;   // Position Variation: deslocamento (0..1)
    float edge = 0.3f;       // Edge Variation: tremor fino ao longo do traço (0..1)
    float randomness = 0.f;  // Randomness: 0 = 3 variações que se repetem (como desenhar 3 vezes); 1 = sempre nova
    float stability = 0.5f;  // Stability: segura as pontas e o desenho no lugar (0..1)
    float speed = 0.f;       // Animation Speed: 0 = troca seca (boil); 1 = passa suavemente de uma variação à outra
    quint32 seed = 1;
    bool isStatic() const { return mode == LineAnimation::Static || amount <= 0.f; }
    // Os parâmetros de um modo (Custom e Static devolvem `current` com o modo trocado).
    static StrokeAnimation preset(LineAnimation mode, const StrokeAnimation& current);
    static StrokeAnimation preset(LineAnimation mode);
    // Maior deslocamento possível de um ponto (px), para a caixa do traço.
    float maxDisplacement(float brushWidth) const;
    // A variação no quadro: qual delas e quanto da próxima (passagem suave).
    struct Phase {
        quint32 variant = 0;
        quint32 next = 0;
        float blend = 0.f; // 0..1
        friend bool operator==(const Phase&, const Phase&) = default;
    };
    Phase phaseAt(int frameIndex) const;
    // O menor quadro com a mesma aparência (quadros com o mesmo valor desenham igual: serve de chave de cache).
    int canonicalFrame(int frameIndex) const;
    friend bool operator==(const StrokeAnimation&, const StrokeAnimation&) = default;
};
QString lineAnimationName(LineAnimation mode);
bool lineAnimationFromName(const QString& name, LineAnimation* out);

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

    // --- Mega Update, Parte 2 (os padrões reproduzem o comportamento anterior, pixel a pixel) ---------------------
    static constexpr float kMaxScatter = 4.f;
    static constexpr float kMaxTaper = 400.f;
    float scatter = 0.f;            // dispersão: deslocamento do carimbo, em diâmetros (0..4)
    float sizeJitter = 0.f;         // variação de tamanho por carimbo (0..1)
    float opacityJitter = 0.f;      // variação de opacidade por carimbo (0..1)
    float angleJitter = 0.f;        // variação de rotação por carimbo (0..1 = até ±180°)
    bool followPath = false;        // a ponta gira com a direção do traço (alinhamento ao caminho)
    float speedSize = 0.f;          // velocidade → tamanho (-1..1: negativo afina quando o traço é rápido)
    float taperStart = 0.f;         // extremidades: afinar no começo, em px de traço (0..400)
    float taperEnd = 0.f;           // ...e no fim
    float flow = 1.f;               // 1 = o mesmo traço não acumula; menor = os carimbos se somam (carvão, pastel)
    float pressureGrain = 0.f;      // pressão → textura: mais força, menos grão (o pigmento preenche o papel)
    float pressureScatter = 0.f;    // pressão → dispersão
    float pressureRoundness = 0.f;  // pressão → forma: pouca força achata a ponta
    float grainScale = 1.f;         // escala da textura de papel (0.25..4)
    std::array<float, 4> pressureCurve{0.25f, 0.25f, 0.75f, 0.75f}; // curva de sensibilidade (Bézier: x1, y1, x2, y2)
    QString tip;                    // ponta de imagem (id na biblioteca de pontas; "" = forma geométrica)
    bool blob = false;              // Blob Brush: a área fechada pelo traço vira forma preenchida
    StrokeAnimation animation;      // linha viva

    // --- coleção Papercraft (dez/2026) --------------------------------------------------------------------------
    MaterialSettings material;      // o traço é uma peça de papel, papelão... (id vazio = tinta, como sempre)

    // Os parâmetros novos estão nos valores padrão (o traço pode ser gravado no formato v1)?
    bool hasDefaultExtras() const;
    // ...e os da Parte 2?
    bool hasDefaultV3() const;
    // A curva de pressão é a reta (sem mudança)?
    bool linearPressure() const;
    // Pressão depois da curva de sensibilidade (0..1).
    float curvedPressure(float pressure) const;
    // O traço só fica pronto no fim (afinar no fim, Blob): o raster ao vivo não é o definitivo.
    bool needsFinishPass() const { return engine == BrushEngine::Dab && (taperEnd > 0.f || blob); }
    // O traço é desenhado como uma peça de material (só o motor de carimbos; mistura e balde não).
    bool usesMaterial() const
    {
        return material.active() && engine == BrushEngine::Dab && (tool == ToolType::Brush || tool == ToolType::Eraser);
    }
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
    // Linha viva: o traço se move de quadro em quadro (pincel ou borracha de pontos; mistura, balde e texto não).
    bool isAnimated() const
    {
        return !brush.animation.isStatic() && patch.isEmpty() && !isText() && !points.isEmpty() &&
               (brush.tool == ToolType::Brush || brush.tool == ToolType::Eraser);
    }
    friend bool operator==(const Stroke&, const Stroke&) = default;
};

} // namespace flippad

Q_DECLARE_METATYPE(flippad::Stroke)
