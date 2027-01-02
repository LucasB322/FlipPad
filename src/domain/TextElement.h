#pragma once
#include <QColor>
#include <QRect>
#include <QRectF>
#include <QString>
#include <QTransform>

namespace flippad {

enum class TextAlign : quint8 { Left = 0, Center, Right };

// Texto de um quadro (V.3 fase 7). Vive DENTRO do conteúdo da célula, como um "traço" do tipo texto: entra na ordem dos
// traços (a borracha passada depois apaga o texto), é imutável e compartilhado como o resto, e desfazer é trocar
// ponteiros. Continua editável (conteúdo, fonte, tamanho...) até ser convertido em desenho (pixels).
//
// Coordenadas: o texto é composto num espaço LOCAL (origem no canto superior esquerdo da caixa, 1 unidade = 1 pixel
// com a fonte em `pixelSize`) e levado ao quadro por `transform`, uma SEMELHANÇA (mover, girar, escala uniforme,
// espelhar): é ela que a ferramenta Transformar e o espelhamento do quadro alteram, sem reamostrar nada.
//
// `box` é a caixa medida pelo layout (drawing/TextLayout) em coordenadas locais; o domínio não conhece fontes e usa a
// caixa (com folga) para saber que área o texto pinta.
struct TextElement {
    static constexpr int kMaxLength = 4000;          // caracteres
    static constexpr float kMinSize = 4.f;           // pixels
    static constexpr float kMaxSize = 1000.f;
    static constexpr float kMinLetterSpacing = -50.f; // pixels entre letras (no tamanho local)
    static constexpr float kMaxLetterSpacing = 200.f;
    static constexpr float kMinLineHeight = 0.5f;    // múltiplo do tamanho da fonte
    static constexpr float kMaxLineHeight = 4.f;
    static constexpr int kMaxFamilyLength = 200;

    QString content;      // pode ter várias linhas ("\n")
    QString family;       // vazio = fonte padrão do sistema
    float pixelSize = 48.f;
    QColor color = QColor(0x1b, 0x1b, 0x1b);
    TextAlign align = TextAlign::Left;
    bool bold = false;
    bool italic = false;
    float letterSpacing = 0.f;
    float lineHeight = 1.2f;
    QTransform transform;  // local -> quadro
    QRectF box;            // caixa medida (local)
    quint64 group = 0;     // cópias do mesmo texto em vários quadros ("na camada"): editadas juntas; 0 = só neste quadro

    bool isEmpty() const { return content.isEmpty(); }
    // Área do quadro que o texto pode pintar: a caixa com folga (contornos de letras e itálico passam um pouco da
    // largura de avanço), levada ao quadro pela transformação.
    QRect canvasBounds() const
    {
        if (isEmpty() || !box.isValid())
            return {};
        const double pad = 2.0 + 0.35 * double(pixelSize);
        return transform.mapRect(box.adjusted(-pad, -pad, pad, pad)).toAlignedRect().adjusted(-1, -1, 1, 1);
    }
    friend bool operator==(const TextElement&, const TextElement&) = default;
};

inline QString textAlignName(TextAlign a)
{
    return a == TextAlign::Center ? QStringLiteral("center") : a == TextAlign::Right ? QStringLiteral("right") : QStringLiteral("left");
}

} // namespace flippad
