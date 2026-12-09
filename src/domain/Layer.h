#pragma once
#include <optional>

#include <QList>
#include <QString>

#include "domain/Ids.h"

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
enum class EffectType : quint8 { HueSaturation = 0, GaussianBlur, Noise, Sharpen, LensBlur };

inline QString effectTypeName(EffectType type)
{
    switch (type) {
    case EffectType::HueSaturation: return QStringLiteral("hsb");
    case EffectType::GaussianBlur: return QStringLiteral("gaussian");
    case EffectType::Noise: return QStringLiteral("noise");
    case EffectType::Sharpen: return QStringLiteral("sharpen");
    case EffectType::LensBlur: return QStringLiteral("lens");
    }
    return QStringLiteral("hsb");
}

inline std::optional<EffectType> effectTypeFromName(const QString& name)
{
    for (int i = 0; i <= int(EffectType::LensBlur); ++i)
        if (effectTypeName(EffectType(i)) == name)
            return EffectType(i);
    return std::nullopt;
}

// Parâmetros de todos os efeitos num só valor (cada tipo usa os seus). Faixas: hue -180..180 (graus); saturation e
// brightness -1..1; radius 0.5..100 px (lente: 1..40); amount 0..1 (ruído) ou 0..5 (nitidez); seed qualquer.
struct LayerEffect {
    static constexpr int kMaxPerLayer = 16;
    EffectType type = EffectType::HueSaturation;
    bool enabled = true;
    float hue = 0.f;
    float saturation = 0.f;
    float brightness = 0.f;
    float radius = 2.f;
    float amount = 0.5f;
    bool monochrome = true;
    quint32 seed = 1;
    friend bool operator==(const LayerEffect&, const LayerEffect&) = default;
};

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

    friend bool operator==(const Layer&, const Layer&) = default;
};

} // namespace flippad
