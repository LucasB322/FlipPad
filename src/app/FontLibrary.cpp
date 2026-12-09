#include "app/FontLibrary.h"

#include <algorithm>

#include <QCryptographicHash>
#include <QSet>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontInfo>
#include <QGuiApplication>
#include <QStandardPaths>
#include <QVariantMap>

#include "domain/AnimationDocument.h"

namespace flippad {

FontLibrary::FontLibrary(const QString& folder, QObject* parent)
    : QObject(parent)
    , folder_(folder.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/Fontes") : folder)
{
    loadFolder();
}

QStringList FontLibrary::registerData(const QByteArray& data)
{
    const QByteArray key = QCryptographicHash::hash(data, QCryptographicHash::Sha1);
    if (registered_.contains(key))
        return registered_.value(key);
    const int id = QFontDatabase::addApplicationFontFromData(data);
    const QStringList families = id >= 0 ? QFontDatabase::applicationFontFamilies(id) : QStringList();
    if (id >= 0)
        registered_.insert(key, families);
    return families;
}

void FontLibrary::loadFolder()
{
    const QDir dir(folder_);
    const QStringList files = dir.entryList({QStringLiteral("*.ttf"), QStringLiteral("*.otf"), QStringLiteral("*.ttc"),
                                             QStringLiteral("*.TTF"), QStringLiteral("*.OTF"), QStringLiteral("*.TTC")},
                                            QDir::Files, QDir::Name);
    for (const QString& name : files) {
        QFile f(dir.filePath(name));
        if (!f.open(QIODevice::ReadOnly) || f.size() > EmbeddedFont::kMaxBytes)
            continue;
        const QByteArray data = f.readAll();
        const media::FontFileInfo info = media::inspectFont(data);
        if (!info.ok())
            continue; // arquivo estragado na pasta: ignorado (não derruba a abertura)
        for (const QString& family : registerData(data))
            imported_.append(Imported{family, name, f.fileName(), info});
    }
}

QStringList FontLibrary::families() const
{
    QStringList all = QFontDatabase::families();
    for (const QString& f : projectFamilies_)
        if (!all.contains(f))
            all.append(f);
    all.removeDuplicates();
    std::sort(all.begin(), all.end(), [](const QString& a, const QString& b) { return a.localeAwareCompare(b) < 0; });
    return all;
}

QString FontLibrary::defaultFamily() const
{
    return QFontInfo(QGuiApplication::font()).family(); // a família REAL (não um apelido como "Sans Serif")
}

bool FontLibrary::hasFamily(const QString& family) const
{
    if (family.isEmpty())
        return true;
    for (const QString& f : QFontDatabase::families())
        if (f.compare(family, Qt::CaseInsensitive) == 0)
            return true;
    return false;
}

const FontLibrary::Imported* FontLibrary::importedFamily(const QString& family) const
{
    for (const Imported& i : imported_)
        if (i.family == family)
            return &i;
    return nullptr;
}

QVariantList FontLibrary::importedModel() const
{
    QVariantList out;
    for (const Imported& i : imported_) {
        QVariantMap m;
        m[QStringLiteral("family")] = i.family;
        m[QStringLiteral("file")] = i.fileName;
        m[QStringLiteral("format")] = i.info.format.toUpper();
        m[QStringLiteral("embedding")] = i.info.embeddingLabel();
        m[QStringLiteral("canEmbed")] = i.info.canEmbed();
        m[QStringLiteral("license")] = i.info.license;
        m[QStringLiteral("licenseUrl")] = i.info.licenseUrl;
        m[QStringLiteral("copyright")] = i.info.copyright;
        out.append(m);
    }
    return out;
}

QStringList FontLibrary::importFile(const QString& path, QString* error)
{
    const auto fail = [error](const QString& why) {
        if (error)
            *error = why;
        return QStringList();
    };
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return fail(tr("não foi possível abrir a fonte: %1").arg(f.errorString()));
    if (f.size() > EmbeddedFont::kMaxBytes)
        return fail(tr("fonte grande demais (o máximo é %1 MB)").arg(EmbeddedFont::kMaxBytes / (1024 * 1024)));
    const QByteArray data = f.readAll();
    const media::FontFileInfo info = media::inspectFont(data);
    if (!info.ok())
        return fail(tr("fonte inválida: %1").arg(info.error));
    for (const Imported& i : imported_)
        if (info.families.contains(i.family) && QFileInfo(i.path).size() == data.size())
            return fail(tr("a fonte \"%1\" já foi importada").arg(i.family));
    if (!QDir().mkpath(folder_))
        return fail(tr("não foi possível criar a pasta de fontes"));
    const QFileInfo source(path);
    QString name = source.fileName();
    for (int n = 2; QFileInfo::exists(QDir(folder_).filePath(name)); ++n)
        name = QStringLiteral("%1-%2.%3").arg(source.completeBaseName()).arg(n).arg(source.suffix());
    const QString target = QDir(folder_).filePath(name);
    QFile out(target);
    if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size())
        return fail(tr("não foi possível copiar a fonte para a pasta do FlipPad"));
    out.close();
    const QStringList families = registerData(data);
    if (families.isEmpty()) {
        QFile::remove(target);
        return fail(tr("o sistema não conseguiu carregar esta fonte"));
    }
    for (const QString& family : families)
        imported_.append(Imported{family, name, target, info});
    emit changed();
    return families;
}

bool FontLibrary::remove(const QString& family)
{
    bool removed = false;
    for (int i = int(imported_.size()) - 1; i >= 0; --i) {
        if (imported_[i].family != family)
            continue;
        const QString path = imported_[i].path;
        imported_.removeAt(i);
        bool stillUsed = false;
        for (const Imported& other : imported_)
            stillUsed = stillUsed || other.path == path;
        if (!stillUsed)
            QFile::remove(path);
        removed = true;
    }
    if (removed)
        emit changed();
    return removed;
}

std::optional<EmbeddedFont> FontLibrary::embeddable(const QString& family) const
{
    const Imported* i = importedFamily(family);
    if (!i || !i->info.canEmbed())
        return std::nullopt;
    QFile f(i->path);
    if (!f.open(QIODevice::ReadOnly))
        return std::nullopt;
    return EmbeddedFont{family, i->fileName, f.readAll()};
}

void FontLibrary::registerProjectFonts(const QList<EmbeddedFont>& fonts)
{
    bool any = false;
    for (const EmbeddedFont& f : fonts) {
        if (hasFamily(f.family))
            continue;
        const media::FontFileInfo info = media::inspectFont(f.data);
        if (!info.ok() || !info.canEmbed())
            continue; // o arquivo diz que a fonte não podia ter sido incorporada: não é usada
        for (const QString& family : registerData(f.data)) {
            if (!projectFamilies_.contains(family))
                projectFamilies_.append(family);
            any = true;
        }
    }
    if (any)
        emit changed();
}

QStringList FontLibrary::missingFamilies(const AnimationDocument& document) const
{
    QStringList missing;
    QSet<const CelContent*> seen;
    for (int i = 0; i < document.frameCount(); ++i) {
        for (const CelPtr& cel : document.frameAt(i).cels()) {
            if (!cel || seen.contains(cel.get()))
                continue;
            seen.insert(cel.get());
            for (const Stroke& s : cel->strokes())
                if (s.isText() && !s.text.family.isEmpty() && !missing.contains(s.text.family) && !hasFamily(s.text.family))
                    missing.append(s.text.family);
        }
    }
    return missing;
}

} // namespace flippad
