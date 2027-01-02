#include "app/EffectCatalog.h"
#include "domain/Language.h"

#include <cmath>

#include <QObject>

namespace flippad::effectui {

namespace {
using S = SliderControl::Scale;
using F = SliderControl::Format;

struct Info {
    EffectType type;
    const char* group;
    const char* shortLabel; // botões
    const char* label;
    const char* description;
};

// idiomas: textos desta tabela
const QList<Info>& infos()
{
    static const QList<Info> list = {
        {EffectType::HueSaturation, "Imagem", "Cor", "Matiz, saturação e brilho", "Gira as cores, deixa mais vivas ou apagadas, mais claras ou escuras."},
        {EffectType::Contrast, "Imagem", "Contraste", "Contraste", "Afasta (ou aproxima) os claros dos escuros."},
        {EffectType::ColorBalance, "Imagem", "Equilíbrio", "Equilíbrio de cor", "Puxa os meios-tons para o vermelho, o verde ou o azul."},
        {EffectType::Opacity, "Imagem", "Opacidade", "Opacidade", "Deixa a camada mais transparente (com chaves, aparece e some)."},
        {EffectType::GaussianBlur, "Imagem", "Desfoque", "Desfoque gaussiano", "Desfoque suave (com chaves, vira um desfoque animado)."},
        {EffectType::LensBlur, "Imagem", "Lente", "Desfoque de lente", "Desfoque redondo, como uma lente fora de foco."},
        {EffectType::Sharpen, "Imagem", "Nitidez", "Nitidez", "Realça as bordas."},
        {EffectType::Noise, "Imagem", "Ruído", "Ruído", "Pontinhos de cor sobre a tinta."},
        {EffectType::Grain, "Imagem", "Grão", "Grão", "Grão fino e parado sobre a tinta."},
        {EffectType::PaperTexture, "Artísticos", "Papel", "Textura de papel", "A tinta pega a textura do papel: escurece nos vales e falha nos picos."},
        {EffectType::PencilTexture, "Artísticos", "Lápis", "Textura de lápis", "O grão do papel interrompe os traços, como lápis."},
        {EffectType::Watercolor, "Artísticos", "Aquarela", "Aquarela", "Manchas suaves com pigmento acumulado nas bordas."},
        {EffectType::InkBleed, "Artísticos", "Tinta escorrida", "Tinta que escorre", "A tinta se espalha em fibras para fora do traço."},
        {EffectType::CartoonOutline, "Artísticos", "Contorno", "Contorno de desenho animado", "Um contorno em volta de tudo o que está na camada."},
        {EffectType::SoftGlow, "Artísticos", "Brilho", "Brilho suave", "Um brilho em volta das cores."},
        {EffectType::Sketch, "Artísticos", "Esboço", "Esboço", "Transforma as bordas em traços de lápis."},
        {EffectType::Halftone, "Artísticos", "Retícula", "Retícula (halftone)", "Pontos de impressão, como gibi antigo."},
        {EffectType::FilmGrain, "Artísticos", "Filme", "Grão de filme", "Grão que muda a cada quadro e uma leve oscilação de brilho."},
        {EffectType::ColorOffset, "Artísticos", "Deslocar cor", "Deslocamento de cor", "Separa o vermelho e o azul, como uma impressão desalinhada."},
        {EffectType::Pulse, "Animados", "Pulsar", "Brilho pulsante", "O brilho sobe e desce num ciclo."},
        {EffectType::ColorCycle, "Animados", "Ciclo de cor", "Ciclo de cor", "As cores dão a volta no círculo cromático."},
        {EffectType::Shake, "Animados", "Tremor", "Tremor", "A camada treme de leve a cada poucos quadros."},
        {EffectType::Flicker, "Animados", "Piscar", "Piscar", "A camada pisca, como uma luz falhando."},
        {EffectType::LineBoil, "Linha viva", "Linha viva", "Linha viva na camada", "A camada inteira treme como desenho animado (boil), sem mudar o desenho."},
    };
    return list;
}
// idiomas: fim

const Info* infoOf(EffectType t)
{
    for (const Info& i : infos())
        if (i.type == t)
            return &i;
    return nullptr;
}
} // namespace

QList<EffectType> types()
{
    QList<EffectType> out;
    for (const Info& i : infos())
        out << i.type;
    return out;
}

QStringList groups()
{
    QStringList out;
    for (const Info& i : infos())
        if (!out.contains(QString::fromUtf8(i.group)))
            out << QString::fromUtf8(i.group);
    return out;
}

QString group(EffectType type)
{
    const Info* i = infoOf(type);
    return i ? QString::fromUtf8(i->group) : QString();
}

QString label(EffectType type)
{
    const Info* i = infoOf(type);
    return i ? QObject::tr(i->label) : QString();
}

QString labelSource(EffectType type)
{
    const Info* i = infoOf(type);
    return i ? QString::fromUtf8(i->label) : QString();
}

QString shortLabel(EffectType type)
{
    const Info* i = infoOf(type);
    return i ? QCoreApplication::translate("EffectCatalog", i->shortLabel) : QString(); // ("Brilho" aqui é o efeito, não a claridade)
}

QString description(EffectType type)
{
    const Info* i = infoOf(type);
    return i ? QObject::tr(i->description) : QString();
}

LayerEffect defaults(EffectType type)
{
    LayerEffect e;
    e.type = type;
    switch (type) {
    case EffectType::HueSaturation: e.hue = 30; break;
    case EffectType::GaussianBlur: e.radius = 3; break;
    case EffectType::Noise: e.amount = 0.25f; break;
    case EffectType::Sharpen: e.amount = 1.0f; e.radius = 1.5f; break;
    case EffectType::LensBlur: e.radius = 6; break;
    case EffectType::Grain: e.amount = 0.35f; e.radius = 1.5f; break;
    case EffectType::Contrast: e.contrast = 0.3f; break;
    case EffectType::ColorBalance: e.red = 0.2f; e.blue = -0.1f; break;
    case EffectType::Opacity: e.opacity = 0.6f; break;
    case EffectType::PaperTexture: e.amount = 0.6f; e.radius = 1.f; break;
    case EffectType::PencilTexture: e.amount = 0.5f; e.radius = 1.f; break;
    case EffectType::Watercolor: e.radius = 6.f; e.amount = 0.6f; break;
    case EffectType::InkBleed: e.radius = 3.f; e.amount = 0.6f; break;
    case EffectType::CartoonOutline: e.radius = 4.f; break;
    case EffectType::SoftGlow: e.radius = 12.f; e.amount = 0.8f; break;
    case EffectType::Sketch: e.amount = 1.f; e.radius = 2.f; break;
    case EffectType::Halftone: e.radius = 8.f; e.angle = 45.f; break;
    case EffectType::FilmGrain: e.amount = 0.4f; e.radius = 1.2f; e.period = 1; break;
    case EffectType::ColorOffset: e.radius = 4.f; e.angle = 0.f; break;
    case EffectType::Pulse: e.radius = 14.f; e.amount = 1.f; e.period = 24; break;
    case EffectType::ColorCycle: e.hue = 0.f; e.period = 48; break;
    case EffectType::Shake: e.radius = 4.f; e.period = 2; break;
    case EffectType::Flicker: e.amount = 0.5f; e.period = 2; break;
    case EffectType::LineBoil:
        e.boil = StrokeAnimation::preset(LineAnimation::LineBoil);
        e.boil.mode = LineAnimation::Custom; // aqui os parâmetros são todos do usuário
        e.boil.amount = 0.6f;
        break;
    }
    return e;
}

QString summary(const LayerEffect& e)
{
    const auto pct = [](float v) { return QStringLiteral("%1%").arg(std::lround(v * 100)); };
    const auto px = [](float v) { return QStringLiteral("%1 px").arg(localNumber(v, 1)); };
    QString s;
    switch (e.type) {
    case EffectType::HueSaturation:
        s = QStringLiteral("%1° · %2 · %3").arg(std::lround(e.hue)).arg(pct(e.saturation), pct(e.brightness));
        break;
    case EffectType::GaussianBlur:
    case EffectType::LensBlur:
    case EffectType::CartoonOutline:
        s = px(e.radius);
        break;
    case EffectType::Noise:
    case EffectType::Flicker:
        s = pct(e.amount);
        break;
    case EffectType::Sharpen:
    case EffectType::Grain:
    case EffectType::Watercolor:
    case EffectType::InkBleed:
    case EffectType::SoftGlow:
    case EffectType::FilmGrain:
    case EffectType::Pulse:
        s = pct(e.amount) + QStringLiteral(" · ") + px(e.radius);
        break;
    case EffectType::PaperTexture:
    case EffectType::PencilTexture:
    case EffectType::Sketch:
        s = pct(e.amount);
        break;
    case EffectType::Contrast:
        s = pct(e.contrast);
        break;
    case EffectType::ColorBalance:
        s = QStringLiteral("R %1 · G %2 · B %3").arg(pct(e.red), pct(e.green), pct(e.blue));
        break;
    case EffectType::Opacity:
        s = pct(e.opacity);
        break;
    case EffectType::Halftone:
    case EffectType::ColorOffset:
        s = px(e.radius) + QStringLiteral(" · %1°").arg(std::lround(e.angle));
        break;
    case EffectType::ColorCycle:
        s = e.period == 1 ? say("volta em 1 quadro") : say("volta em %n quadros", e.period);
        break;
    case EffectType::Shake:
        s = px(e.radius);
        break;
    case EffectType::LineBoil:
        s = pct(e.boil.amount) + QStringLiteral(" · ") +
            (e.boil.every <= 0 ? say("parada") : e.boil.every == 1 ? say("a cada quadro") : say("a cada %n quadros", e.boil.every));
        break;
    }
    if (!e.keys.isEmpty())
        s += QStringLiteral(" · ") + (e.keys.size() == 1 ? say("1 chave") : say("%n chaves", int(e.keys.size())));
    return s;
}

// idiomas: textos desta tabela
QList<Control> controls(EffectType type)
{
    const auto c = [](const char* key, const char* label, double from, double to, S scale, F format) {
        return Control{QString::fromLatin1(key), QString::fromUtf8(label), from, to, scale, format}; // (o SliderControl traduz)
    };
    switch (type) {
    case EffectType::HueSaturation:
        return {c("hue", "Matiz", -180, 180, S::Linear, F::Degrees), c("saturation", "Saturação", -1, 1, S::Linear, F::Percent),
                c("brightness", "Brilho", -1, 1, S::Linear, F::Percent)};
    case EffectType::GaussianBlur: return {c("radius", "Raio", 0.5, 100, S::Logarithmic, F::Pixels)};
    case EffectType::Noise: return {c("amount", "Quantidade", 0, 1, S::Linear, F::Percent)};
    case EffectType::Sharpen:
        return {c("amount", "Intensidade", 0, 5, S::Linear, F::Percent), c("radius", "Raio", 0.5, 10, S::Logarithmic, F::Pixels)};
    case EffectType::LensBlur: return {c("radius", "Raio", 1, 40, S::Linear, F::Pixels)};
    case EffectType::Grain:
        return {c("amount", "Quantidade", 0, 1, S::Linear, F::Percent), c("radius", "Tamanho do grão", 0.5, 8, S::Linear, F::Pixels)};
    case EffectType::Contrast: return {c("contrast", "Contraste", -1, 1, S::Linear, F::Signed)};
    case EffectType::ColorBalance:
        return {c("red", "Ciano ↔ vermelho", -1, 1, S::Linear, F::Signed), c("green", "Magenta ↔ verde", -1, 1, S::Linear, F::Signed),
                c("blue", "Amarelo ↔ azul", -1, 1, S::Linear, F::Signed)};
    case EffectType::Opacity: return {c("opacity", "Opacidade", 0, 1, S::Linear, F::Percent)};
    case EffectType::PaperTexture:
    case EffectType::PencilTexture:
        return {c("amount", "Intensidade", 0, 1, S::Linear, F::Percent), c("radius", "Escala da textura", 0.5, 4, S::Linear, F::Percent)};
    case EffectType::Watercolor:
        return {c("radius", "Espalhar", 1, 30, S::Linear, F::Pixels), c("amount", "Pigmento nas bordas", 0, 1, S::Linear, F::Percent)};
    case EffectType::InkBleed:
        return {c("radius", "Espalhar", 0.5, 12, S::Linear, F::Pixels), c("amount", "Fibras", 0, 1, S::Linear, F::Percent)};
    case EffectType::CartoonOutline: return {c("radius", "Espessura", 0.5, 20, S::Linear, F::Pixels)};
    case EffectType::SoftGlow:
        return {c("radius", "Raio", 1, 60, S::Linear, F::Pixels), c("amount", "Intensidade", 0, 2, S::Linear, F::Percent)};
    case EffectType::Sketch:
        return {c("amount", "Mistura", 0, 1, S::Linear, F::Percent), c("radius", "Espessura do traço", 1, 8, S::Linear, F::Pixels)};
    case EffectType::Halftone:
        return {c("radius", "Tamanho do ponto", 2, 40, S::Linear, F::Pixels), c("angle", "Ângulo da grade", 0, 180, S::Linear, F::Degrees)};
    case EffectType::FilmGrain:
        return {c("amount", "Quantidade", 0, 1, S::Linear, F::Percent), c("radius", "Tamanho do grão", 0.5, 6, S::Linear, F::Pixels),
                c("period", "Troca o grão", 1, 12, S::Linear, F::Frames)};
    case EffectType::ColorOffset:
        return {c("radius", "Distância", 0.5, 20, S::Linear, F::Pixels), c("angle", "Direção", 0, 360, S::Linear, F::Degrees)};
    case EffectType::Pulse:
        return {c("radius", "Raio", 1, 60, S::Linear, F::Pixels), c("amount", "Brilho máximo", 0, 2, S::Linear, F::Percent),
                c("period", "Ciclo (quadros)", 2, 96, S::Linear, F::Integer)};
    case EffectType::ColorCycle:
        return {c("hue", "Começa em", -180, 180, S::Linear, F::Degrees), c("period", "Volta completa (quadros)", 2, 240, S::Linear, F::Integer)};
    case EffectType::Shake:
        return {c("radius", "Amplitude", 0.5, 30, S::Linear, F::Pixels), c("period", "Treme", 1, 12, S::Linear, F::Frames)};
    case EffectType::Flicker:
        return {c("amount", "Intensidade", 0, 1, S::Linear, F::Percent), c("period", "Pisca", 1, 12, S::Linear, F::Frames)};
    case EffectType::LineBoil:
        return {c("boil.amount", "Intensidade (Boil Amount)", 0, 1, S::Linear, F::Percent),
                c("boil.every", "Frequência", 0, 12, S::Linear, F::Frames),
                c("boil.position", "Variação de posição", 0, 1, S::Linear, F::Percent),
                c("boil.edge", "Irregularidade das bordas", 0, 1, S::Linear, F::Percent),
                c("boil.line", "Variação de espessura", 0, 1, S::Linear, F::Percent),
                c("boil.randomness", "Aleatoriedade", 0, 1, S::Linear, F::Percent),
                c("boil.stability", "Estabilidade", 0, 1, S::Linear, F::Percent),
                c("boil.speed", "Velocidade da passagem", 0, 1, S::Linear, F::Percent)};
    }
    return {};
}
// idiomas: fim

namespace {
float StrokeAnimation::*boilField(const QString& key)
{
    if (key == QLatin1String("boil.amount")) return &StrokeAnimation::amount;
    if (key == QLatin1String("boil.position")) return &StrokeAnimation::position;
    if (key == QLatin1String("boil.edge")) return &StrokeAnimation::edge;
    if (key == QLatin1String("boil.line")) return &StrokeAnimation::line;
    if (key == QLatin1String("boil.randomness")) return &StrokeAnimation::randomness;
    if (key == QLatin1String("boil.stability")) return &StrokeAnimation::stability;
    if (key == QLatin1String("boil.speed")) return &StrokeAnimation::speed;
    return nullptr;
}

float LayerEffect::*plainField(const QString& key)
{
    if (key == QLatin1String("hue")) return &LayerEffect::hue;
    if (key == QLatin1String("saturation")) return &LayerEffect::saturation;
    if (key == QLatin1String("brightness")) return &LayerEffect::brightness;
    if (key == QLatin1String("radius")) return &LayerEffect::radius;
    if (key == QLatin1String("amount")) return &LayerEffect::amount;
    if (key == QLatin1String("contrast")) return &LayerEffect::contrast;
    if (key == QLatin1String("red")) return &LayerEffect::red;
    if (key == QLatin1String("green")) return &LayerEffect::green;
    if (key == QLatin1String("blue")) return &LayerEffect::blue;
    if (key == QLatin1String("opacity")) return &LayerEffect::opacity;
    if (key == QLatin1String("angle")) return &LayerEffect::angle;
    return nullptr;
}
} // namespace

double value(const LayerEffect& e, const QString& key)
{
    if (key == QLatin1String("period"))
        return e.period;
    if (key == QLatin1String("boil.every"))
        return e.boil.every;
    if (float StrokeAnimation::*f = boilField(key))
        return double(e.boil.*f);
    if (float LayerEffect::*f = plainField(key))
        return double(e.*f);
    return 0;
}

void setValue(LayerEffect& e, const QString& key, double v)
{
    if (key == QLatin1String("period"))
        e.period = std::clamp(int(std::lround(v)), 1, LayerEffect::kMaxPeriod);
    else if (key == QLatin1String("boil.every"))
        e.boil.every = std::clamp(int(std::lround(v)), 0, StrokeAnimation::kMaxEvery);
    else if (float StrokeAnimation::*f = boilField(key))
        e.boil.*f = float(v);
    else if (float LayerEffect::*f = plainField(key))
        e.*f = float(v);
}

} // namespace flippad::effectui
