#pragma once
#include <array>
#include <optional>

#include <QList>
#include <QRgb>
#include <QString>

#include "domain/Ids.h"
#include "domain/Media.h"
#include "domain/Stroke.h"

namespace flippad {

enum class LayerKind : quint8 { Background = 0, Scenery, Character, Effects };

inline QString layerKindName(LayerKind kind)
{
    switch (kind) {
    case LayerKind::Background: return QStringLiteral("background");
    case LayerKind::Scenery: return QStringLiteral("scenery");
    case LayerKind::Character: return QStringLiteral("character");
    case LayerKind::Effects: return QStringLiteral("effects");
    }
    return QStringLiteral("character");
}

inline std::optional<LayerKind> layerKindFromName(const QString& name)
{
    if (name == QLatin1String("background")) return LayerKind::Background;
    if (name == QLatin1String("scenery")) return LayerKind::Scenery;
    if (name == QLatin1String("character")) return LayerKind::Character;
    if (name == QLatin1String("effects")) return LayerKind::Effects;
    return std::nullopt;
}

// Modo de mesclagem da camada com o que está ABAIXO dela (composição do fundo para o topo). Os modos são os da
// composição de imagens do Qt (QPainter), aplicados à camada inteira de uma vez.
enum class LayerBlend : quint8 { Normal = 0, Multiply, Screen, Overlay, Darken, Lighten, Add };

inline QString layerBlendName(LayerBlend blend)
{
    switch (blend) {
    case LayerBlend::Normal: return QStringLiteral("normal");
    case LayerBlend::Multiply: return QStringLiteral("multiply");
    case LayerBlend::Screen: return QStringLiteral("screen");
    case LayerBlend::Overlay: return QStringLiteral("overlay");
    case LayerBlend::Darken: return QStringLiteral("darken");
    case LayerBlend::Lighten: return QStringLiteral("lighten");
    case LayerBlend::Add: return QStringLiteral("add");
    }
    return QStringLiteral("normal");
}

inline std::optional<LayerBlend> layerBlendFromName(const QString& name)
{
    for (int i = 0; i <= int(LayerBlend::Add); ++i)
        if (layerBlendName(LayerBlend(i)) == name)
            return LayerBlend(i);
    return std::nullopt;
}

// Efeito de camada (V.3 fase 5): aplicado na COMPOSIÇÃO, sem mudar o desenho (cadeia não destrutiva). "Aplicar
// definitivamente" grava o resultado no desenho e tira o efeito da cadeia.
// Mega Update, Parte 2 (VFX): efeitos de imagem, artísticos, animados e a linha viva na camada; keyframes.
enum class EffectType : quint8 {
    HueSaturation = 0, GaussianBlur, Noise, Sharpen, LensBlur,
    // imagem
    Grain, Contrast, ColorBalance, Opacity,
    // artísticos
    PaperTexture, PencilTexture, Watercolor, InkBleed, CartoonOutline, SoftGlow, Sketch, Halftone, FilmGrain, ColorOffset,
    // animados (mudam com o quadro, sem precisar de keyframes)
    Pulse, ColorCycle, Shake, Flicker,
    // linha viva aplicada à camada inteira
    LineBoil,
};
constexpr int kEffectTypeCount = int(EffectType::LineBoil) + 1;

inline QString effectTypeName(EffectType type)
{
    static const char* const names[kEffectTypeCount] = {
        "hsb", "gaussian", "noise", "sharpen", "lens", "grain", "contrast", "balance", "opacity", "paper", "pencil",
        "watercolor", "inkbleed", "outline", "glow", "sketch", "halftone", "filmgrain", "offset", "pulse", "colorcycle",
        "shake", "flicker", "boil"};
    const int i = int(type);
    return QString::fromLatin1(i >= 0 && i < kEffectTypeCount ? names[i] : names[0]);
}

inline std::optional<EffectType> effectTypeFromName(const QString& name)
{
    for (int i = 0; i < kEffectTypeCount; ++i)
        if (effectTypeName(EffectType(i)) == name)
            return EffectType(i);
    return std::nullopt;
}

// Uma chave de animação de um efeito: os valores numéricos no quadro `frame` (entre chaves, interpolados).
struct EffectKey {
    static constexpr int kValues = 11; // hue, saturation, brightness, radius, amount, contrast, red, green, blue, opacity, angle
    enum class Ease : quint8 { Linear = 0, Smooth, Hold };
    int frame = 0;
    std::array<float, kValues> values{};
    Ease ease = Ease::Smooth;
    friend bool operator==(const EffectKey&, const EffectKey&) = default;
};

// Parâmetros de todos os efeitos num só valor (cada tipo usa os seus). Faixas: hue -180..180 (graus); saturation e
// brightness -1..1; radius 0.5..100 px (lente: 1..40); amount 0..1 (ruído) ou 0..5 (nitidez); seed qualquer.
// Parte 2: contrast, red/green/blue -1..1; opacity 0..1; angle 0..360; period 1..240 quadros; color = contorno.
struct LayerEffect {
    static constexpr int kMaxPerLayer = 16;
    static constexpr int kMaxKeys = 256;
    static constexpr int kMaxPeriod = 240;
    EffectType type = EffectType::HueSaturation;
    bool enabled = true;
    float hue = 0.f;
    float saturation = 0.f;
    float brightness = 0.f;
    float radius = 2.f;
    float amount = 0.5f;
    bool monochrome = true;
    quint32 seed = 1;
    // --- Mega Update, Parte 2 ----------------------------------------------------------------------------------------
    float contrast = 0.f;
    float red = 0.f, green = 0.f, blue = 0.f; // equilíbrio de cor (ciano↔vermelho, magenta↔verde, amarelo↔azul)
    float opacity = 1.f;
    float angle = 45.f;
    QRgb color = 0xff1e1e28;  // cor do contorno (Cartoon Outline)
    int period = 12;          // animados: quadros por ciclo (pulso, cor) ou "a cada N quadros" (tremor, piscar, grão)
    StrokeAnimation boil;     // linha viva na camada
    QList<EffectKey> keys;    // keyframes (vazio = o efeito não muda com o tempo, além dos animados)
    int time = -1;            // fase avaliada no quadro (só na memória: nunca vai para o arquivo)
    std::array<float, EffectKey::kValues> values() const
    {
        return {hue, saturation, brightness, radius, amount, contrast, red, green, blue, opacity, angle};
    }
    void setValues(const std::array<float, EffectKey::kValues>& v)
    {
        hue = v[0], saturation = v[1], brightness = v[2], radius = v[3], amount = v[4], contrast = v[5];
        red = v[6], green = v[7], blue = v[8], opacity = v[9], angle = v[10];
    }
    friend bool operator==(const LayerEffect&, const LayerEffect&) = default;
};

// O efeito como fica no quadro `frameIndex`: keyframes interpolados e a fase dos animados resolvida (sem chaves no
// resultado). Determinístico: o mesmo quadro dá sempre os mesmos valores.
LayerEffect effectAt(const LayerEffect& effect, int frameIndex);
// Só as chaves no quadro (sem a fase dos animados): é o que a interface mostra e grava. Sem chaves = os valores do efeito.
std::array<float, EffectKey::kValues> keyedValuesAt(const LayerEffect& effect, int frameIndex);
QList<LayerEffect> effectsAt(const QList<LayerEffect>& effects, int frameIndex);
// O efeito muda de um quadro para outro (keyframes ou tipo animado)?
bool effectVaries(const LayerEffect& effect);

// Máscara da camada: usa a camada logo ABAIXO. Recorte = só aparece onde a camada-base (a primeira sem máscara abaixo)
// tem tinta; alfa/luminância = a camada de baixo vira máscara (alfa, ou brilho × alfa) e deixa de aparecer sozinha.
enum class LayerMask : quint8 { None = 0, Clip, Alpha, Luminance };

inline QString layerMaskName(LayerMask mask)
{
    switch (mask) {
    case LayerMask::None: return QStringLiteral("none");
    case LayerMask::Clip: return QStringLiteral("clip");
    case LayerMask::Alpha: return QStringLiteral("alpha");
    case LayerMask::Luminance: return QStringLiteral("luminance");
    }
    return QStringLiteral("none");
}

inline std::optional<LayerMask> layerMaskFromName(const QString& name)
{
    for (int i = 0; i <= int(LayerMask::Luminance); ++i)
        if (layerMaskName(LayerMask(i)) == name)
            return LayerMask(i);
    return std::nullopt;
}

// Propriedades de uma camada. O CONTEÚDO não fica aqui: vive nas células de cada quadro.
struct Layer {
    static constexpr int kMaxNameLength = 80;

    LayerId id = kInvalidLayerId;
    QString name;
    LayerKind kind = LayerKind::Character;
    bool visible = true;
    double opacity = 1.0; // 0..1
    bool locked = false;  // bloqueada: não aceita edição
    LayerBlend blend = LayerBlend::Normal;
    QList<LayerEffect> effects; // fase 5: cadeia não destrutiva, aplicada na ordem
    LayerMask mask = LayerMask::None;
    // Mega Update, Parte 1: camada de desenho (células por quadro) ou de mídia (uma imagem ou vídeo transformado, não
    // destrutivo). Camadas de mídia não têm células; efeitos, máscara, mesclagem, opacidade e bloqueio valem igual.
    LayerContent content = LayerContent::Drawing;
    MediaPlacement media; // só para Image/Video
    bool isMedia() const { return content != LayerContent::Drawing; }

    friend bool operator==(const Layer&, const Layer&) = default;
};

} // namespace flippad
