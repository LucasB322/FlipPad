#include "domain/BrushJson.h"

#include <cmath>

#include <QJsonArray>
#include <QJsonValue>

namespace flippad::brushv3 {

void write(const BrushSettings& b, QJsonObject& o)
{
    if (b.hasDefaultV3())
        return;
    const BrushSettings d;
    const auto num = [&](const char* key, float v, float def) {
        if (v != def)
            o[QLatin1String(key)] = double(v);
    };
    num("scatter", b.scatter, d.scatter);
    num("sizeJitter", b.sizeJitter, d.sizeJitter);
    num("opacityJitter", b.opacityJitter, d.opacityJitter);
    num("angleJitter", b.angleJitter, d.angleJitter);
    num("speedSize", b.speedSize, d.speedSize);
    num("taperStart", b.taperStart, d.taperStart);
    num("taperEnd", b.taperEnd, d.taperEnd);
    num("flow", b.flow, d.flow);
    num("pressureGrain", b.pressureGrain, d.pressureGrain);
    num("pressureScatter", b.pressureScatter, d.pressureScatter);
    num("pressureRoundness", b.pressureRoundness, d.pressureRoundness);
    num("grainScale", b.grainScale, d.grainScale);
    if (b.followPath)
        o["followPath"] = true;
    if (b.blob)
        o["blob"] = true;
    if (!b.tip.isEmpty())
        o["tip"] = b.tip;
    if (b.pressureCurve != d.pressureCurve)
        o["pressureCurve"] = QJsonArray{double(b.pressureCurve[0]), double(b.pressureCurve[1]), double(b.pressureCurve[2]),
                                        double(b.pressureCurve[3])};
    if (b.animation != d.animation) {
        const StrokeAnimation& a = b.animation;
        QJsonObject anim;
        anim["mode"] = lineAnimationName(a.mode);
        anim["amount"] = double(a.amount);
        anim["every"] = a.every;
        anim["line"] = double(a.line);
        anim["position"] = double(a.position);
        anim["edge"] = double(a.edge);
        anim["randomness"] = double(a.randomness);
        anim["stability"] = double(a.stability);
        anim["speed"] = double(a.speed);
        anim["seed"] = double(a.seed);
        o["anim"] = anim;
    }
}

namespace {
bool fail(QString* error, const QString& why)
{
    if (error)
        *error = why;
    return false;
}

bool number(const QJsonObject& o, const char* key, double lo, double hi, float* out, QString* error)
{
    const QJsonValue v = o.value(QLatin1String(key));
    if (v.isUndefined())
        return true;
    if (!v.isDouble() || !std::isfinite(v.toDouble()) || v.toDouble() < lo || v.toDouble() > hi)
        return fail(error, QStringLiteral("\"%1\" fora da faixa %2..%3").arg(QLatin1String(key)).arg(lo).arg(hi));
    *out = float(v.toDouble());
    return true;
}

bool boolean(const QJsonObject& o, const char* key, bool* out, QString* error)
{
    const QJsonValue v = o.value(QLatin1String(key));
    if (v.isUndefined())
        return true;
    if (!v.isBool())
        return fail(error, QStringLiteral("\"%1\" deveria ser verdadeiro ou falso").arg(QLatin1String(key)));
    *out = v.toBool();
    return true;
}
} // namespace

bool read(const QJsonObject& o, BrushSettings* b, QString* error)
{
    if (!number(o, "scatter", 0.0, BrushSettings::kMaxScatter, &b->scatter, error) || !number(o, "sizeJitter", 0.0, 1.0, &b->sizeJitter, error) ||
        !number(o, "opacityJitter", 0.0, 1.0, &b->opacityJitter, error) || !number(o, "angleJitter", 0.0, 1.0, &b->angleJitter, error) ||
        !number(o, "speedSize", -1.0, 1.0, &b->speedSize, error) ||
        !number(o, "taperStart", 0.0, BrushSettings::kMaxTaper, &b->taperStart, error) ||
        !number(o, "taperEnd", 0.0, BrushSettings::kMaxTaper, &b->taperEnd, error) || !number(o, "flow", 0.01, 1.0, &b->flow, error) ||
        !number(o, "pressureGrain", 0.0, 1.0, &b->pressureGrain, error) ||
        !number(o, "pressureScatter", 0.0, 1.0, &b->pressureScatter, error) ||
        !number(o, "pressureRoundness", 0.0, 1.0, &b->pressureRoundness, error) ||
        !number(o, "grainScale", 0.25, 4.0, &b->grainScale, error) || !boolean(o, "followPath", &b->followPath, error) ||
        !boolean(o, "blob", &b->blob, error))
        return false;
    if (o.contains(QLatin1String("tip"))) {
        const QJsonValue v = o.value(QLatin1String("tip"));
        if (!v.isString() || v.toString().size() > 96)
            return fail(error, QStringLiteral("\"tip\" inválido"));
        b->tip = v.toString();
    }
    if (o.contains(QLatin1String("pressureCurve"))) {
        const QJsonValue v = o.value(QLatin1String("pressureCurve"));
        if (!v.isArray() || v.toArray().size() != 4)
            return fail(error, QStringLiteral("\"pressureCurve\" deveria ter 4 números"));
        const QJsonArray a = v.toArray();
        for (int i = 0; i < 4; ++i) {
            if (!a.at(i).isDouble() || a.at(i).toDouble() < 0.0 || a.at(i).toDouble() > 1.0)
                return fail(error, QStringLiteral("curva de pressão fora de 0..1"));
            b->pressureCurve[size_t(i)] = float(a.at(i).toDouble());
        }
    }
    if (o.contains(QLatin1String("anim"))) {
        const QJsonValue v = o.value(QLatin1String("anim"));
        if (!v.isObject())
            return fail(error, QStringLiteral("\"anim\" deveria ser um objeto"));
        const QJsonObject ao = v.toObject();
        StrokeAnimation a;
        if (!lineAnimationFromName(ao.value(QLatin1String("mode")).toString(), &a.mode))
            return fail(error, QStringLiteral("modo de linha viva desconhecido \"%1\"").arg(ao.value(QLatin1String("mode")).toString()));
        float every = float(a.every), seed = 0.f;
        if (!number(ao, "amount", 0.0, 1.0, &a.amount, error) || !number(ao, "every", 0.0, StrokeAnimation::kMaxEvery, &every, error) ||
            !number(ao, "line", 0.0, 1.0, &a.line, error) || !number(ao, "position", 0.0, 1.0, &a.position, error) ||
            !number(ao, "edge", 0.0, 1.0, &a.edge, error) || !number(ao, "randomness", 0.0, 1.0, &a.randomness, error) ||
            !number(ao, "stability", 0.0, 1.0, &a.stability, error) || !number(ao, "speed", 0.0, 1.0, &a.speed, error))
            return false;
        a.every = int(std::lround(every));
        const QJsonValue sv = ao.value(QLatin1String("seed"));
        if (!sv.isUndefined()) {
            if (!sv.isDouble() || sv.toDouble() < 0.0 || sv.toDouble() > 4294967295.0)
                return fail(error, QStringLiteral("semente da linha viva inválida"));
            a.seed = quint32(sv.toDouble());
        }
        Q_UNUSED(seed);
        b->animation = a;
    }
    return true;
}

} // namespace flippad::brushv3
