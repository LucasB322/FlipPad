#include "brushes/BrushPreset.h"

#include <cmath>

#include <QJsonValue>

#include "domain/BrushJson.h"

namespace flippad::brushjson {

namespace {
const char* const kShapes[] = {"round", "square", "chisel", "grain"};

bool number(const QJsonObject& o, const char* key, double lo, double hi, float* out, QString* error)
{
    const QJsonValue v = o.value(QLatin1String(key));
    if (v.isUndefined())
        return true; // ausente: fica o padrão
    if (!v.isDouble() || !std::isfinite(v.toDouble()) || v.toDouble() < lo || v.toDouble() > hi) {
        if (error)
            *error = QStringLiteral("\"%1\" fora da faixa %2..%3").arg(QLatin1String(key)).arg(lo).arg(hi);
        return false;
    }
    *out = float(v.toDouble());
    return true;
}
} // namespace

QJsonObject toJson(const BrushPreset& p)
{
    const BrushSettings& b = p.settings;
    QJsonObject o;
    o["id"] = p.id;
    o["name"] = p.name;
    o["category"] = p.category;
    o["kind"] = p.kind == BrushPreset::Kind::Smudge ? QStringLiteral("smudge") : QStringLiteral("paint");
    o["engine"] = b.engine == BrushEngine::Dab ? QStringLiteral("dab") : QStringLiteral("classic");
    o["shape"] = QString::fromLatin1(kShapes[int(b.shape)]);
    o["size"] = double(b.width);
    o["opacity"] = double(b.opacity);
    o["hardness"] = double(b.hardness);
    o["spacing"] = double(b.spacing);
    o["angle"] = double(b.angle);
    o["roundness"] = double(b.roundness);
    o["pressure"] = b.pressureSensitive;
    o["pressureSize"] = double(b.pressureSize);
    o["pressureOpacity"] = double(b.pressureOpacity);
    o["tiltAngle"] = b.tiltAngle;
    o["tiltSize"] = double(b.tiltSize);
    o["grain"] = double(b.grain);
    o["strength"] = double(b.strength);
    o["stabilization"] = double(p.stabilization);
    if (!p.description.isEmpty())
        o["description"] = p.description;
    brushv3::write(b, o); // Mega Update, Parte 2: os campos novos (só os que diferem do padrão)
    if (!p.tipData.isEmpty())
        o["tipData"] = QString::fromLatin1(p.tipData.toBase64());
    return o;
}

std::optional<BrushPreset> fromJson(const QJsonObject& o, QString* error)
{
    BrushPreset p;
    const auto text = [&](const char* key, int maxLen, QString* out) {
        const QJsonValue v = o.value(QLatin1String(key));
        if (!v.isString() || v.toString().trimmed().isEmpty()) {
            if (error)
                *error = QStringLiteral("\"%1\" ausente ou vazio").arg(QLatin1String(key));
            return false;
        }
        *out = v.toString().trimmed().left(maxLen);
        return true;
    };
    if (!text("id", 64, &p.id) || !text("name", 60, &p.name) || !text("category", 40, &p.category))
        return std::nullopt;
    const QString kind = o.value(QLatin1String("kind")).toString(QStringLiteral("paint"));
    if (kind != QLatin1String("paint") && kind != QLatin1String("smudge")) {
        if (error)
            *error = QStringLiteral("tipo de pincel desconhecido \"%1\"").arg(kind);
        return std::nullopt;
    }
    p.kind = kind == QLatin1String("smudge") ? BrushPreset::Kind::Smudge : BrushPreset::Kind::Paint;
    BrushSettings& b = p.settings;
    const QString engine = o.value(QLatin1String("engine")).toString(QStringLiteral("dab"));
    if (engine != QLatin1String("dab") && engine != QLatin1String("classic")) {
        if (error)
            *error = QStringLiteral("motor desconhecido \"%1\"").arg(engine);
        return std::nullopt;
    }
    b.engine = engine == QLatin1String("dab") ? BrushEngine::Dab : BrushEngine::Classic;
    const QString shape = o.value(QLatin1String("shape")).toString(QStringLiteral("round"));
    int shapeIndex = -1;
    for (int i = 0; i < 4; ++i)
        if (shape == QLatin1String(kShapes[i]))
            shapeIndex = i;
    if (shapeIndex < 0) {
        if (error)
            *error = QStringLiteral("formato desconhecido \"%1\"").arg(shape);
        return std::nullopt;
    }
    b.shape = BrushShape(shapeIndex);
    float stab = 0.f;
    if (!number(o, "size", 1.0, double(BrushSettings::kMaxUiWidth), &b.width, error) || !number(o, "opacity", 0.0, 1.0, &b.opacity, error) ||
        !number(o, "hardness", 0.0, 1.0, &b.hardness, error) || !number(o, "spacing", 0.01, 2.0, &b.spacing, error) ||
        !number(o, "angle", -360.0, 360.0, &b.angle, error) ||
        !number(o, "roundness", double(BrushSettings::kMinRoundness), 1.0, &b.roundness, error) ||
        !number(o, "pressureSize", 0.0, 1.0, &b.pressureSize, error) || !number(o, "pressureOpacity", 0.0, 1.0, &b.pressureOpacity, error) ||
        !number(o, "tiltSize", 0.0, 2.0, &b.tiltSize, error) || !number(o, "grain", 0.0, 1.0, &b.grain, error) ||
        !number(o, "strength", 0.0, 1.0, &b.strength, error) || !number(o, "stabilization", 0.0, 1.0, &stab, error))
        return std::nullopt;
    p.stabilization = stab;
    const QJsonValue pressure = o.value(QLatin1String("pressure"));
    if (pressure.isBool())
        b.pressureSensitive = pressure.toBool();
    const QJsonValue tilt = o.value(QLatin1String("tiltAngle"));
    if (tilt.isBool())
        b.tiltAngle = tilt.toBool();
    if (!brushv3::read(o, &b, error))
        return std::nullopt;
    if (o.contains(QLatin1String("description")))
        p.description = o.value(QLatin1String("description")).toString().left(200);
    if (o.contains(QLatin1String("tipData"))) {
        const QJsonValue v = o.value(QLatin1String("tipData"));
        const QByteArray data = QByteArray::fromBase64(v.toString().toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
        if (!v.isString() || data.isEmpty() || data.size() > 1024 * 1024) {
            if (error)
                *error = QStringLiteral("a ponta de imagem do pincel está danificada");
            return std::nullopt;
        }
        p.tipData = data;
    }
    if (p.kind == BrushPreset::Kind::Smudge)
        b.engine = BrushEngine::Dab; // a mistura é sempre por carimbos
    return p;
}

} // namespace flippad::brushjson
