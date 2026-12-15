#include <optional>
#include <algorithm>
#include <utility>

#include "persistence/ProjectSerializer.h"
#include "domain/BrushJson.h"
#include "domain/Effects.h"
#include "persistence/ProjectContainer.h"

#include <cmath>
#include <cstring>
#include <map>

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QSaveFile>
#include <cstdio>
#include <QSet>
#include <QtEndian>

namespace flippad {
namespace {

constexpr int kFloatsPerPoint = 5;
constexpr qint64 kMaxExactJsonInt = 9007199254740992LL; // 2^53: o JSON usa double

// ---------------------------------------------------------------------- pontos (binário)
QByteArray encodePoints(const QList<StrokePoint>& points)
{
    QByteArray bytes;
    bytes.resize(points.size() * kFloatsPerPoint * 4);
    char* out = bytes.data();
    for (const StrokePoint& p : points) {
        const float values[kFloatsPerPoint] = {p.x, p.y, p.pressure, p.tiltX, p.tiltY};
        for (float v : values) {
            quint32 bits;
            std::memcpy(&bits, &v, 4);
            bits = qToLittleEndian(bits); // o arquivo é sempre little-endian
            std::memcpy(out, &bits, 4);
            out += 4;
        }
    }
    return bytes.toBase64();
}

bool decodePoints(const QByteArray& base64, qint64 count, QList<StrokePoint>* out, QString* error)
{
    const QByteArray::FromBase64Result decoded =
        QByteArray::fromBase64Encoding(base64, QByteArray::Base64Encoding | QByteArray::AbortOnBase64DecodingErrors);
    if (decoded.decodingStatus != QByteArray::Base64DecodingStatus::Ok) {
        *error = QStringLiteral("pontos do traço em base64 inválido");
        return false;
    }
    if (decoded.decoded.size() != count * kFloatsPerPoint * 4) {
        *error = QStringLiteral("quantidade de pontos não confere com o tamanho dos dados");
        return false;
    }
    out->reserve(int(count));
    const char* in = decoded.decoded.constData();
    for (qint64 i = 0; i < count; ++i) {
        float v[kFloatsPerPoint];
        for (float& f : v) {
            quint32 bits;
            std::memcpy(&bits, in, 4);
            bits = qFromLittleEndian(bits);
            std::memcpy(&f, &bits, 4);
            in += 4;
        }
        const bool finite = std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]) &&
                            std::isfinite(v[3]) && std::isfinite(v[4]);
        if (!finite || std::fabs(v[0]) > 1e6f || std::fabs(v[1]) > 1e6f || v[2] < 0.f || v[2] > 1.f ||
            std::fabs(v[3]) > 360.f || std::fabs(v[4]) > 360.f) {
            *error = QStringLiteral("ponto fora da faixa válida");
            return false;
        }
        out->append(StrokePoint{v[0], v[1], v[2], v[3], v[4]});
    }
    return true;
}

// ----------------------------------------------------------------------------- escrita
QString toolName(ToolType t)
{
    switch (t) {
    case ToolType::Eraser:
        return QStringLiteral("eraser");
    case ToolType::Smudge:
        return QStringLiteral("smudge");
    case ToolType::Fill:
        return QStringLiteral("fill");
    case ToolType::Text:
        return QStringLiteral("text");
    default:
        return QStringLiteral("brush");
    }
}

const char* const kShapeNames[] = {"round", "square", "chisel", "grain"};

// Parâmetros v2 do pincel. Só é gravado quando algum difere do padrão (traços clássicos ficam iguais aos do v1).
QJsonObject brushExtrasToJson(const BrushSettings& b)
{
    QJsonObject o;
    o["engine"] = b.engine == BrushEngine::Dab ? QStringLiteral("dab") : QStringLiteral("classic");
    o["shape"] = QString::fromLatin1(kShapeNames[int(b.shape)]);
    o["opacity"] = double(b.opacity);
    o["hardness"] = double(b.hardness);
    o["spacing"] = double(b.spacing);
    o["angle"] = double(b.angle);
    o["roundness"] = double(b.roundness);
    o["pressureSize"] = double(b.pressureSize);
    o["pressureOpacity"] = double(b.pressureOpacity);
    o["tiltAngle"] = b.tiltAngle;
    o["tiltSize"] = double(b.tiltSize);
    o["grain"] = double(b.grain);
    o["strength"] = double(b.strength);
    brushv3::write(b, o); // Mega Update, Parte 2: só o que difere do padrão (traços antigos ficam iguais no arquivo)
    return o;
}

// Pontas de pincel do usuário que algum traço usa (as de fábrica vêm do código)
QSet<QString> brushTipsUsed(const std::map<ContentId, CelPtr>& contents)
{
    QSet<QString> used;
    for (const auto& [id, cel] : contents)
        for (const Stroke& s : cel->strokes())
            if (!s.brush.tip.isEmpty() && !s.brush.tip.startsWith(QLatin1String("flippad.tip.")))
                used.insert(s.brush.tip);
    return used;
}

// Remendo: bytes ARGB32 pré-multiplicados EXATOS (sem PNG, que perderia precisão ao desfazer a pré-multiplicação),
// compactados com zlib (qCompress) e em base64.
QJsonObject patchToJson(const RasterPatch& p)
{
    QJsonObject o;
    o["x"] = p.origin.x();
    o["y"] = p.origin.y();
    o["w"] = p.size.width();
    o["h"] = p.size.height();
    o["data"] = QString::fromLatin1(qCompress(p.pixels, 6).toBase64());
    return o;
}

// ---- v5 (fase 7): texto, áudio e fontes
const char* const kAlignNames[] = {"left", "center", "right"};
const char* const kAudioFormats[] = {"wav", "aiff", "mp3", "flac", "aac", "m4a"};

QJsonObject textToJson(const TextElement& t)
{
    QJsonObject o;
    o["content"] = t.content;
    o["family"] = t.family;
    o["size"] = double(t.pixelSize);
    o["color"] = t.color.name(QColor::HexArgb);
    o["align"] = QString::fromLatin1(kAlignNames[int(t.align)]);
    o["bold"] = t.bold;
    o["italic"] = t.italic;
    o["letterSpacing"] = double(t.letterSpacing);
    o["lineHeight"] = double(t.lineHeight);
    const QTransform& m = t.transform;
    o["transform"] = QJsonArray{m.m11(), m.m12(), m.m21(), m.m22(), m.dx(), m.dy()};
    o["box"] = QJsonArray{t.box.x(), t.box.y(), t.box.width(), t.box.height()};
    if (t.group != 0)
        o["group"] = qint64(t.group);
    return o;
}

// Fontes que algum texto usa (só essas vão para o arquivo).
QSet<QString> fontFamiliesUsed(const std::map<ContentId, CelPtr>& contents)
{
    QSet<QString> used;
    for (const auto& [id, cel] : contents)
        for (const Stroke& s : cel->strokes())
            if (s.isText() && !s.text.family.isEmpty())
                used.insert(s.text.family);
    return used;
}

QString toBase64(const QByteArray& bytes)
{
    return QString::fromLatin1(bytes.toBase64());
}

QJsonObject strokeToJson(const Stroke& s)
{
    QJsonObject o;
    o["id"] = qint64(s.id);
    o["tool"] = toolName(s.brush.tool);
    o["color"] = s.brush.color.name(QColor::HexArgb);
    o["width"] = double(s.brush.width);
    o["pressure"] = s.brush.pressureSensitive;
    o["count"] = int(s.points.size());
    o["points"] = QString::fromLatin1(encodePoints(s.points));
    if (!s.brush.hasDefaultExtras())
        o["brush"] = brushExtrasToJson(s.brush);
    if (!s.patch.isEmpty())
        o["patch"] = patchToJson(s.patch);
    if (s.isText())
        o["text"] = textToJson(s.text);
    return o;
}

// ----------------------------------------------------------------------------- leitura
// Leitor com mensagem de erro única (a primeira falha vence). `path` ajuda a localizar o problema.
struct Reader {
    QString error;
    bool failed() const { return !error.isEmpty(); }

    bool fail(const QString& where, const QString& what)
    {
        if (error.isEmpty())
            error = QStringLiteral("%1: %2").arg(where, what);
        return false;
    }

    // Número inteiro dentro de [min, max]. Rejeita fracionários, textos e fora de faixa.
    std::optional<qint64> intField(const QJsonObject& o, const char* key, qint64 min, qint64 max, const QString& where,
                                   bool required = true)
    {
        const QJsonValue v = o.value(QLatin1String(key));
        if (v.isUndefined()) {
            if (required)
                fail(where, QStringLiteral("campo \"%1\" ausente").arg(key));
            return std::nullopt;
        }
        if (!v.isDouble()) {
            fail(where, QStringLiteral("campo \"%1\" deveria ser um número inteiro").arg(key));
            return std::nullopt;
        }
        const double d = v.toDouble();
        if (!std::isfinite(d) || std::floor(d) != d || d < double(min) || d > double(max) ||
            std::fabs(d) > double(kMaxExactJsonInt)) {
            fail(where, QStringLiteral("campo \"%1\" fora da faixa [%2, %3]").arg(key).arg(min).arg(max));
            return std::nullopt;
        }
        return qint64(d);
    }

    std::optional<double> numberField(const QJsonObject& o, const char* key, double min, double max, const QString& where)
    {
        const QJsonValue v = o.value(QLatin1String(key));
        if (!v.isDouble()) {
            fail(where, QStringLiteral("campo \"%1\" ausente ou não numérico").arg(key));
            return std::nullopt;
        }
        const double d = v.toDouble();
        if (!std::isfinite(d) || d < min || d > max) {
            fail(where, QStringLiteral("campo \"%1\" fora da faixa [%2, %3]").arg(key).arg(min).arg(max));
            return std::nullopt;
        }
        return d;
    }

    std::optional<bool> boolField(const QJsonObject& o, const char* key, const QString& where)
    {
        const QJsonValue v = o.value(QLatin1String(key));
        if (!v.isBool()) {
            fail(where, QStringLiteral("campo \"%1\" ausente ou não booleano").arg(key));
            return std::nullopt;
        }
        return v.toBool();
    }

    std::optional<QString> stringField(const QJsonObject& o, const char* key, int maxLength, const QString& where)
    {
        const QJsonValue v = o.value(QLatin1String(key));
        if (!v.isString()) {
            fail(where, QStringLiteral("campo \"%1\" ausente ou não textual").arg(key));
            return std::nullopt;
        }
        const QString s = v.toString();
        if (s.size() > maxLength) {
            fail(where, QStringLiteral("campo \"%1\" longo demais").arg(key));
            return std::nullopt;
        }
        return s;
    }

    std::optional<QJsonArray> arrayField(const QJsonObject& o, const char* key, qint64 minSize, qint64 maxSize,
                                         const QString& where)
    {
        const QJsonValue v = o.value(QLatin1String(key));
        if (!v.isArray()) {
            fail(where, QStringLiteral("campo \"%1\" ausente ou não é uma lista").arg(key));
            return std::nullopt;
        }
        const QJsonArray a = v.toArray();
        if (a.size() < minSize || a.size() > maxSize) {
            fail(where, QStringLiteral("lista \"%1\" com %2 itens (permitido: %3 a %4)")
                            .arg(key).arg(a.size()).arg(minSize).arg(maxSize));
            return std::nullopt;
        }
        return a;
    }

    std::optional<QJsonObject> objectAt(const QJsonArray& a, int i, const QString& where)
    {
        if (!a.at(i).isObject()) {
            fail(where, QStringLiteral("item %1 deveria ser um objeto").arg(i));
            return std::nullopt;
        }
        return a.at(i).toObject();
    }
};

bool readBrushExtras(Reader& r, const QJsonObject& o, const QString& where, BrushSettings* b)
{
    const auto engine = r.stringField(o, "engine", 16, where);
    const auto shape = r.stringField(o, "shape", 16, where);
    const auto opacity = r.numberField(o, "opacity", 0.0, 1.0, where);
    const auto hardness = r.numberField(o, "hardness", 0.0, 1.0, where);
    const auto spacing = r.numberField(o, "spacing", 0.01, 10.0, where);
    const auto angle = r.numberField(o, "angle", -360.0, 360.0, where);
    const auto roundness = r.numberField(o, "roundness", double(BrushSettings::kMinRoundness), 1.0, where);
    const auto pressureSize = r.numberField(o, "pressureSize", 0.0, 1.0, where);
    const auto pressureOpacity = r.numberField(o, "pressureOpacity", 0.0, 1.0, where);
    const auto tiltAngle = r.boolField(o, "tiltAngle", where);
    const auto tiltSize = r.numberField(o, "tiltSize", 0.0, 2.0, where);
    const auto grain = r.numberField(o, "grain", 0.0, 1.0, where);
    const auto strength = r.numberField(o, "strength", 0.0, 1.0, where);
    if (r.failed())
        return false;
    if (*engine != QLatin1String("classic") && *engine != QLatin1String("dab"))
        return r.fail(where, QStringLiteral("motor de pincel desconhecido \"%1\"").arg(*engine));
    int shapeIndex = -1;
    for (int i = 0; i < 4; ++i)
        if (*shape == QLatin1String(kShapeNames[i]))
            shapeIndex = i;
    if (shapeIndex < 0)
        return r.fail(where, QStringLiteral("formato de pincel desconhecido \"%1\"").arg(*shape));
    b->engine = *engine == QLatin1String("dab") ? BrushEngine::Dab : BrushEngine::Classic;
    b->shape = BrushShape(shapeIndex);
    b->opacity = float(*opacity);
    b->hardness = float(*hardness);
    b->spacing = float(*spacing);
    b->angle = float(*angle);
    b->roundness = float(*roundness);
    b->pressureSize = float(*pressureSize);
    b->pressureOpacity = float(*pressureOpacity);
    b->tiltAngle = *tiltAngle;
    b->tiltSize = float(*tiltSize);
    b->grain = float(*grain);
    b->strength = float(*strength);
    // Mega Update, Parte 2: campos opcionais (ausentes = o padrão)
    QString why;
    if (!brushv3::read(o, b, &why))
        return r.fail(where, why);
    return true;
}

bool readPatch(Reader& r, const QJsonObject& o, const QString& where, qint64* totalPatchPixels, RasterPatch* out)
{
    const auto x = r.intField(o, "x", -1'000'000, 1'000'000, where);
    const auto y = r.intField(o, "y", -1'000'000, 1'000'000, where);
    const auto w = r.intField(o, "w", 1, 65536, where);
    const auto h = r.intField(o, "h", 1, 65536, where);
    const auto data = r.stringField(o, "data", 600'000'000, where);
    if (r.failed())
        return false;
    const qint64 pixels = *w * *h;
    if (pixels > ProjectSerializer::kMaxPatchPixels)
        return r.fail(where, QStringLiteral("remendo grande demais (%1 x %2)").arg(*w).arg(*h));
    *totalPatchPixels += pixels;
    if (*totalPatchPixels > ProjectSerializer::kMaxTotalPatchPixels)
        return r.fail(where, QStringLiteral("o projeto tem pixels de remendo demais"));
    const QByteArray compressed =
        QByteArray::fromBase64(data->toLatin1(), QByteArray::Base64Encoding | QByteArray::AbortOnBase64DecodingErrors);
    if (compressed.size() < 4)
        return r.fail(where, QStringLiteral("remendo em base64 inválido"));
    // Proteção contra "bomba de descompressão": o tamanho anunciado tem de ser exatamente o esperado ANTES de descompactar.
    const quint32 announced = (quint32(uchar(compressed[0])) << 24) | (quint32(uchar(compressed[1])) << 16) |
                              (quint32(uchar(compressed[2])) << 8) | quint32(uchar(compressed[3]));
    if (qint64(announced) != pixels * 4)
        return r.fail(where, QStringLiteral("remendo com tamanho inconsistente"));
    QByteArray raw = qUncompress(compressed);
    if (raw.size() != pixels * 4)
        return r.fail(where, QStringLiteral("remendo corrompido"));
    // ARGB32 pré-multiplicado: nenhum canal de cor pode passar do alfa
    const uchar* p = reinterpret_cast<const uchar*>(raw.constData());
    for (qint64 i = 0; i < pixels; ++i) {
        const quint32 v = quint32(p[i * 4]) | (quint32(p[i * 4 + 1]) << 8) | (quint32(p[i * 4 + 2]) << 16) | (quint32(p[i * 4 + 3]) << 24);
        const int a = int(v >> 24);
        if (int((v >> 16) & 0xff) > a || int((v >> 8) & 0xff) > a || int(v & 0xff) > a)
            return r.fail(where, QStringLiteral("remendo com pixel inválido"));
    }
    out->origin = QPoint(int(*x), int(*y));
    out->size = QSize(int(*w), int(*h));
    out->pixels = std::move(raw);
    return true;
}

bool readNumberArray(Reader& r, const QJsonObject& o, const char* key, int size, double limit, const QString& where, double* out)
{
    const auto a = r.arrayField(o, key, size, size, where);
    if (!a)
        return false;
    for (int i = 0; i < size; ++i) {
        const QJsonValue v = a->at(i);
        if (!v.isDouble() || !std::isfinite(v.toDouble()) || std::fabs(v.toDouble()) > limit)
            return r.fail(where, QStringLiteral("\"%1\" com número inválido").arg(key));
        out[i] = v.toDouble();
    }
    return true;
}

bool readText(Reader& r, const QJsonObject& o, const QString& where, TextElement* out)
{
    const auto content = r.stringField(o, "content", TextElement::kMaxLength, where);
    const auto family = r.stringField(o, "family", TextElement::kMaxFamilyLength, where);
    const auto size = r.numberField(o, "size", TextElement::kMinSize, TextElement::kMaxSize, where);
    const auto colorText = r.stringField(o, "color", 16, where);
    const auto alignText = r.stringField(o, "align", 8, where);
    const auto bold = r.boolField(o, "bold", where);
    const auto italic = r.boolField(o, "italic", where);
    const auto spacing = r.numberField(o, "letterSpacing", TextElement::kMinLetterSpacing, TextElement::kMaxLetterSpacing, where);
    const auto line = r.numberField(o, "lineHeight", TextElement::kMinLineHeight, TextElement::kMaxLineHeight, where);
    const auto group = r.intField(o, "group", 0, kMaxExactJsonInt, where, false);
    double m[6], box[4];
    if (r.failed() || !readNumberArray(r, o, "transform", 6, 1e7, where, m) || !readNumberArray(r, o, "box", 4, 1e7, where, box))
        return false;
    if (content->isEmpty())
        return r.fail(where, QStringLiteral("texto vazio"));
    const QColor color(*colorText);
    if (!color.isValid())
        return r.fail(where, QStringLiteral("cor do texto inválida \"%1\"").arg(*colorText));
    int align = -1;
    for (int i = 0; i < 3; ++i)
        if (*alignText == QLatin1String(kAlignNames[i]))
            align = i;
    if (align < 0)
        return r.fail(where, QStringLiteral("alinhamento desconhecido \"%1\"").arg(*alignText));
    const QTransform transform(m[0], m[1], m[2], m[3], m[4], m[5]);
    double scale = 0;
    if (!CelContent::isSimilarity(transform, &scale) || scale < 0.01 || scale > 100.0)
        return r.fail(where, QStringLiteral("transformação do texto inválida (precisa ser uma semelhança com escala de 0,01 a 100)"));
    if (box[2] < 0 || box[3] < 0)
        return r.fail(where, QStringLiteral("caixa do texto inválida"));
    out->content = *content;
    out->family = *family;
    out->pixelSize = float(*size);
    out->color = color;
    out->align = TextAlign(align);
    out->bold = *bold;
    out->italic = *italic;
    out->letterSpacing = float(*spacing);
    out->lineHeight = float(*line);
    out->transform = transform;
    out->box = QRectF(box[0], box[1], box[2], box[3]);
    out->group = quint64(group.value_or(0));
    return true;
}

// Bytes em base64 com limite (o limite vale para os bytes DECODIFICADOS).
std::optional<QByteArray> readBase64(Reader& r, const QJsonObject& o, const char* key, qint64 maxBytes, const QString& where)
{
    const auto text = r.stringField(o, key, int(std::min<qint64>((maxBytes + 2) / 3 * 4 + 4, 1'000'000'000)), where);
    if (!text)
        return std::nullopt;
    const QByteArray::FromBase64Result decoded =
        QByteArray::fromBase64Encoding(text->toLatin1(), QByteArray::Base64Encoding | QByteArray::AbortOnBase64DecodingErrors);
    if (decoded.decodingStatus != QByteArray::Base64DecodingStatus::Ok || decoded.decoded.size() > maxBytes) {
        r.fail(where, QStringLiteral("\"%1\" em base64 inválido ou grande demais").arg(key));
        return std::nullopt;
    }
    return decoded.decoded;
}

bool readAudio(Reader& r, const QJsonObject& o, const QString& where, AudioTrack* out)
{
    const auto name = r.stringField(o, "name", AudioTrack::kMaxNameLength, where);
    const auto format = r.stringField(o, "format", 8, where);
    const auto duration = r.intField(o, "durationUs", 1, AudioTrack::kMaxDurationUs, where);
    const auto trimStart = r.intField(o, "trimStartUs", 0, AudioTrack::kMaxDurationUs, where);
    const auto trimEnd = r.intField(o, "trimEndUs", 0, AudioTrack::kMaxDurationUs, where);
    const auto startFrame = r.intField(o, "startFrame", 0, ProjectSerializer::kMaxFrames, where);
    const auto volume = r.numberField(o, "volume", 0.0, double(AudioTrack::kMaxVolume), where);
    if (r.failed())
        return false;
    bool known = false;
    for (const char* f : kAudioFormats)
        known = known || *format == QLatin1String(f);
    if (!known)
        return r.fail(where, QStringLiteral("formato de áudio desconhecido \"%1\"").arg(*format));
    const auto peaks = readBase64(r, o, "peaks", *duration / AudioTrack::kPeakIntervalUs + 2, where);
    const auto data = readBase64(r, o, "data", AudioTrack::kMaxDataBytes, where);
    if (!peaks || !data)
        return false;
    AudioTrack t;
    t.name = *name;
    t.format = *format;
    t.data = *data;
    t.durationUs = *duration;
    t.trimStartUs = *trimStart;
    t.trimEndUs = *trimEnd;
    t.startFrame = int(*startFrame);
    t.volume = float(*volume);
    t.peaks = *peaks;
    if (!t.isValid())
        return r.fail(where, QStringLiteral("trecho do áudio inválido (início, fim ou duração)"));
    *out = std::move(t);
    return true;
}

bool readStroke(Reader& r, const QJsonObject& o, const QString& where, int version, qint64* totalPoints, qint64* totalPatchPixels,
                Stroke* out)
{
    const auto id = r.intField(o, "id", 0, kMaxExactJsonInt, where);
    const auto tool = r.stringField(o, "tool", 16, where);
    const auto colorText = r.stringField(o, "color", 16, where);
    const auto width = r.numberField(o, "width", double(BrushSettings::kMinWidth), double(BrushSettings::kMaxWidth), where);
    const auto pressure = r.boolField(o, "pressure", where);
    const auto count = r.intField(o, "count", 0, ProjectSerializer::kMaxPointsPerStroke, where);
    const auto pointsText = r.stringField(o, "points", 40'000'000, where);
    if (r.failed())
        return false;

    ToolType toolType;
    if (*tool == QLatin1String("brush"))
        toolType = ToolType::Brush;
    else if (*tool == QLatin1String("eraser"))
        toolType = ToolType::Eraser;
    else if (version >= 2 && *tool == QLatin1String("smudge"))
        toolType = ToolType::Smudge;
    else if (version >= 2 && *tool == QLatin1String("fill"))
        toolType = ToolType::Fill;
    else if (version >= 5 && *tool == QLatin1String("text"))
        toolType = ToolType::Text;
    else
        return r.fail(where, QStringLiteral("ferramenta desconhecida \"%1\"").arg(*tool));
    const QColor color(*colorText);
    if (!color.isValid())
        return r.fail(where, QStringLiteral("cor inválida \"%1\"").arg(*colorText));
    *totalPoints += *count;
    if (*totalPoints > ProjectSerializer::kMaxTotalPoints)
        return r.fail(where, QStringLiteral("o projeto tem pontos demais"));

    out->id = StrokeId(*id);
    out->brush.tool = toolType;
    out->brush.color = color;
    out->brush.width = float(*width);
    out->brush.pressureSensitive = *pressure;
    QString why;
    if (!decodePoints(pointsText->toLatin1(), *count, &out->points, &why))
        return r.fail(where, why);
    if (version >= 2) { // no v1 esses campos não existem (e campos desconhecidos são ignorados, como sempre)
        if (o.contains(QLatin1String("brush"))) {
            if (!o.value(QLatin1String("brush")).isObject())
                return r.fail(where, QStringLiteral("\"brush\" deveria ser um objeto"));
            if (!readBrushExtras(r, o.value(QLatin1String("brush")).toObject(), where + QStringLiteral(".brush"), &out->brush))
                return false;
        }
        if (o.contains(QLatin1String("patch"))) {
            if (!o.value(QLatin1String("patch")).isObject())
                return r.fail(where, QStringLiteral("\"patch\" deveria ser um objeto"));
            if (!readPatch(r, o.value(QLatin1String("patch")).toObject(), where + QStringLiteral(".patch"), totalPatchPixels, &out->patch))
                return false;
        }
    }
    if ((toolType == ToolType::Smudge || toolType == ToolType::Fill) && out->patch.isEmpty())
        return r.fail(where, QStringLiteral("mistura/preenchimento sem os pixels (remendo)"));
    if (toolType == ToolType::Text) {
        if (!o.value(QLatin1String("text")).isObject())
            return r.fail(where, QStringLiteral("traço de texto sem o objeto \"text\""));
        if (!readText(r, o.value(QLatin1String("text")).toObject(), where + QStringLiteral(".text"), &out->text))
            return false;
        if (!out->points.isEmpty() || !out->patch.isEmpty())
            return r.fail(where, QStringLiteral("traço de texto não pode ter pontos nem pixels"));
    }
    return true;
}

// ---- v4 (fase 5): efeitos de camada e máscara
QJsonObject effectToJson(const LayerEffect& e)
{
    QJsonObject o;
    o["type"] = effectTypeName(e.type);
    o["enabled"] = e.enabled;
    switch (e.type) {
    case EffectType::HueSaturation:
        o["hue"] = double(e.hue);
        o["saturation"] = double(e.saturation);
        o["brightness"] = double(e.brightness);
        break;
    case EffectType::GaussianBlur:
    case EffectType::LensBlur:
        o["radius"] = double(e.radius);
        break;
    case EffectType::Noise:
        o["amount"] = double(e.amount);
        o["monochrome"] = e.monochrome;
        o["seed"] = qint64(e.seed);
        break;
    case EffectType::Sharpen:
        o["amount"] = double(e.amount);
        o["radius"] = double(e.radius);
        break;
    default: // Mega Update, Parte 2: os tipos novos
        break;
    }
    effects::writeExtras(e, o); // campos dos tipos novos e as chaves de animação
    return o;
}

QJsonArray effectsToJson(const QList<LayerEffect>& effects)
{
    QJsonArray a;
    for (const LayerEffect& e : effects)
        a.append(effectToJson(e));
    return a;
}

bool readEffect(Reader& r, const QJsonObject& o, const QString& where, LayerEffect* out)
{
    const auto typeText = r.stringField(o, "type", 16, where);
    const auto enabled = r.boolField(o, "enabled", where);
    if (r.failed())
        return false;
    const auto type = effectTypeFromName(*typeText);
    if (!type)
        return r.fail(where, QStringLiteral("efeito desconhecido \"%1\"").arg(*typeText));
    LayerEffect e;
    e.type = *type;
    e.enabled = *enabled;
    switch (e.type) {
    case EffectType::HueSaturation: {
        const auto h = r.numberField(o, "hue", -180, 180, where);
        const auto sat = r.numberField(o, "saturation", -1, 1, where);
        const auto b = r.numberField(o, "brightness", -1, 1, where);
        if (r.failed())
            return false;
        e.hue = float(*h), e.saturation = float(*sat), e.brightness = float(*b);
        break;
    }
    case EffectType::GaussianBlur:
    case EffectType::LensBlur: {
        const auto radius = r.numberField(o, "radius", e.type == EffectType::LensBlur ? 1 : 0.5, e.type == EffectType::LensBlur ? 40 : 100, where);
        if (r.failed())
            return false;
        e.radius = float(*radius);
        break;
    }
    case EffectType::Noise: {
        const auto amount = r.numberField(o, "amount", 0, 1, where);
        const auto mono = r.boolField(o, "monochrome", where);
        const auto seed = r.intField(o, "seed", 0, 0xFFFFFFFFLL, where);
        if (r.failed())
            return false;
        e.amount = float(*amount), e.monochrome = *mono, e.seed = quint32(*seed);
        break;
    }
    case EffectType::Sharpen: {
        const auto amount = r.numberField(o, "amount", 0, 5, where);
        const auto radius = r.numberField(o, "radius", 0.5, 10, where);
        if (r.failed())
            return false;
        e.amount = float(*amount), e.radius = float(*radius);
        break;
    }
    default: { // Mega Update, Parte 2: começa nos valores do tipo e lê o que o arquivo trouxer
        const EffectType t = e.type;
        e = LayerEffect();
        e.type = t;
        e.enabled = *enabled;
        break;
    }
    }
    QString why;
    if (!effects::readExtras(o, &e, &why))
        return r.fail(where, why);
    *out = e;
    return true;
}

// ---- v6 (Mega Update): ativos de mídia, áudio em faixas e camadas de mídia ------------------------------------------

constexpr int kMaxAssets = 1024;

// Ativos que algum clipe ou camada usa, na ordem do projeto: ativos sem uso não vão para o arquivo.
QList<const MediaAsset*> usedAssets(const Scene& scene)
{
    QSet<QString> used;
    for (const AudioClip& c : scene.audio.clips)
        used.insert(c.assetId);
    for (const Layer& l : scene.layers) {
        if (l.isMedia())
            used.insert(l.media.assetId);
    }
    QList<const MediaAsset*> out;
    for (const MediaAsset& a : scene.assets) {
        if (used.contains(a.id))
            out.append(&a);
    }
    return out;
}

qint64 assetByteLimit(MediaKind kind)
{
    return kind == MediaKind::Audio ? MediaAsset::kMaxAudioBytes
           : kind == MediaKind::Image ? MediaAsset::kMaxImageBytes
                                      : MediaAsset::kMaxVideoBytes;
}

// embedData: os bytes vão no próprio JSON em base64 (toJson, autossuficiente); senão, só a referência ao bloco binário.
QJsonObject assetToJson(const MediaAsset& a, bool embedData)
{
    QJsonObject o;
    o["id"] = a.id;
    o["kind"] = mediaKindName(a.kind);
    o["name"] = a.name;
    o["format"] = a.format;
    if (a.durationUs > 0)
        o["durationUs"] = a.durationUs;
    if (a.width > 0) {
        o["width"] = a.width;
        o["height"] = a.height;
    }
    if (a.frameRate > 0)
        o["frameRate"] = a.frameRate;
    if (a.hasAudio)
        o["hasAudio"] = true;
    if (!a.peaks.isEmpty())
        o["peaks"] = toBase64(a.peaks);
    if (embedData)
        o["data"] = toBase64(a.data);
    else
        o["blob"] = a.id;
    return o;
}

QJsonObject laneToJson(const AudioLane& l)
{
    QJsonObject o;
    o["id"] = qint64(l.id);
    o["name"] = l.name;
    o["volume"] = double(l.volume);
    o["muted"] = l.muted;
    o["solo"] = l.solo;
    o["locked"] = l.locked;
    o["visible"] = l.visible;
    if (!l.group.isEmpty())
        o["group"] = l.group;
    return o;
}

QJsonObject clipToJson(const AudioClip& c)
{
    QJsonObject o;
    o["id"] = qint64(c.id);
    o["lane"] = qint64(c.laneId);
    o["asset"] = c.assetId;
    if (!c.name.isEmpty())
        o["name"] = c.name;
    o["startFrame"] = c.startFrame;
    o["offsetUs"] = c.offsetUs;
    o["trimStartUs"] = c.trimStartUs;
    o["trimEndUs"] = c.trimEndUs;
    o["gain"] = double(c.gain);
    o["fadeInUs"] = c.fadeInUs;
    o["fadeOutUs"] = c.fadeOutUs;
    if (c.groupId != 0)
        o["group"] = qint64(c.groupId);
    if (!c.keys.isEmpty()) {
        QJsonArray keys;
        for (const VolumeKey& k : c.keys)
            keys.append(QJsonObject{{"t", k.timeUs}, {"gain", double(k.gain)}, {"curve", volumeCurveName(k.curve)}});
        o["keys"] = keys;
    }
    return o;
}

QJsonObject placementToJson(const MediaPlacement& m)
{
    QJsonObject o;
    o["asset"] = m.assetId;
    o["startFrame"] = m.startFrame;
    o["frameCount"] = m.frameCount;
    if (m.trimEndUs > 0) {
        o["trimStartUs"] = m.trimStartUs;
        o["trimEndUs"] = m.trimEndUs;
    }
    o["x"] = m.x;
    o["y"] = m.y;
    o["scaleX"] = m.scaleX;
    o["scaleY"] = m.scaleY;
    o["rotation"] = m.rotation;
    if (m.flipH)
        o["flipH"] = true;
    if (m.flipV)
        o["flipV"] = true;
    o["crop"] = QJsonArray{m.crop.x(), m.crop.y(), m.crop.width(), m.crop.height()};
    return o;
}

bool readAsset(Reader& r, const QJsonObject& o, const QString& where, const QHash<QString, QByteArray>& blobs, MediaAsset* out)
{
    const auto id = r.stringField(o, "id", 64, where);
    const auto kindText = r.stringField(o, "kind", 16, where);
    const auto name = r.stringField(o, "name", MediaAsset::kMaxNameLength, where);
    const auto format = r.stringField(o, "format", 16, where);
    const auto duration = r.intField(o, "durationUs", 1, MediaAsset::kMaxDurationUs, where, false);
    const auto width = r.intField(o, "width", 1, MediaAsset::kMaxSide, where, false);
    const auto height = r.intField(o, "height", 1, MediaAsset::kMaxSide, where, false);
    if (r.failed())
        return false;
    const auto kind = mediaKindFromName(*kindText);
    if (!kind)
        return r.fail(where, QStringLiteral("tipo de mídia desconhecido \"%1\"").arg(*kindText));
    MediaAsset a;
    a.id = *id;
    a.kind = *kind;
    a.name = *name;
    a.format = *format;
    a.durationUs = duration.value_or(0);
    a.width = int(width.value_or(0));
    a.height = int(height.value_or(0));
    if (o.contains(QLatin1String("frameRate"))) {
        const auto fr = r.numberField(o, "frameRate", 0.1, 1000.0, where);
        if (!fr)
            return false;
        a.frameRate = *fr;
    }
    if (o.contains(QLatin1String("hasAudio"))) {
        const auto h = r.boolField(o, "hasAudio", where);
        if (!h)
            return false;
        a.hasAudio = *h;
    }
    if (o.contains(QLatin1String("peaks"))) {
        const auto peaks = readBase64(r, o, "peaks", a.durationUs / MediaAsset::kPeakIntervalUs + 2, where);
        if (!peaks)
            return false;
        a.peaks = *peaks;
    }
    if (o.contains(QLatin1String("data"))) { // JSON autossuficiente (toJson): confere o conteúdo aqui
        const auto data = readBase64(r, o, "data", assetByteLimit(a.kind), where);
        if (!data)
            return false;
        a.data = *data;
        if (mediaAssetId(a.data) != a.id)
            return r.fail(where, QStringLiteral("mídia \"%1\" corrompida (o conteúdo não confere)").arg(a.name));
    } else { // recipiente: o bloco tem o nome do id, e o SHA-1 já foi conferido na leitura do bloco
        const auto blob = r.stringField(o, "blob", 64, where);
        if (!blob)
            return false;
        if (*blob != a.id || !blobs.contains(*blob))
            return r.fail(where, QStringLiteral("a mídia \"%1\" não está no arquivo").arg(a.name));
        a.data = blobs.value(*blob);
    }
    QString why;
    if (!validateAsset(a, &why))
        return r.fail(where, why);
    *out = std::move(a);
    return true;
}

bool readLane(Reader& r, const QJsonObject& o, const QString& where, AudioLane* out)
{
    const auto id = r.intField(o, "id", 1, qint64(kMaxAudioId), where);
    const auto name = r.stringField(o, "name", AudioLane::kMaxNameLength, where);
    const auto volume = r.numberField(o, "volume", 0.0, double(AudioLane::kMaxVolume), where);
    const auto muted = r.boolField(o, "muted", where);
    const auto solo = r.boolField(o, "solo", where);
    const auto locked = r.boolField(o, "locked", where);
    const auto visible = r.boolField(o, "visible", where);
    if (r.failed())
        return false;
    AudioLane l;
    l.id = quint64(*id);
    l.name = *name;
    l.volume = float(*volume);
    l.muted = *muted;
    l.solo = *solo;
    l.locked = *locked;
    l.visible = *visible;
    if (o.contains(QLatin1String("group"))) {
        const auto group = r.stringField(o, "group", AudioLane::kMaxNameLength, where);
        if (!group)
            return false;
        l.group = *group;
    }
    *out = l;
    return true;
}

bool readClip(Reader& r, const QJsonObject& o, const QString& where, AudioClip* out)
{
    const auto id = r.intField(o, "id", 1, qint64(kMaxAudioId), where);
    const auto lane = r.intField(o, "lane", 1, qint64(kMaxAudioId), where);
    const auto asset = r.stringField(o, "asset", 64, where);
    const auto startFrame = r.intField(o, "startFrame", 0, ProjectSerializer::kMaxFrames, where);
    const auto offset = r.intField(o, "offsetUs", -AudioClip::kMaxOffsetUs, AudioClip::kMaxOffsetUs, where);
    const auto trimStart = r.intField(o, "trimStartUs", 0, MediaAsset::kMaxDurationUs, where);
    const auto trimEnd = r.intField(o, "trimEndUs", 0, MediaAsset::kMaxDurationUs, where);
    const auto gain = r.numberField(o, "gain", 0.0, double(AudioClip::kMaxGain), where);
    const auto fadeIn = r.intField(o, "fadeInUs", 0, MediaAsset::kMaxDurationUs, where);
    const auto fadeOut = r.intField(o, "fadeOutUs", 0, MediaAsset::kMaxDurationUs, where);
    const auto group = r.intField(o, "group", 0, qint64(kMaxAudioId), where, false);
    if (r.failed())
        return false;
    AudioClip c;
    c.id = quint64(*id);
    c.laneId = quint64(*lane);
    c.assetId = *asset;
    c.startFrame = int(*startFrame);
    c.offsetUs = *offset;
    c.trimStartUs = *trimStart;
    c.trimEndUs = *trimEnd;
    c.gain = float(*gain);
    c.fadeInUs = *fadeIn;
    c.fadeOutUs = *fadeOut;
    c.groupId = quint64(group.value_or(0));
    if (o.contains(QLatin1String("name"))) {
        const auto name = r.stringField(o, "name", AudioClip::kMaxNameLength, where);
        if (!name)
            return false;
        c.name = *name;
    }
    if (o.contains(QLatin1String("keys"))) {
        const auto keys = r.arrayField(o, "keys", 0, AudioClip::kMaxKeys, where);
        if (!keys)
            return false;
        for (int i = 0; i < keys->size(); ++i) {
            const QString kw = QStringLiteral("%1.keys[%2]").arg(where).arg(i);
            const auto ko = r.objectAt(*keys, i, kw);
            if (!ko)
                return false;
            const auto t = r.intField(*ko, "t", 0, MediaAsset::kMaxDurationUs, kw);
            const auto g = r.numberField(*ko, "gain", 0.0, 1.0, kw);
            const auto curveText = r.stringField(*ko, "curve", 16, kw);
            if (r.failed())
                return false;
            const auto curve = volumeCurveFromName(*curveText);
            if (!curve)
                return r.fail(kw, QStringLiteral("curva desconhecida \"%1\"").arg(*curveText));
            c.keys.append(VolumeKey{*t, float(*g), *curve});
        }
    }
    *out = std::move(c);
    return true;
}

bool readPlacement(Reader& r, const QJsonObject& o, const QString& where, MediaPlacement* out)
{
    const auto asset = r.stringField(o, "asset", 64, where);
    const auto startFrame = r.intField(o, "startFrame", 0, ProjectSerializer::kMaxFrames, where);
    const auto frameCount = r.intField(o, "frameCount", 0, ProjectSerializer::kMaxFrames, where);
    const auto trimStart = r.intField(o, "trimStartUs", 0, MediaAsset::kMaxDurationUs, where, false);
    const auto trimEnd = r.intField(o, "trimEndUs", 0, MediaAsset::kMaxDurationUs, where, false);
    const auto x = r.numberField(o, "x", -1e6, 1e6, where);
    const auto y = r.numberField(o, "y", -1e6, 1e6, where);
    const auto scaleX = r.numberField(o, "scaleX", MediaPlacement::kMinScale, MediaPlacement::kMaxScale, where);
    const auto scaleY = r.numberField(o, "scaleY", MediaPlacement::kMinScale, MediaPlacement::kMaxScale, where);
    const auto rotation = r.numberField(o, "rotation", -1e6, 1e6, where);
    bool flipH = false, flipV = false;
    if (o.contains(QLatin1String("flipH"))) {
        const auto v = r.boolField(o, "flipH", where);
        flipH = v.value_or(false);
    }
    if (o.contains(QLatin1String("flipV"))) {
        const auto v = r.boolField(o, "flipV", where);
        flipV = v.value_or(false);
    }
    double crop[4] = {0, 0, 1, 1};
    if (r.failed() || !readNumberArray(r, o, "crop", 4, 1.0, where, crop))
        return false;
    MediaPlacement m;
    m.assetId = *asset;
    m.startFrame = int(*startFrame);
    m.frameCount = int(*frameCount);
    m.trimStartUs = trimStart.value_or(0);
    m.trimEndUs = trimEnd.value_or(0);
    m.x = *x;
    m.y = *y;
    m.scaleX = *scaleX;
    m.scaleY = *scaleY;
    m.rotation = *rotation;
    m.flipH = flipH;
    m.flipV = flipV;
    m.crop = QRectF(crop[0], crop[1], crop[2], crop[3]);
    *out = m;
    return true;
}

// v5 -> v6: a faixa única vira um ativo + uma faixa "Áudio" + um clipe no mesmo lugar, com o mesmo trecho e volume.
void migrateLegacyAudio(AudioTrack legacy, Scene* scene)
{
    MediaAsset asset;
    asset.id = mediaAssetId(legacy.data);
    asset.kind = MediaKind::Audio;
    asset.name = legacy.name;
    asset.format = legacy.format;
    asset.data = std::move(legacy.data);
    asset.durationUs = legacy.durationUs;
    asset.peaks = std::move(legacy.peaks);
    AudioLane lane;
    lane.id = 1;
    lane.name = QStringLiteral("Áudio");
    AudioClip clip;
    clip.id = 2;
    clip.laneId = 1;
    clip.assetId = asset.id;
    clip.startFrame = legacy.startFrame;
    clip.trimStartUs = legacy.trimStartUs;
    clip.trimEndUs = legacy.trimEndUs;
    clip.gain = legacy.volume;
    scene->assets.append(std::move(asset));
    scene->audio.lanes.append(lane);
    scene->audio.clips.append(clip);
}

} // namespace

// =============================================================================== toJson
ProjectSnapshot ProjectSerializer::snapshot(const AnimationDocument& document)
{
    return ProjectSnapshot{document.settings(), document.scene(), document.currentIndex(), document.currentLayerId()};
}

QJsonDocument ProjectSerializer::toJson(const AnimationDocument& document)
{
    return toJson(snapshot(document));
}

QJsonDocument ProjectSerializer::toJson(const ProjectSnapshot& snap)
{
    QJsonObject root;
    root["format"] = QStringLiteral("flippad-project");
    root["version"] = kFormatVersion;
    root["generator"] = QStringLiteral("FlipPad 0.2");

    QJsonObject settings;
    settings["canvasWidth"] = snap.settings.canvasWidth;
    settings["canvasHeight"] = snap.settings.canvasHeight;
    settings["framesPerSecond"] = snap.settings.framesPerSecond;
    if (snap.settings.playbackMode != PlaybackMode::Loop) // v3: só quando foge do padrão (o padrão reproduz o v1/v2)
        settings["playbackMode"] = playbackModeName(snap.settings.playbackMode);
    root["settings"] = settings;

    const Scene& scene = snap.scene;
    QJsonObject sceneJson;
    sceneJson["name"] = scene.name;

    QJsonArray layers;
    for (const Layer& l : scene.layers) {
        QJsonObject o;
        o["id"] = qint64(l.id);
        o["name"] = l.name;
        o["kind"] = layerKindName(l.kind);
        o["visible"] = l.visible;
        o["opacity"] = l.opacity;
        o["locked"] = l.locked;
        if (l.blend != LayerBlend::Normal) // v3
            o["blend"] = layerBlendName(l.blend);
        if (!l.effects.isEmpty()) // v4
            o["effects"] = effectsToJson(l.effects);
        if (l.mask != LayerMask::None) // v4
            o["mask"] = layerMaskName(l.mask);
        if (l.isMedia()) { // v6
            o["content"] = layerContentName(l.content);
            o["media"] = placementToJson(l.media);
        }
        layers.append(o);
    }
    sceneJson["layers"] = layers;

    std::map<ContentId, CelPtr> uniqueContents; // ordenado por id: saída determinística
    QJsonArray frames;
    for (const AnimationFrame& f : scene.frames) {
        QJsonObject o;
        o["id"] = qint64(f.id());
        o["hold"] = f.holdCount();
        QJsonArray cels;
        for (const Layer& l : scene.layers) { // na ordem das camadas
            const CelPtr cel = f.cel(l.id);
            if (!cel)
                continue;
            QJsonObject c;
            c["layer"] = qint64(l.id);
            c["content"] = qint64(cel->id());
            cels.append(c);
            uniqueContents.emplace(cel->id(), cel);
        }
        o["cels"] = cels;
        frames.append(o);
    }
    sceneJson["frames"] = frames;
    { // v6: mídia (aqui em base64, para o JSON ser autossuficiente; o arquivo de verdade usa blocos binários)
        QJsonArray assets;
        for (const MediaAsset* a : usedAssets(scene))
            assets.append(assetToJson(*a, true));
        if (!assets.isEmpty())
            sceneJson["assets"] = assets;
        QJsonArray lanes;
        for (const AudioLane& l : scene.audio.lanes)
            lanes.append(laneToJson(l));
        if (!lanes.isEmpty())
            sceneJson["audioLanes"] = lanes;
        QJsonArray clips;
        for (const AudioClip& c : scene.audio.clips)
            clips.append(clipToJson(c));
        if (!clips.isEmpty())
            sceneJson["audioClips"] = clips;
    }
    sceneJson["currentFrame"] = snap.currentFrame;
    sceneJson["currentLayer"] = qint64(snap.currentLayer);
    root["scenes"] = QJsonArray{sceneJson};

    QJsonArray contents;
    for (const auto& [id, cel] : uniqueContents) {
        QJsonObject o;
        o["id"] = qint64(id);
        QJsonArray strokes;
        for (const Stroke& s : cel->strokes())
            strokes.append(strokeToJson(s));
        o["strokes"] = strokes;
        contents.append(o);
    }
    root["contents"] = contents;
    const QSet<QString> used = fontFamiliesUsed(uniqueContents);
    QJsonArray fonts;
    for (const EmbeddedFont& f : scene.fonts) {
        if (!used.contains(f.family))
            continue;
        QJsonObject o;
        o["family"] = f.family;
        o["file"] = f.fileName;
        o["data"] = toBase64(f.data);
        fonts.append(o);
    }
    if (!fonts.isEmpty()) // v5
        root["fonts"] = fonts;
    const QSet<QString> tipsUsed = brushTipsUsed(uniqueContents);
    QJsonArray tips;
    for (const BrushTipData& t : scene.brushTips) {
        if (!tipsUsed.contains(t.id))
            continue;
        QJsonObject o;
        o["id"] = t.id;
        o["data"] = toBase64(t.data);
        tips.append(o);
    }
    if (!tips.isEmpty()) // v6, Mega Update Parte 2
        root["brushTips"] = tips;
    return QJsonDocument(root);
}

// ============================================================================== fromJson
ParsedProject ProjectSerializer::parseProject(const QJsonDocument& json)
{
    return parseProject(json, QHash<QString, QByteArray>());
}

ParsedProject ProjectSerializer::parseProject(const QJsonDocument& json, const QHash<QString, QByteArray>& blobs)
{
    ParsedProject result;
    Reader r;
    const auto finish = [&]() {
        result.error = r.error;
        return std::move(result);
    };

    if (!json.isObject()) {
        r.fail(QStringLiteral("arquivo"), QStringLiteral("não é um projeto do FlipPad (raiz não é um objeto)"));
        return finish();
    }
    const QJsonObject root = json.object();
    if (root.value(QLatin1String("format")).toString() != QLatin1String("flippad-project")) {
        r.fail(QStringLiteral("arquivo"), QStringLiteral("não é um projeto do FlipPad (campo \"format\")"));
        return finish();
    }
    const auto version = r.intField(root, "version", 0, 1'000'000, QStringLiteral("arquivo"));
    if (r.failed())
        return finish();
    if (*version > kFormatVersion) {
        r.fail(QStringLiteral("arquivo"),
               QStringLiteral("o projeto foi criado por uma versão mais nova do FlipPad (formato %1; esta versão "
                              "entende até o formato %2)").arg(*version).arg(kFormatVersion));
        return finish();
    }
    if (*version < 1) {
        r.fail(QStringLiteral("arquivo"), QStringLiteral("versão de formato inválida (%1)").arg(*version));
        return finish();
    }
    // Migração v1 -> v2: nenhuma conversão de dados é necessária. Os campos novos do v2 são opcionais e seus padrões
    // reproduzem o v1 (pincel clássico, opacidade 100%); um v1 é lido como um v2 sem esses campos.

    // --- configurações -----------------------------------------------------------------
    AnimationSettings settings;
    {
        const QString where = QStringLiteral("settings");
        if (!root.value(QLatin1String("settings")).isObject()) {
            r.fail(where, QStringLiteral("ausente"));
            return finish();
        }
        const QJsonObject s = root.value(QLatin1String("settings")).toObject();
        const auto w = r.intField(s, "canvasWidth", AnimationSettings::kMinCanvasSide, AnimationSettings::kMaxCanvasSide, where);
        const auto h = r.intField(s, "canvasHeight", AnimationSettings::kMinCanvasSide, AnimationSettings::kMaxCanvasSide, where);
        const auto fps = r.intField(s, "framesPerSecond", AnimationSettings::kMinFps, AnimationSettings::kMaxFps, where);
        if (r.failed())
            return finish();
        settings.canvasWidth = int(*w);
        settings.canvasHeight = int(*h);
        settings.framesPerSecond = int(*fps);
        if (*version >= 3 && s.contains(QLatin1String("playbackMode"))) { // antes do v3 o campo não existe (ignorado)
            const auto mode = r.stringField(s, "playbackMode", 16, where);
            if (r.failed())
                return finish();
            const auto parsed = playbackModeFromName(*mode);
            if (!parsed) {
                r.fail(where, QStringLiteral("modo de reprodução desconhecido \"%1\"").arg(*mode));
                return finish();
            }
            settings.playbackMode = *parsed;
        }
    }

    // --- conteúdos (lidos primeiro: as células apontam para eles) --------------------------
    std::map<ContentId, CelPtr> contents;
    {
        const auto list = r.arrayField(root, "contents", 0, 10'000'000, QStringLiteral("arquivo"));
        if (r.failed())
            return finish();
        qint64 totalPoints = 0;
        qint64 totalPatchPixels = 0;
        for (int ci = 0; ci < list->size(); ++ci) {
            const QString where = QStringLiteral("contents[%1]").arg(ci);
            const auto o = r.objectAt(*list, ci, where);
            if (!o)
                return finish();
            const auto id = r.intField(*o, "id", 1, kMaxExactJsonInt, where);
            const auto strokeList = r.arrayField(*o, "strokes", 0, kMaxStrokesPerContent, where);
            if (r.failed())
                return finish();
            if (contents.count(ContentId(*id))) {
                r.fail(where, QStringLiteral("id de conteúdo repetido (%1)").arg(*id));
                return finish();
            }
            QList<Stroke> strokes;
            strokes.reserve(strokeList->size());
            for (int si = 0; si < strokeList->size(); ++si) {
                const QString sWhere = QStringLiteral("%1.strokes[%2]").arg(where).arg(si);
                const auto so = r.objectAt(*strokeList, si, sWhere);
                if (!so)
                    return finish();
                Stroke stroke;
                if (!readStroke(r, *so, sWhere, int(*version), &totalPoints, &totalPatchPixels, &stroke))
                    return finish();
                strokes.append(std::move(stroke));
            }
            contents.emplace(ContentId(*id), CelContent::create(ContentId(*id), std::move(strokes)));
        }
    }

    // --- cena -------------------------------------------------------------------------------
    const auto scenes = r.arrayField(root, "scenes", 1, 1'000, QStringLiteral("arquivo"));
    if (r.failed())
        return finish();
    if (scenes->size() != 1) {
        r.fail(QStringLiteral("scenes"),
               QStringLiteral("este FlipPad só abre projetos com uma única cena (o arquivo tem %1)").arg(scenes->size()));
        return finish();
    }
    const auto sceneObject = r.objectAt(*scenes, 0, QStringLiteral("scenes"));
    if (!sceneObject)
        return finish();
    const QString sw = QStringLiteral("scenes[0]");

    Scene scene;
    const auto sceneName = r.stringField(*sceneObject, "name", 200, sw);
    if (r.failed())
        return finish();
    scene.name = *sceneName;

    {
        const auto layers = r.arrayField(*sceneObject, "layers", 1, kMaxLayers, sw);
        if (r.failed())
            return finish();
        for (int i = 0; i < layers->size(); ++i) {
            const QString where = QStringLiteral("%1.layers[%2]").arg(sw).arg(i);
            const auto o = r.objectAt(*layers, i, where);
            if (!o)
                return finish();
            const auto id = r.intField(*o, "id", 1, kMaxExactJsonInt, where);
            const auto name = r.stringField(*o, "name", Layer::kMaxNameLength, where);
            const auto kindText = r.stringField(*o, "kind", 32, where);
            const auto visible = r.boolField(*o, "visible", where);
            const auto opacity = r.numberField(*o, "opacity", 0.0, 1.0, where);
            const auto locked = r.boolField(*o, "locked", where);
            if (r.failed())
                return finish();
            const auto kind = layerKindFromName(*kindText);
            if (!kind) {
                r.fail(where, QStringLiteral("tipo de camada desconhecido \"%1\"").arg(*kindText));
                return finish();
            }
            Layer layer;
            layer.id = LayerId(*id);
            layer.name = *name;
            layer.kind = *kind;
            layer.visible = *visible;
            layer.opacity = *opacity;
            layer.locked = *locked;
            if (*version >= 3 && o->contains(QLatin1String("blend"))) {
                const auto blendText = r.stringField(*o, "blend", 16, where);
                if (r.failed())
                    return finish();
                const auto blend = layerBlendFromName(*blendText);
                if (!blend) {
                    r.fail(where, QStringLiteral("modo de mesclagem desconhecido \"%1\"").arg(*blendText));
                    return finish();
                }
                layer.blend = *blend;
            }
            if (*version >= 4 && o->contains(QLatin1String("effects"))) { // antes do v4 o campo não existe (ignorado)
                const auto list = r.arrayField(*o, "effects", 0, LayerEffect::kMaxPerLayer, where);
                if (r.failed())
                    return finish();
                for (int k = 0; k < list->size(); ++k) {
                    const QString ew = QStringLiteral("%1.effects[%2]").arg(where).arg(k);
                    const auto eo = r.objectAt(*list, k, ew);
                    LayerEffect e;
                    if (!eo || !readEffect(r, *eo, ew, &e))
                        return finish();
                    layer.effects.append(e);
                }
            }
            if (*version >= 4 && o->contains(QLatin1String("mask"))) {
                const auto maskText = r.stringField(*o, "mask", 16, where);
                if (r.failed())
                    return finish();
                const auto mask = layerMaskFromName(*maskText);
                if (!mask) {
                    r.fail(where, QStringLiteral("máscara desconhecida \"%1\"").arg(*maskText));
                    return finish();
                }
                layer.mask = *mask;
            }
            if (*version >= 6 && o->contains(QLatin1String("content"))) { // v6: camada de imagem ou vídeo
                const auto contentText = r.stringField(*o, "content", 16, where);
                if (r.failed())
                    return finish();
                const auto content = layerContentFromName(*contentText);
                if (!content) {
                    r.fail(where, QStringLiteral("tipo de conteúdo desconhecido \"%1\"").arg(*contentText));
                    return finish();
                }
                layer.content = *content;
                if (layer.isMedia()) {
                    if (!o->value(QLatin1String("media")).isObject()) {
                        r.fail(where, QStringLiteral("camada de mídia sem \"media\""));
                        return finish();
                    }
                    if (!readPlacement(r, o->value(QLatin1String("media")).toObject(), where + QStringLiteral(".media"), &layer.media))
                        return finish();
                }
            }
            scene.layers.append(layer);
        }
    }

    {
        const auto frames = r.arrayField(*sceneObject, "frames", 1, kMaxFrames, sw);
        if (r.failed())
            return finish();
        for (int i = 0; i < frames->size(); ++i) {
            const QString where = QStringLiteral("%1.frames[%2]").arg(sw).arg(i);
            const auto o = r.objectAt(*frames, i, where);
            if (!o)
                return finish();
            const auto id = r.intField(*o, "id", 1, kMaxExactJsonInt, where);
            const auto hold = r.intField(*o, "hold", 1, 1000, where);
            const auto cels = r.arrayField(*o, "cels", 0, kMaxLayers, where);
            if (r.failed())
                return finish();
            AnimationFrame frame{FrameId(*id)};
            frame.setHoldCount(int(*hold));
            for (int ci = 0; ci < cels->size(); ++ci) {
                const QString cw = QStringLiteral("%1.cels[%2]").arg(where).arg(ci);
                const auto co = r.objectAt(*cels, ci, cw);
                if (!co)
                    return finish();
                const auto layerId = r.intField(*co, "layer", 1, kMaxExactJsonInt, cw);
                const auto contentId = r.intField(*co, "content", 1, kMaxExactJsonInt, cw);
                if (r.failed())
                    return finish();
                const auto it = contents.find(ContentId(*contentId));
                if (it == contents.end()) {
                    r.fail(cw, QStringLiteral("aponta para um conteúdo inexistente (%1)").arg(*contentId));
                    return finish();
                }
                if (frame.cel(LayerId(*layerId))) {
                    r.fail(cw, QStringLiteral("camada %1 repetida no mesmo quadro").arg(*layerId));
                    return finish();
                }
                frame.setCel(LayerId(*layerId), it->second); // o mesmo ponteiro: o compartilhamento é restaurado
            }
            scene.frames.append(std::move(frame));
        }
    }

    if (*version >= 6) { // v6: ativos de mídia, faixas e clipes de áudio
        if (sceneObject->contains(QLatin1String("assets"))) {
            const auto list = r.arrayField(*sceneObject, "assets", 0, kMaxAssets, sw);
            if (r.failed())
                return finish();
            for (int i = 0; i < list->size(); ++i) {
                const QString aw = QStringLiteral("%1.assets[%2]").arg(sw).arg(i);
                const auto o = r.objectAt(*list, i, aw);
                MediaAsset asset;
                if (!o || !readAsset(r, *o, aw, blobs, &asset))
                    return finish();
                scene.assets.append(std::move(asset));
            }
        }
        if (sceneObject->contains(QLatin1String("audioLanes"))) {
            const auto list = r.arrayField(*sceneObject, "audioLanes", 0, AudioLane::kMaxLanes, sw);
            if (r.failed())
                return finish();
            for (int i = 0; i < list->size(); ++i) {
                const QString lw = QStringLiteral("%1.audioLanes[%2]").arg(sw).arg(i);
                const auto o = r.objectAt(*list, i, lw);
                AudioLane lane;
                if (!o || !readLane(r, *o, lw, &lane))
                    return finish();
                scene.audio.lanes.append(lane);
            }
        }
        if (sceneObject->contains(QLatin1String("audioClips"))) {
            const auto list = r.arrayField(*sceneObject, "audioClips", 0, AudioArrangement::kMaxClips, sw);
            if (r.failed())
                return finish();
            for (int i = 0; i < list->size(); ++i) {
                const QString cw = QStringLiteral("%1.audioClips[%2]").arg(sw).arg(i);
                const auto o = r.objectAt(*list, i, cw);
                AudioClip clip;
                if (!o || !readClip(r, *o, cw, &clip))
                    return finish();
                scene.audio.clips.append(std::move(clip));
            }
        }
    } else if (*version >= 5 && sceneObject->contains(QLatin1String("audio"))) { // v5: a faixa única, migrada
        const QString aw = sw + QStringLiteral(".audio");
        if (!sceneObject->value(QLatin1String("audio")).isObject()) {
            r.fail(aw, QStringLiteral("deveria ser um objeto"));
            return finish();
        }
        AudioTrack audio;
        if (!readAudio(r, sceneObject->value(QLatin1String("audio")).toObject(), aw, &audio))
            return finish();
        migrateLegacyAudio(std::move(audio), &scene);
    }
    if (*version >= 5 && root.contains(QLatin1String("fonts"))) { // v5: fontes incorporadas
        const auto list = r.arrayField(root, "fonts", 0, EmbeddedFont::kMaxFonts, QStringLiteral("arquivo"));
        if (r.failed())
            return finish();
        for (int i = 0; i < list->size(); ++i) {
            const QString fw = QStringLiteral("fonts[%1]").arg(i);
            const auto o = r.objectAt(*list, i, fw);
            if (!o)
                return finish();
            const auto family = r.stringField(*o, "family", TextElement::kMaxFamilyLength, fw);
            const auto file = r.stringField(*o, "file", 260, fw);
            const auto data = readBase64(r, *o, "data", EmbeddedFont::kMaxBytes, fw);
            if (r.failed() || !data)
                return finish();
            scene.fonts.append(EmbeddedFont{*family, *file, *data});
        }
    }
    if (*version >= 6 && root.contains(QLatin1String("brushTips"))) { // Mega Update, Parte 2: pontas de pincel do usuário
        const auto list = r.arrayField(root, "brushTips", 0, BrushTipData::kMaxTips, QStringLiteral("arquivo"));
        if (r.failed())
            return finish();
        for (int i = 0; i < list->size(); ++i) {
            const QString tw = QStringLiteral("brushTips[%1]").arg(i);
            const auto o = r.objectAt(*list, i, tw);
            if (!o)
                return finish();
            const auto id = r.stringField(*o, "id", 96, tw);
            const auto data = readBase64(r, *o, "data", BrushTipData::kMaxBytes, tw);
            if (r.failed() || !data)
                return finish();
            if (!id->startsWith(QLatin1String("sha1-"))) {
                r.fail(tw, QStringLiteral("id de ponta inválido"));
                return finish();
            }
            scene.brushTips.append(BrushTipData{*id, *data});
        }
    }

    const auto currentFrame = r.intField(*sceneObject, "currentFrame", 0, kMaxFrames, sw, false);
    const auto currentLayer = r.intField(*sceneObject, "currentLayer", 0, kMaxExactJsonInt, sw, false);
    if (r.failed())
        return finish();

    QString why;
    if (!validateScene(scene, &why)) {
        r.fail(sw, why);
        return finish();
    }
    result.settings = settings;
    result.scene = std::move(scene);
    result.currentLayer = LayerId(currentLayer.value_or(0));
    result.currentFrame = int(currentFrame.value_or(0));
    return finish();
}

namespace {

// Monta o documento (QObject) a partir de dados já validados.
LoadResult assemble(ParsedProject&& parsed)
{
    LoadResult result;
    result.usedBackup = parsed.usedBackup;
    result.primaryError = parsed.primaryError;
    if (!parsed.ok()) {
        result.error = parsed.error;
        return result;
    }
    QString why;
    result.document = AnimationDocument::fromScene(parsed.settings, std::move(parsed.scene), parsed.currentLayer,
                                                   parsed.currentFrame, &why);
    if (!result.document)
        result.error = why;
    return result;
}

} // namespace

LoadResult ProjectSerializer::fromJson(const QJsonDocument& json)
{
    return assemble(parseProject(json));
}

// ================================================================================= arquivos
namespace {

// Escrita por fluxo: nada de árvore JSON inteira na memória (o pico antes era ~3x o tamanho do arquivo; agora é
// ~1 MiB de buffer). Os nomes de campos são ASCII fixo; só os textos livres passam pelo escape.
class JsonWriter {
public:
    explicit JsonWriter(QIODevice* device)
        : device_(device)
    {
        buffer_.reserve(kFlushBytes + 4096);
    }
    bool ok() const { return ok_; }
    void raw(const char* text) { buffer_.append(text); }
    void raw(char c) { buffer_.append(c); }
    void raw(const QByteArray& bytes) { buffer_.append(bytes); }
    void integer(qint64 v) { buffer_.append(QByteArray::number(v)); }
    void real(double v) { buffer_.append(QByteArray::number(v, 'g', 17)); } // 17 dígitos: ida e volta exata
    void boolean(bool b) { buffer_.append(b ? "true" : "false"); }
    void string(const QString& text)
    {
        buffer_.append('"');
        const QByteArray utf8 = text.toUtf8();
        for (char c : utf8) {
            const unsigned char u = static_cast<unsigned char>(c);
            switch (u) {
            case '"': buffer_.append("\\\""); break;
            case '\\': buffer_.append("\\\\"); break;
            case '\n': buffer_.append("\\n"); break;
            case '\r': buffer_.append("\\r"); break;
            case '\t': buffer_.append("\\t"); break;
            default:
                if (u < 0x20) {
                    char hex[8];
                    std::snprintf(hex, sizeof hex, "\\u%04x", u);
                    buffer_.append(hex);
                } else {
                    buffer_.append(c);
                }
            }
        }
        buffer_.append('"');
    }
    void maybeFlush()
    {
        if (buffer_.size() >= kFlushBytes)
            flush();
    }
    void finish() { flush(); }

private:
    static constexpr int kFlushBytes = 1 << 20;
    void flush()
    {
        if (!buffer_.isEmpty() && ok_ && device_->write(buffer_) != buffer_.size())
            ok_ = false;
        buffer_.clear();
    }
    QIODevice* device_;
    QByteArray buffer_;
    bool ok_ = true;
};

// Um arquivo que termina com "}" e começa com "{" tem cara de íntegro (não é uma validação, só evita copiar para
// a cópia de segurança um arquivo visivelmente truncado).
bool looksComplete(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() < 2)
        return false;
    const QByteArray head = f.read(64);
    f.seek(qMax<qint64>(0, f.size() - 64));
    const QByteArray tail = f.read(64);
    if (container::isContainer(head))
        return container::endsCleanly(path);
    return head.trimmed().startsWith('{') && tail.trimmed().endsWith('}');
}

bool isLegacyJson(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) && f.read(64).trimmed().startsWith('{');
}

} // namespace

bool ProjectSerializer::validate(const ProjectSnapshot& snap, QString* why)
{
    const auto fail = [why](const QString& text) {
        if (why)
            *why = text;
        return false;
    };
    if (snap.scene.layers.size() > kMaxLayers)
        return fail(QStringLiteral("camadas demais (%1; o máximo é %2)").arg(snap.scene.layers.size()).arg(kMaxLayers));
    if (snap.scene.frames.size() > kMaxFrames)
        return fail(QStringLiteral("quadros demais (%1; o máximo é %2)").arg(snap.scene.frames.size()).arg(kMaxFrames));
    QSet<const CelContent*> seen;
    qint64 totalPoints = 0;
    for (const AnimationFrame& frame : snap.scene.frames) {
        for (const Layer& layer : snap.scene.layers) {
            const CelPtr cel = frame.cel(layer.id);
            if (!cel || seen.contains(cel.get()))
                continue;
            seen.insert(cel.get());
            if (cel->strokeCount() > kMaxStrokesPerContent)
                return fail(QStringLiteral("traços demais numa célula (%1)").arg(cel->strokeCount()));
            for (const Stroke& s : cel->strokes()) {
                if (!(s.brush.width >= BrushSettings::kMinWidth && s.brush.width <= BrushSettings::kMaxWidth)) // também barra NaN
                    return fail(QStringLiteral("largura de traço fora do permitido (%1; o permitido é de %2 a %3)")
                                    .arg(double(s.brush.width)).arg(double(BrushSettings::kMinWidth)).arg(double(BrushSettings::kMaxWidth)));
                if (s.points.size() > kMaxPointsPerStroke)
                    return fail(QStringLiteral("traço com pontos demais (%1)").arg(s.points.size()));
                if (s.isText()) {
                    double scale = 0;
                    const TextElement& t = s.text;
                    if (t.content.isEmpty() || t.content.size() > TextElement::kMaxLength || !CelContent::isSimilarity(t.transform, &scale) ||
                        scale < 0.01 || scale > 100.0 || std::fabs(t.transform.dx()) > 1e7 || std::fabs(t.transform.dy()) > 1e7 ||
                        !(t.pixelSize >= TextElement::kMinSize && t.pixelSize <= TextElement::kMaxSize) ||
                        t.family.size() > TextElement::kMaxFamilyLength)
                        return fail(QStringLiteral("texto inválido (vazio, longo demais, tamanho ou transformação fora do permitido)"));
                }
                totalPoints += s.points.size();
            }
        }
    }
    if (totalPoints > kMaxTotalPoints)
        return fail(QStringLiteral("pontos demais no projeto (%1)").arg(totalPoints));
    {
        QString bad;
        if (!validateArrangement(snap.scene.audio, snap.scene.assets, &bad))
            return fail(bad);
        for (const Layer& l : snap.scene.layers) {
            if (!validateMediaLayer(l, snap.scene.assets, &bad))
                return fail(bad);
        }
        qint64 media = 0;
        for (const MediaAsset* a : usedAssets(snap.scene))
            media += a->data.size();
        if (media > kMaxContainerBytes - 64LL * 1024 * 1024)
            return fail(QStringLiteral("mídia demais no projeto (%1 MB)").arg(media / (1024 * 1024)));
    }
    return true;
}

bool ProjectSerializer::write(const ProjectSnapshot& snap, QIODevice* device)
{
    // v6: recipiente binário. O JSON é escrito em fluxo dentro do primeiro bloco; a mídia vem depois, em bytes.
    container::Writer box(device);
    if (!box.begin() || !box.beginChunk("JSON") || !writeJson(snap, device) || !box.endChunk())
        return false;
    for (const MediaAsset* a : usedAssets(snap.scene)) {
        if (!box.blob(a->id, a->data))
            return false;
    }
    return box.finish();
}

bool ProjectSerializer::writeJson(const ProjectSnapshot& snap, QIODevice* device)
{
    JsonWriter w(device);
    const Scene& scene = snap.scene;
    w.raw("{\"format\":\"flippad-project\",\"version\":");
    w.integer(kFormatVersion);
    w.raw(",\"generator\":\"FlipPad 0.2\",\"settings\":{\"canvasWidth\":");
    w.integer(snap.settings.canvasWidth);
    w.raw(",\"canvasHeight\":");
    w.integer(snap.settings.canvasHeight);
    w.raw(",\"framesPerSecond\":");
    w.integer(snap.settings.framesPerSecond);
    if (snap.settings.playbackMode != PlaybackMode::Loop) {
        w.raw(",\"playbackMode\":");
        w.string(playbackModeName(snap.settings.playbackMode));
    }
    w.raw("},\"scenes\":[{\"name\":");
    w.string(scene.name);

    w.raw(",\"layers\":[");
    bool first = true;
    for (const Layer& l : scene.layers) {
        if (!first)
            w.raw(',');
        first = false;
        w.raw("{\"id\":");
        w.integer(qint64(l.id));
        w.raw(",\"name\":");
        w.string(l.name);
        w.raw(",\"kind\":");
        w.string(layerKindName(l.kind));
        w.raw(",\"visible\":");
        w.boolean(l.visible);
        w.raw(",\"opacity\":");
        w.real(double(l.opacity));
        w.raw(",\"locked\":");
        w.boolean(l.locked);
        if (l.blend != LayerBlend::Normal) {
            w.raw(",\"blend\":");
            w.string(layerBlendName(l.blend));
        }
        if (!l.effects.isEmpty()) {
            w.raw(",\"effects\":");
            w.raw(QJsonDocument(effectsToJson(l.effects)).toJson(QJsonDocument::Compact));
        }
        if (l.mask != LayerMask::None) {
            w.raw(",\"mask\":");
            w.string(layerMaskName(l.mask));
        }
        if (l.isMedia()) {
            w.raw(",\"content\":");
            w.string(layerContentName(l.content));
            w.raw(",\"media\":");
            w.raw(QJsonDocument(placementToJson(l.media)).toJson(QJsonDocument::Compact));
        }
        w.raw('}');
    }

    w.raw("],\"frames\":[");
    std::map<ContentId, CelPtr> uniqueContents; // ordenado por id: saída determinística
    first = true;
    for (const AnimationFrame& f : scene.frames) {
        if (!first)
            w.raw(',');
        first = false;
        w.raw("{\"id\":");
        w.integer(qint64(f.id()));
        w.raw(",\"hold\":");
        w.integer(f.holdCount());
        w.raw(",\"cels\":[");
        bool firstCel = true;
        for (const Layer& l : scene.layers) { // na ordem das camadas
            const CelPtr cel = f.cel(l.id);
            if (!cel)
                continue;
            if (!firstCel)
                w.raw(',');
            firstCel = false;
            w.raw("{\"layer\":");
            w.integer(qint64(l.id));
            w.raw(",\"content\":");
            w.integer(qint64(cel->id()));
            w.raw('}');
            uniqueContents.emplace(cel->id(), cel);
        }
        w.raw("]}");
        w.maybeFlush();
    }
    w.raw("]");
    { // v6: metadados da mídia; os bytes vão em blocos binários depois do JSON
        const QList<const MediaAsset*> assets = usedAssets(scene);
        if (!assets.isEmpty()) {
            w.raw(",\"assets\":");
            QJsonArray list;
            for (const MediaAsset* a : assets)
                list.append(assetToJson(*a, false));
            w.raw(QJsonDocument(list).toJson(QJsonDocument::Compact));
        }
        if (!scene.audio.lanes.isEmpty()) {
            QJsonArray lanes;
            for (const AudioLane& l : scene.audio.lanes)
                lanes.append(laneToJson(l));
            w.raw(",\"audioLanes\":");
            w.raw(QJsonDocument(lanes).toJson(QJsonDocument::Compact));
        }
        if (!scene.audio.clips.isEmpty()) {
            QJsonArray clips;
            for (const AudioClip& c : scene.audio.clips)
                clips.append(clipToJson(c));
            w.raw(",\"audioClips\":");
            w.raw(QJsonDocument(clips).toJson(QJsonDocument::Compact));
        }
        w.maybeFlush();
    }
    w.raw(",\"currentFrame\":");
    w.integer(snap.currentFrame);
    w.raw(",\"currentLayer\":");
    w.integer(qint64(snap.currentLayer));
    w.raw("}],\"contents\":[");

    first = true;
    for (const auto& [id, cel] : uniqueContents) {
        if (!first)
            w.raw(',');
        first = false;
        w.raw("{\"id\":");
        w.integer(qint64(id));
        w.raw(",\"strokes\":[");
        bool firstStroke = true;
        for (const Stroke& s : cel->strokes()) {
            if (!firstStroke)
                w.raw(',');
            firstStroke = false;
            w.raw("{\"id\":");
            w.integer(qint64(s.id));
            w.raw(",\"tool\":");
            w.string(toolName(s.brush.tool));
            w.raw(",\"color\":");
            w.string(s.brush.color.name(QColor::HexArgb));
            w.raw(",\"width\":");
            w.real(double(s.brush.width));
            w.raw(",\"pressure\":");
            w.boolean(s.brush.pressureSensitive);
            w.raw(",\"count\":");
            w.integer(s.points.size());
            w.raw(",\"points\":\"");
            w.raw(encodePoints(s.points)); // base64: nenhum caractere que precise de escape
            w.raw("\"");
            if (!s.brush.hasDefaultExtras()) {
                w.raw(",\"brush\":");
                w.raw(QJsonDocument(brushExtrasToJson(s.brush)).toJson(QJsonDocument::Compact));
            }
            if (!s.patch.isEmpty()) {
                w.raw(",\"patch\":");
                w.raw(QJsonDocument(patchToJson(s.patch)).toJson(QJsonDocument::Compact));
            }
            if (s.isText()) {
                w.raw(",\"text\":");
                w.raw(QJsonDocument(textToJson(s.text)).toJson(QJsonDocument::Compact));
            }
            w.raw("}");
            w.maybeFlush();
        }
        w.raw("]}");
    }
    w.raw("]");
    const QSet<QString> used = fontFamiliesUsed(uniqueContents);
    bool firstFont = true;
    for (const EmbeddedFont& f : scene.fonts) {
        if (!used.contains(f.family))
            continue;
        w.raw(firstFont ? ",\"fonts\":[" : ",");
        firstFont = false;
        w.raw("{\"family\":");
        w.string(f.family);
        w.raw(",\"file\":");
        w.string(f.fileName);
        w.raw(",\"data\":\"");
        w.raw(f.data.toBase64());
        w.raw("\"}");
        w.maybeFlush();
    }
    if (!firstFont)
        w.raw("]");
    const QSet<QString> tipsUsed = brushTipsUsed(uniqueContents);
    bool firstTip = true;
    for (const BrushTipData& t : scene.brushTips) {
        if (!tipsUsed.contains(t.id))
            continue;
        w.raw(firstTip ? ",\"brushTips\":[" : ",");
        firstTip = false;
        w.raw("{\"id\":");
        w.string(t.id);
        w.raw(",\"data\":\"");
        w.raw(t.data.toBase64());
        w.raw("\"}");
        w.maybeFlush();
    }
    if (!firstTip)
        w.raw("]");
    w.raw("}");
    w.finish();
    return w.ok();
}

bool ProjectSerializer::save(const ProjectSnapshot& snap, const QString& path, QString* error)
{
    const auto fail = [error](const QString& why) {
        if (error)
            *error = why;
        return false;
    };
    QString invalid;
    if (!validate(snap, &invalid))
        return fail(QStringLiteral("o projeto não pode ser salvo: %1").arg(invalid)); // o arquivo anterior fica intacto

    // Migração reversível: um projeto que ainda está num formato antigo (JSON, v5 ou anterior) fica guardado intacto em
    // "<arquivo>.v5" antes de virar v6. Versões antigas do FlipPad abrem essa cópia (basta tirar o ".v5" do nome).
    if (QFileInfo::exists(path) && isLegacyJson(path) && looksComplete(path)) {
        const QString original = path + QStringLiteral(".v5");
        if (!QFileInfo::exists(original) && !QFile::copy(path, original))
            return fail(QStringLiteral("não foi possível guardar a versão antiga do projeto em \"%1\"").arg(original));
    }
    // Cópia de segurança da versão anterior (só se ela parece íntegra: nunca sobrescreve uma boa com uma truncada).
    const QString bak = backupPath(path);
    if (QFileInfo::exists(path) && looksComplete(path)) {
        QFile::remove(bak);
        if (!QFile::copy(path, bak))
            QFile::remove(bak); // melhor nenhuma cópia do que uma parcial
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return fail(QStringLiteral("não foi possível gravar \"%1\": %2").arg(path, file.errorString()));
    if (!write(snap, &file)) {
        const QString why = file.errorString();
        file.cancelWriting();
        return fail(QStringLiteral("falha ao escrever \"%1\": %2").arg(path, why));
    }
    if (!file.commit())
        return fail(QStringLiteral("falha ao finalizar \"%1\": %2").arg(path, file.errorString()));
    return true;
}

bool ProjectSerializer::save(const AnimationDocument& document, const QString& path, QString* error)
{
    return save(snapshot(document), path, error);
}

ParsedProject ProjectSerializer::parseFile(const QString& path)
{
    ParsedProject result;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.error = QStringLiteral("não foi possível abrir \"%1\": %2").arg(path, file.errorString());
        return result;
    }
    if (container::isContainer(file.peek(8))) { // v6: recipiente binário
        container::Contents box = container::read(&file, kMaxContainerBytes);
        if (!box.ok()) {
            result.error = box.error;
            return result;
        }
        QJsonParseError parseError;
        const QJsonDocument json = QJsonDocument::fromJson(box.json, &parseError);
        if (parseError.error != QJsonParseError::NoError) {
            result.error = QStringLiteral("projeto inválido (JSON, posição %1): %2").arg(parseError.offset).arg(parseError.errorString());
            return result;
        }
        return parseProject(json, box.blobs);
    }
    if (file.size() > kMaxFileBytes) {
        result.error = QStringLiteral("arquivo grande demais (%1 bytes)").arg(file.size());
        return result;
    }
    const QByteArray bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        result.error = QStringLiteral("falha ao ler \"%1\": %2").arg(path, file.errorString());
        return result;
    }
    QJsonParseError parseError;
    const QJsonDocument json = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        result.error = QStringLiteral("arquivo inválido (JSON, posição %1): %2")
                           .arg(parseError.offset).arg(parseError.errorString());
        return result;
    }
    return parseProject(json);
}

ParsedProject ProjectSerializer::parseFileWithRecovery(const QString& path)
{
    ParsedProject primary = parseFile(path);
    if (primary.ok())
        return primary;
    const QString bak = backupPath(path);
    // Só se recupera quando o arquivo existe mas está inválido: um arquivo que sumiu não é "corrompido".
    if (!QFileInfo::exists(path) || !QFileInfo::exists(bak))
        return primary;
    ParsedProject backup = parseFile(bak);
    if (!backup.ok()) {
        primary.error += QStringLiteral(" (a cópia de segurança também não pôde ser usada: %1)").arg(backup.error);
        return primary;
    }
    backup.usedBackup = true;
    backup.primaryError = primary.error;
    return backup;
}

LoadResult ProjectSerializer::load(const QString& path)
{
    return assemble(parseFileWithRecovery(path));
}

} // namespace flippad
