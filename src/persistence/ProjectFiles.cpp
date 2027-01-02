#include "persistence/ProjectFiles.h"
#include "domain/Language.h"

#include <QDir>
#include <QFileInfo>

namespace flippad::projectfiles {

bool isLegacy(const QString& path)
{
    return path.endsWith(QLatin1String(kLegacySuffix));
}

QString nameOf(const QString& path)
{
    QString name = QFileInfo(path).fileName();
    for (const char* suffix : {kLegacySuffix, kSuffix, ".flippad", ".json"}) {
        if (name.endsWith(QLatin1String(suffix))) {
            name.chop(int(qstrlen(suffix)));
            break;
        }
    }
    return name;
}

QString savePathFor(const QString& path)
{
    if (!isLegacy(path))
        return path;
    return QFileInfo(path).absoluteDir().filePath(nameOf(path) + QLatin1String(kSuffix));
}

QString pathForName(const QString& folder, const QString& name)
{
    const QString modern = QDir(folder).filePath(name + QLatin1String(kSuffix));
    const QString legacy = QDir(folder).filePath(name + QLatin1String(kLegacySuffix));
    return !QFileInfo::exists(modern) && QFileInfo::exists(legacy) ? legacy : modern;
}

QStringList names(const QString& folder)
{
    QStringList out;
    const QFileInfoList files = QDir(folder).entryInfoList(
        {QStringLiteral("*") + QLatin1String(kSuffix), QStringLiteral("*") + QLatin1String(kLegacySuffix)}, QDir::Files, QDir::Time);
    for (const QFileInfo& info : files) {
        const QString name = nameOf(info.fileName());
        if (!out.contains(name))
            out.append(name);
    }
    return out;
}

QString newPath(const QString& folder)
{
    for (int n = 1;; ++n) {
        const QString base = say("Projeto %1").arg(n);
        const QString path = QDir(folder).filePath(base + QLatin1String(kSuffix));
        if (!QFileInfo::exists(path) && !QFileInfo::exists(QDir(folder).filePath(base + QLatin1String(kLegacySuffix))))
            return path;
    }
}

} // namespace flippad::projectfiles
