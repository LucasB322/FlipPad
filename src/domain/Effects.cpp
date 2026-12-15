#include "domain/Effects.h"

#include <algorithm>
#include <cmath>

#include <QJsonArray>

#include "domain/BrushJson.h"

namespace flippad {

namespace {
constexpr double kTau = 6.28318530717958647692;

bool isNew(EffectType t)
{
    return int(t) > int(EffectType::LensBlur);
}
} // namespace

namespace effects {

const QList<Field>& fields()
{
    static const QList<Field> list = {
        {"hue", &LayerEffect::hue, -360.f, 360.f},         {"saturation", &LayerEffect::saturation, -1.f, 1.f},
        {"brightness", &LayerEffect::brightness, -1.f, 1.f}, {"radius", &LayerEffect::radius, 0.5f, 100.f},
        {"amount", &LayerEffect::amount, 0.f, 5.f},         {"contrast", &LayerEffect::contrast, -1.f, 1.f},
        {"red", &LayerEffect::red, -1.f, 1.f},              {"green", &LayerEffect::green, -1.f, 1.f},
        {"blue", &LayerEffect::blue, -1.f, 1.f},            {"opacity", &LayerEffect::opacity, 0.f, 1.f},
        {"angle", &LayerEffect::angle, 0.f, 360.f},
    };
    return list;
}

QList<Field> fieldsOf(EffectType type)
{
    QStringList keys;
    switch (type) {
    case EffectType::HueSaturation: keys = {"hue", "saturation", "brightness"}; break;
    case EffectType::GaussianBlur:
    case EffectType::LensBlur: keys = {"radius"}; break;
    case EffectType::Noise: keys = {"amount"}; break;
    case EffectType::Sharpen: keys = {"amount", "radius"}; break;
    case EffectType::Grain:
    case EffectType::PaperTexture:
    case EffectType::PencilTexture:
    case EffectType::Watercolor:
    case EffectType::InkBleed:
    case EffectType::SoftGlow:
    case EffectType::Sketch:
    case EffectType::FilmGrain:
    case EffectType::Pulse: keys = {"amount", "radius"}; break;
    case EffectType::Contrast: keys = {"contrast"}; break;
    case EffectType::ColorBalance: keys = {"red", "green", "blue"}; break;
    case EffectType::Opacity: keys = {"opacity"}; break;
    case EffectType::CartoonOutline: keys = {"radius"}; break;
    case EffectType::Halftone:
    case EffectType::ColorOffset: keys = {"radius", "angle"}; break;
    case EffectType::ColorCycle: keys = {"hue"}; break;
    case EffectType::Shake: keys = {"radius"}; break;
    case EffectType::Flicker: keys = {"amount"}; break;
    case EffectType::LineBoil: break;
    }
    QList<Field> out;
    for (const Field& f : fields())
        if (keys.contains(QLatin1String(f.key)))
            out << f;
    return out;
}

bool usesPeriod(EffectType t)
{
    return t == EffectType::FilmGrain || t == EffectType::Pulse || t == EffectType::ColorCycle || t == EffectType::Shake ||
           t == EffectType::Flicker;
}

bool usesSeed(EffectType t)
{
    return t == EffectType::Noise || t == EffectType::Grain || t == EffectType::InkBleed || t == EffectType::FilmGrain ||
           t == EffectType::Shake || t == EffectType::Flicker || t == EffectType::Watercolor;
}

bool usesColor(EffectType t)
{
    return t == EffectType::CartoonOutline;
}

bool animated(EffectType t)
{
    return usesPeriod(t) || t == EffectType::LineBoil;
}

namespace {
QString easeName(EffectKey::Ease e)
{
    return e == EffectKey::Ease::Linear ? QStringLiteral("linear") : e == EffectKey::Ease::Hold ? QStringLiteral("hold") : QStringLiteral("smooth");
}

bool fail(QString* error, const QString& why)
{
    if (error)
        *error = why;
    return false;
}
} // namespace

void writeExtras(const LayerEffect& e, QJsonObject& o)
{
    if (isNew(e.type)) {
        for (const Field& f : fieldsOf(e.type))
            o[QLatin1String(f.key)] = double(e.*(f.member));
        if (usesPeriod(e.type))
            o["period"] = e.period;
        if (usesSeed(e.type))
            o["seed"] = qint64(e.seed);
        if (usesColor(e.type))
            o["color"] = QStringLiteral("#%1").arg(e.color & 0xffffffu, 6, 16, QLatin1Char('0'));
        if (e.type == EffectType::LineBoil) {
            BrushSettings carrier; // o mesmo JSON da linha viva dos pincéis
            carrier.animation = e.boil;
            QJsonObject anim;
            brushv3::write(carrier, anim);
            if (anim.contains(QLatin1String("anim")))
                o["boil"] = anim.value(QLatin1String("anim"));
        }
    }
    if (!e.keys.isEmpty()) {
        QJsonArray keys;
        for (const EffectKey& k : e.keys) {
            QJsonObject ko;
            ko["frame"] = k.frame;
            ko["ease"] = easeName(k.ease);
            QJsonArray v;
            for (float x : k.values)
                v.append(double(x));
            ko["values"] = v;
            keys.append(ko);
        }
        o["keys"] = keys;
    }
}

bool readExtras(const QJsonObject& o, LayerEffect* e, QString* error)
{
    if (isNew(e->type)) {
        for (const Field& f : fieldsOf(e->type)) {
            const QJsonValue v = o.value(QLatin1String(f.key));
            if (v.isUndefined())
                continue;
            if (!v.isDouble() || !std::isfinite(v.toDouble()) || v.toDouble() < f.min || v.toDouble() > f.max)
                return fail(error, QStringLiteral("\"%1\" fora da faixa %2..%3").arg(QLatin1String(f.key)).arg(f.min).arg(f.max));
            e->*(f.member) = float(v.toDouble());
        }
        if (o.contains(QLatin1String("period"))) {
            const QJsonValue v = o.value(QLatin1String("period"));
            if (!v.isDouble() || v.toDouble() < 1 || v.toDouble() > LayerEffect::kMaxPeriod)
                return fail(error, QStringLiteral("\"period\" fora da faixa 1..%1").arg(LayerEffect::kMaxPeriod));
            e->period = int(v.toDouble());
        }
        if (o.contains(QLatin1String("seed"))) {
            const QJsonValue v = o.value(QLatin1String("seed"));
            if (!v.isDouble() || v.toDouble() < 0 || v.toDouble() > 4294967295.0)
                return fail(error, QStringLiteral("\"seed\" inválida"));
            e->seed = quint32(v.toDouble());
        }
        if (o.contains(QLatin1String("color"))) {
            const QString c = o.value(QLatin1String("color")).toString();
            bool ok = false;
            const uint rgb = c.startsWith(QLatin1Char('#')) && c.size() == 7 ? c.mid(1).toUInt(&ok, 16) : 0;
            if (!ok)
                return fail(error, QStringLiteral("\"color\" deveria ser #rrggbb"));
            e->color = 0xff000000u | rgb;
        }
        if (o.contains(QLatin1String("boil"))) {
            QJsonObject carrier;
            carrier["anim"] = o.value(QLatin1String("boil"));
            BrushSettings b;
            if (!brushv3::read(carrier, &b, error))
                return false;
            e->boil = b.animation;
        }
    }
    if (o.contains(QLatin1String("keys"))) {
        const QJsonValue kv = o.value(QLatin1String("keys"));
        if (!kv.isArray() || kv.toArray().size() > LayerEffect::kMaxKeys)
            return fail(error, QStringLiteral("\"keys\" deveria ser uma lista de até %1 chaves").arg(LayerEffect::kMaxKeys));
        int last = -1;
        for (const QJsonValue& item : kv.toArray()) {
            const QJsonObject ko = item.toObject();
            EffectKey k;
            const QJsonValue fv = ko.value(QLatin1String("frame"));
            if (!fv.isDouble() || fv.toDouble() < 0 || fv.toDouble() > 1e6 || int(fv.toDouble()) <= last)
                return fail(error, QStringLiteral("chave de efeito com quadro inválido (as chaves vêm em ordem, sem repetir)"));
            k.frame = int(fv.toDouble());
            last = k.frame;
            const QString ease = ko.value(QLatin1String("ease")).toString();
            k.ease = ease == QLatin1String("linear") ? EffectKey::Ease::Linear
                     : ease == QLatin1String("hold") ? EffectKey::Ease::Hold
                                                     : EffectKey::Ease::Smooth;
            const QJsonArray values = ko.value(QLatin1String("values")).toArray();
            if (values.size() != EffectKey::kValues)
                return fail(error, QStringLiteral("chave de efeito deveria ter %1 valores").arg(EffectKey::kValues));
            for (int i = 0; i < EffectKey::kValues; ++i) {
                const Field& f = fields()[i];
                const double v = values.at(i).toDouble(std::nan(""));
                if (!std::isfinite(v) || v < f.min || v > f.max)
                    return fail(error, QStringLiteral("valor \"%1\" de uma chave fora da faixa").arg(QLatin1String(f.key)));
                k.values[size_t(i)] = float(v);
            }
            e->keys.append(k);
        }
    }
    return true;
}

} // namespace effects

std::array<float, EffectKey::kValues> keyedValuesAt(const LayerEffect& effect, int frameIndex)
{
    const QList<EffectKey>& keys = effect.keys;
    if (keys.isEmpty())
        return effect.values();
    const int f = std::max(0, frameIndex);
    if (f <= keys.first().frame)
        return keys.first().values;
    if (f >= keys.last().frame)
        return keys.last().values;
    for (qsizetype i = 0; i + 1 < keys.size(); ++i) {
        const EffectKey& a = keys[i];
        const EffectKey& b = keys[i + 1];
        if (f < a.frame || f >= b.frame)
            continue;
        float t = float(f - a.frame) / float(b.frame - a.frame);
        if (a.ease == EffectKey::Ease::Hold)
            t = 0.f;
        else if (a.ease == EffectKey::Ease::Smooth)
            t = t * t * (3.f - 2.f * t);
        std::array<float, EffectKey::kValues> v;
        for (int k = 0; k < EffectKey::kValues; ++k)
            v[size_t(k)] = a.values[size_t(k)] + (b.values[size_t(k)] - a.values[size_t(k)]) * t;
        return v;
    }
    return keys.last().values;
}

LayerEffect effectAt(const LayerEffect& effect, int frameIndex)
{
    LayerEffect out = effect;
    out.keys.clear();
    out.time = -1;
    const int f = std::max(0, frameIndex);
    if (!effect.keys.isEmpty())
        out.setValues(keyedValuesAt(effect, f));
    const int period = std::clamp(effect.period, 1, LayerEffect::kMaxPeriod);
    switch (effect.type) {
    case EffectType::Pulse: // o brilho sobe e desce num ciclo de `period` quadros
        out.amount = float(double(out.amount) * (0.5 + 0.5 * std::sin(kTau * double(f % period) / double(period))));
        out.amount = std::round(out.amount * 1024.f) / 1024.f;
        break;
    case EffectType::ColorCycle: // a cor dá a volta no círculo a cada `period` quadros
        out.hue = std::fmod(out.hue + 360.f * float(f % period) / float(period) + 720.f, 360.f);
        if (out.hue > 180.f)
            out.hue -= 360.f;
        break;
    case EffectType::Shake:
    case EffectType::Flicker:
    case EffectType::FilmGrain:
        out.time = f / period; // uma mudança a cada `period` quadros
        break;
    case EffectType::LineBoil:
        out.time = effect.boil.canonicalFrame(f);
        break;
    default:
        break;
    }
    return out;
}

QList<LayerEffect> effectsAt(const QList<LayerEffect>& effects, int frameIndex)
{
    QList<LayerEffect> out;
    out.reserve(effects.size());
    for (const LayerEffect& e : effects)
        out.append(effectAt(e, frameIndex));
    return out;
}

bool effectVaries(const LayerEffect& effect)
{
    return effect.enabled && (!effect.keys.isEmpty() || effects::animated(effect.type));
}

} // namespace flippad
