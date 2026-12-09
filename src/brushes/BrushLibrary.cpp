#include "brushes/BrushLibrary.h"

#include <cmath>
#include <functional>

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QUuid>

namespace flippad {

namespace {

BrushPreset make(const char* id, const char* name, const char* category, BrushPreset::Kind kind, float size, float opacity,
                 const std::function<void(BrushSettings&)>& tune, float stabilization = 0.f)
{
    BrushPreset p;
    p.id = QString::fromLatin1(id);
    p.name = QString::fromUtf8(name);
    p.category = QString::fromUtf8(category);
    p.kind = kind;
    p.builtin = true;
    p.stabilization = stabilization;
    p.settings.engine = BrushEngine::Dab;
    p.settings.width = size;
    p.settings.opacity = opacity;
    tune(p.settings);
    return p;
}

} // namespace

QList<BrushPreset> BrushLibrary::factoryPresets()
{
    using K = BrushPreset::Kind;
    QList<BrushPreset> l;
    // Tinta ------------------------------------------------------------------------------------------------------------
    l << make("flippad.caneta", "Caneta FlipPad", "Tinta", K::Paint, 6, 1, [](BrushSettings& b) {
        b.engine = BrushEngine::Classic; // o pincel original do FlipPad (motor vetorial)
    });
    l << make("flippad.nanquim", "Nanquim", "Tinta", K::Paint, 8, 1, [](BrushSettings& b) {
        b.hardness = 0.95f;
        b.spacing = 0.05f;
        b.pressureSize = 0.95f;
    }, 0.3f);
    l << make("flippad.pena", "Pena chata", "Tinta", K::Paint, 16, 1, [](BrushSettings& b) {
        b.shape = BrushShape::Chisel;
        b.roundness = 0.22f;
        b.angle = 40;
        b.tiltAngle = true;
        b.hardness = 0.95f;
        b.spacing = 0.04f;
        b.pressureSize = 0.5f;
    }, 0.2f);
    l << make("flippad.marcador", "Marcador", "Tinta", K::Paint, 20, 0.75f, [](BrushSettings& b) {
        b.shape = BrushShape::Square;
        b.roundness = 0.7f;
        b.hardness = 0.9f;
        b.pressureSize = 0.f;
        b.spacing = 0.06f;
    });
    // Esboço ----------------------------------------------------------------------------------------------------------
    l << make("flippad.grafite", "Grafite HB", "Esboço", K::Paint, 4, 0.9f, [](BrushSettings& b) {
        b.shape = BrushShape::Grain;
        b.grain = 0.45f;
        b.hardness = 0.8f;
        b.spacing = 0.08f;
        b.pressureSize = 0.5f;
        b.pressureOpacity = 0.6f;
        b.tiltSize = 1.2f;
    });
    l << make("flippad.lapis-macio", "Lápis macio", "Esboço", K::Paint, 10, 0.8f, [](BrushSettings& b) {
        b.shape = BrushShape::Grain;
        b.grain = 0.7f;
        b.hardness = 0.55f;
        b.pressureOpacity = 0.75f;
        b.tiltSize = 1.5f;
    });
    l << make("flippad.rascunho", "Rascunho azul", "Esboço", K::Paint, 5, 0.55f, [](BrushSettings& b) {
        b.hardness = 0.7f;
        b.pressureOpacity = 0.5f;
    }, 0.15f);
    // Pintura ---------------------------------------------------------------------------------------------------------
    l << make("flippad.guache", "Guache", "Pintura", K::Paint, 28, 1, [](BrushSettings& b) {
        b.hardness = 0.85f;
        b.pressureSize = 0.4f;
        b.pressureOpacity = 0.3f;
    });
    l << make("flippad.aerografo", "Aerógrafo", "Pintura", K::Paint, 70, 0.6f, [](BrushSettings& b) {
        b.hardness = 0.f;
        b.spacing = 0.04f;
        b.pressureSize = 0.2f;
        b.pressureOpacity = 0.85f;
    });
    l << make("flippad.pincel-seco", "Pincel seco", "Pintura", K::Paint, 34, 0.9f, [](BrushSettings& b) {
        b.shape = BrushShape::Grain;
        b.grain = 0.85f;
        b.hardness = 0.7f;
        b.roundness = 0.6f;
        b.tiltAngle = true;
    });
    // Texturas --------------------------------------------------------------------------------------------------------
    l << make("flippad.giz", "Giz", "Texturas", K::Paint, 22, 1, [](BrushSettings& b) {
        b.shape = BrushShape::Grain;
        b.grain = 0.9f;
        b.hardness = 0.6f;
        b.tiltSize = 0.8f;
    });
    l << make("flippad.carvao", "Carvão", "Texturas", K::Paint, 18, 0.95f, [](BrushSettings& b) {
        b.shape = BrushShape::Grain;
        b.grain = 0.75f;
        b.roundness = 0.45f;
        b.angle = 70;
        b.hardness = 0.5f;
        b.pressureOpacity = 0.5f;
    });
    // Mistura ---------------------------------------------------------------------------------------------------------
    l << make("flippad.dedo", "Dedo", "Mistura", K::Smudge, 26, 1, [](BrushSettings& b) {
        b.hardness = 0.5f;
        b.strength = 0.75f;
    });
    l << make("flippad.mistura-suave", "Mistura suave", "Mistura", K::Smudge, 60, 0.8f, [](BrushSettings& b) {
        b.hardness = 0.f;
        b.strength = 0.55f;
        b.spacing = 0.06f;
    });
    l << make("flippad.arrasto", "Arrasto forte", "Mistura", K::Smudge, 16, 1, [](BrushSettings& b) {
        b.hardness = 0.9f;
        b.strength = 0.92f;
    });
    l << make("flippad.borrao-texturizado", "Borrão texturizado", "Mistura", K::Smudge, 30, 0.9f, [](BrushSettings& b) {
        b.shape = BrushShape::Grain;
        b.grain = 0.6f;
        b.hardness = 0.6f;
        b.strength = 0.7f;
    });
    return l;
}

QStringList BrushLibrary::factoryFavorites()
{
    return {QStringLiteral("flippad.caneta"), QStringLiteral("flippad.grafite"), QStringLiteral("flippad.nanquim"),
            QStringLiteral("flippad.aerografo"), QStringLiteral("flippad.dedo")};
}

BrushLibrary::BrushLibrary()
    : presets_(factoryPresets())
{
    for (const QString& id : factoryFavorites())
        favorites_.insert(id);
}

QStringList BrushLibrary::categories() const
{
    QStringList out;
    for (const BrushPreset& p : presets_)
        if (p.category != kCustomCategory && !out.contains(p.category))
            out << p.category;
    for (const BrushPreset& p : presets_)
        if (p.category == kCustomCategory) {
            out << kCustomCategory;
            break;
        }
    return out;
}

QList<BrushPreset> BrushLibrary::inCategory(const QString& category) const
{
    QList<BrushPreset> out;
    for (const BrushPreset& p : presets_)
        if (p.category == category)
            out << p;
    return out;
}

QList<BrushPreset> BrushLibrary::favorites() const
{
    QList<BrushPreset> out;
    for (const BrushPreset& p : presets_)
        if (favorites_.contains(p.id))
            out << p;
    return out;
}

const BrushPreset* BrushLibrary::find(const QString& id) const
{
    for (const BrushPreset& p : presets_)
        if (p.id == id)
            return &p;
    return nullptr;
}

bool BrushLibrary::setFavorite(const QString& id, bool favorite)
{
    if (!find(id) || favorites_.contains(id) == favorite)
        return false;
    if (favorite)
        favorites_.insert(id);
    else
        favorites_.remove(id);
    return true;
}

bool BrushLibrary::update(const QString& id, const BrushSettings& settings, float stabilization)
{
    for (BrushPreset& p : presets_) {
        if (p.id != id)
            continue;
        BrushSettings s = settings;
        s.width = qBound(1.f, s.width, BrushSettings::kMaxUiWidth);
        s.opacity = qBound(0.f, s.opacity, 1.f);
        s.tool = ToolType::Brush;
        s.color = BrushSettings{}.color;
        if (p.kind == BrushPreset::Kind::Smudge)
            s.engine = BrushEngine::Dab;
        const float stab = qBound(0.f, stabilization, 1.f);
        if (p.settings == s && p.stabilization == stab)
            return false;
        p.settings = s;
        p.stabilization = stab;
        return true;
    }
    return false;
}

QString BrushLibrary::uniqueId(const QString& base) const
{
    QString id = base;
    while (id.isEmpty() || find(id))
        id = QStringLiteral("usuario.") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(13);
    return id;
}

QString BrushLibrary::uniqueName(const QString& base) const
{
    const QString clean = base.trimmed().isEmpty() ? QStringLiteral("Pincel") : base.trimmed().left(60);
    const auto taken = [this](const QString& n) {
        for (const BrushPreset& p : presets_)
            if (p.name.compare(n, Qt::CaseInsensitive) == 0)
                return true;
        return false;
    };
    if (!taken(clean))
        return clean;
    for (int i = 2;; ++i)
        if (!taken(QStringLiteral("%1 (%2)").arg(clean).arg(i)))
            return QStringLiteral("%1 (%2)").arg(clean).arg(i);
}

QString BrushLibrary::createCustom(const QString& name, BrushPreset::Kind kind, const BrushSettings& settings, float stabilization)
{
    BrushPreset p;
    p.id = uniqueId(QString());
    p.name = uniqueName(name);
    p.category = kCustomCategory;
    p.kind = kind;
    p.builtin = false;
    presets_ << p;
    update(p.id, settings, stabilization);
    return p.id;
}

bool BrushLibrary::rename(const QString& id, const QString& name)
{
    for (BrushPreset& p : presets_) {
        if (p.id != id || p.builtin)
            continue;
        const QString clean = name.trimmed().left(60);
        if (clean.isEmpty() || clean == p.name)
            return false;
        p.name = uniqueName(clean);
        return true;
    }
    return false;
}

bool BrushLibrary::remove(const QString& id)
{
    for (int i = 0; i < presets_.size(); ++i) {
        if (presets_[i].id == id && !presets_[i].builtin) {
            presets_.removeAt(i);
            favorites_.remove(id);
            return true;
        }
    }
    return false;
}

void BrushLibrary::restoreDefaults()
{
    QList<BrushPreset> custom;
    for (const BrushPreset& p : presets_)
        if (!p.builtin)
            custom << p;
    presets_ = factoryPresets() + custom;
    QSet<QString> keep;
    for (const QString& id : std::as_const(favorites_))
        if (!id.startsWith(QLatin1String("flippad.")))
            keep.insert(id); // favoritos entre os pincéis personalizados continuam
    favorites_ = keep;
    for (const QString& id : factoryFavorites())
        favorites_.insert(id);
}

QByteArray BrushLibrary::serialize(const QStringList& onlyIds, bool withState) const
{
    QJsonObject root;
    root["format"] = QStringLiteral("flippad-brushes");
    root["version"] = kFormatVersion;
    QJsonArray list;
    for (const BrushPreset& p : presets_) {
        if (!onlyIds.isEmpty() && !onlyIds.contains(p.id))
            continue;
        QJsonObject o = brushjson::toJson(p);
        if (withState)
            o["builtin"] = p.builtin;
        list.append(o);
    }
    root["presets"] = list;
    if (withState) {
        QJsonArray fav;
        for (const BrushPreset& p : presets_)
            if (favorites_.contains(p.id))
                fav.append(p.id);
        root["favorites"] = fav;
    }
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

static bool parseRoot(const QByteArray& data, QJsonObject* root, QString* error)
{
    if (data.size() > BrushLibrary::kMaxFileBytes) {
        *error = QStringLiteral("arquivo de pincéis grande demais");
        return false;
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        *error = QStringLiteral("não é um arquivo de pincéis do FlipPad (JSON inválido)");
        return false;
    }
    *root = doc.object();
    if (root->value(QLatin1String("format")).toString() != QLatin1String("flippad-brushes")) {
        *error = QStringLiteral("não é um arquivo de pincéis do FlipPad (campo \"format\")");
        return false;
    }
    const QJsonValue v = root->value(QLatin1String("version"));
    if (!v.isDouble() || v.toDouble() != std::floor(v.toDouble()) || v.toInt() < 1) {
        *error = QStringLiteral("versão inválida");
        return false;
    }
    if (v.toInt() > BrushLibrary::kFormatVersion) {
        *error = QStringLiteral("o arquivo foi criado por uma versão mais nova do FlipPad (pincéis versão %1)").arg(v.toInt());
        return false;
    }
    const QJsonArray list = root->value(QLatin1String("presets")).toArray();
    if (!root->value(QLatin1String("presets")).isArray() || list.size() > BrushLibrary::kMaxPresetsPerFile) {
        *error = QStringLiteral("lista de pincéis ausente ou grande demais");
        return false;
    }
    return true;
}

bool BrushLibrary::load(const QByteArray& data, QString* error)
{
    QString why;
    QJsonObject root;
    if (!parseRoot(data, &root, &why)) {
        if (error)
            *error = why;
        return false;
    }
    QList<BrushPreset> loaded = factoryPresets(); // os padrões sempre existem (e podem ter sido ajustados)
    for (const QJsonValue& v : root.value(QLatin1String("presets")).toArray()) {
        const std::optional<BrushPreset> p = brushjson::fromJson(v.toObject(), &why);
        if (!p) {
            if (error)
                *error = why;
            return false;
        }
        bool replaced = false;
        for (BrushPreset& f : loaded) {
            if (f.id == p->id && f.builtin) { // ajustes do usuário sobre um padrão
                f.settings = p->settings;
                f.stabilization = p->stabilization;
                replaced = true;
            }
        }
        if (!replaced) {
            BrushPreset custom = *p;
            custom.builtin = false;
            if (custom.id.startsWith(QLatin1String("flippad.")))
                continue; // padrão que não existe mais: ignora
            bool duplicate = false; // arquivo editado à mão com o mesmo id duas vezes: vale o primeiro
            for (const BrushPreset& q : std::as_const(loaded))
                duplicate = duplicate || q.id == custom.id;
            if (duplicate)
                continue;
            loaded << custom;
        }
    }
    presets_ = loaded;
    favorites_.clear();
    for (const QJsonValue& v : root.value(QLatin1String("favorites")).toArray())
        if (find(v.toString()))
            favorites_.insert(v.toString());
    if (!root.contains(QLatin1String("favorites")))
        for (const QString& id : factoryFavorites())
            favorites_.insert(id);
    return true;
}

bool BrushLibrary::saveFile(const QString& path, QString* error) const
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(serialize()) < 0 || !f.commit()) {
        if (error)
            *error = QStringLiteral("não foi possível gravar %1: %2").arg(path, f.errorString());
        return false;
    }
    return true;
}

bool BrushLibrary::loadFile(const QString& path, QString* error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("não foi possível abrir %1").arg(path);
        return false;
    }
    return load(f.read(kMaxFileBytes + 1), error);
}

bool BrushLibrary::exportFile(const QString& path, const QStringList& ids, QString* error) const
{
    if (ids.isEmpty()) {
        if (error)
            *error = QStringLiteral("nenhum pincel para exportar");
        return false;
    }
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(serialize(ids, false)) < 0 || !f.commit()) {
        if (error)
            *error = QStringLiteral("não foi possível gravar %1: %2").arg(path, f.errorString());
        return false;
    }
    return true;
}

QStringList BrushLibrary::importData(const QByteArray& data, QString* error)
{
    QString why;
    QJsonObject root;
    if (!parseRoot(data, &root, &why)) {
        if (error)
            *error = why;
        return {};
    }
    QList<BrushPreset> incoming;
    for (const QJsonValue& v : root.value(QLatin1String("presets")).toArray()) {
        std::optional<BrushPreset> p = brushjson::fromJson(v.toObject(), &why);
        if (!p) { // tudo ou nada: um pincel inválido recusa o arquivo
            if (error)
                *error = QStringLiteral("pincel inválido no arquivo: %1").arg(why);
            return {};
        }
        incoming << *p;
    }
    if (incoming.isEmpty()) {
        if (error)
            *error = QStringLiteral("o arquivo não tem pincéis");
        return {};
    }
    QStringList created;
    for (BrushPreset p : incoming) {
        p.id = uniqueId(p.id.startsWith(QLatin1String("flippad.")) ? QString() : p.id);
        p.name = uniqueName(p.name);
        p.category = kCustomCategory;
        p.builtin = false;
        presets_ << p;
        created << p.id;
    }
    return created;
}

QStringList BrushLibrary::importFile(const QString& path, QString* error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("não foi possível abrir %1").arg(QFileInfo(path).fileName());
        return {};
    }
    return importData(f.read(kMaxFileBytes + 1), error);
}

} // namespace flippad
