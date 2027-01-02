#include "Assets.h"

#include <QFile>

namespace flippad::papercraft::assets {

QByteArray read(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace flippad::papercraft::assets
