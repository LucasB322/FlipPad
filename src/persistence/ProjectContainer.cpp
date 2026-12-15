#include "persistence/ProjectContainer.h"

#include <cstring>

#include <QCryptographicHash>
#include <QFile>
#include <QIODevice>
#include <QtEndian>

namespace flippad::container {

namespace {

constexpr qint64 kHeaderBytes = 12; // etiqueta + tamanho

QString sha1Name(const QByteArray& data)
{
    return QStringLiteral("sha1-") + QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha1).toHex());
}

} // namespace

bool isContainer(const QByteArray& head)
{
    return head.size() >= 8 && std::memcmp(head.constData(), kMagic, 8) == 0;
}

Contents read(QIODevice* device, qint64 maxTotalBytes)
{
    Contents out;
    const auto fail = [&out](const QString& why) {
        out.error = why;
        out.json.clear();
        out.blobs.clear();
        return out;
    };
    const qint64 total = device->size();
    if (total > maxTotalBytes)
        return fail(QStringLiteral("arquivo grande demais (%1 bytes)").arg(total));
    if (!isContainer(device->read(8)))
        return fail(QStringLiteral("não é um projeto do FlipPad (cabeçalho desconhecido)"));
    bool ended = false;
    while (!ended) {
        const QByteArray header = device->read(kHeaderBytes);
        if (header.size() < kHeaderBytes)
            return fail(QStringLiteral("arquivo truncado: falta o bloco final"));
        const QByteArray tag = header.left(4);
        const quint64 length = qFromLittleEndian<quint64>(header.constData() + 4);
        if (length > quint64(total - device->pos()))
            return fail(QStringLiteral("arquivo truncado: o bloco \"%1\" passa do fim do arquivo").arg(QString::fromLatin1(tag)));
        if (tag == "END!") {
            if (length != 0)
                return fail(QStringLiteral("bloco final malformado"));
            ended = true;
        } else if (tag == "JSON") {
            if (!out.json.isNull() || !out.blobs.isEmpty())
                return fail(QStringLiteral("o projeto precisa ser o primeiro e único bloco JSON"));
            out.json = device->read(qint64(length));
            if (out.json.size() != qint64(length))
                return fail(QStringLiteral("falha ao ler o projeto"));
        } else if (tag == "BLOB") {
            if (length < 3)
                return fail(QStringLiteral("bloco de mídia malformado"));
            const QByteArray sizeBytes = device->read(2);
            const quint16 nameLength = qFromLittleEndian<quint16>(sizeBytes.constData());
            if (nameLength == 0 || qint64(nameLength) + 2 > qint64(length))
                return fail(QStringLiteral("bloco de mídia malformado"));
            const QString name = QString::fromUtf8(device->read(nameLength));
            const qint64 dataLength = qint64(length) - 2 - nameLength;
            QByteArray data = device->read(dataLength);
            if (data.size() != dataLength)
                return fail(QStringLiteral("falha ao ler a mídia \"%1\"").arg(name));
            if (out.blobs.contains(name))
                return fail(QStringLiteral("mídia repetida no arquivo: %1").arg(name));
            if (name.startsWith(QLatin1String("sha1-")) && sha1Name(data) != name)
                return fail(QStringLiteral("mídia corrompida (o conteúdo não confere): %1").arg(name));
            out.blobs.insert(name, std::move(data));
        } else { // bloco opcional de uma versão futura: pula
            if (!device->seek(device->pos() + qint64(length)))
                return fail(QStringLiteral("falha ao pular um bloco desconhecido"));
        }
    }
    if (out.json.isNull())
        return fail(QStringLiteral("arquivo sem o projeto (bloco JSON)"));
    return out;
}

bool Writer::put(const char* data, qint64 size)
{
    if (ok_ && device_->write(data, size) != size)
        ok_ = false;
    return ok_;
}

bool Writer::begin()
{
    return put(kMagic, 8);
}

bool Writer::beginChunk(const char tag[4])
{
    if (!put(tag, 4))
        return false;
    const char zero[8] = {};
    if (!put(zero, 8))
        return false;
    chunkStart_ = device_->pos();
    return true;
}

bool Writer::endChunk()
{
    if (!ok_ || chunkStart_ < 0)
        return ok_ = false;
    const qint64 end = device_->pos();
    char size[8];
    qToLittleEndian<quint64>(quint64(end - chunkStart_), size);
    if (!device_->seek(chunkStart_ - 8) || !put(size, 8) || !device_->seek(end))
        return ok_ = false;
    chunkStart_ = -1;
    return true;
}

bool Writer::blob(const QString& name, const QByteArray& data)
{
    const QByteArray utf8 = name.toUtf8();
    if (utf8.isEmpty() || utf8.size() > 0xFFFF)
        return ok_ = false;
    char header[14];
    std::memcpy(header, "BLOB", 4);
    qToLittleEndian<quint64>(quint64(2 + utf8.size() + data.size()), header + 4);
    qToLittleEndian<quint16>(quint16(utf8.size()), header + 12);
    return put(header, 14) && put(utf8.constData(), utf8.size()) && put(data.constData(), data.size());
}

bool Writer::finish()
{
    char tail[12] = {'E', 'N', 'D', '!'};
    std::memset(tail + 4, 0, 8);
    return put(tail, 12);
}

bool endsCleanly(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.size() < 8 + kHeaderBytes)
        return false;
    if (!isContainer(f.read(8)))
        return false;
    f.seek(f.size() - kHeaderBytes);
    const QByteArray tail = f.read(kHeaderBytes);
    return tail.startsWith("END!") && tail.mid(4) == QByteArray(8, '\0');
}

QByteArray jsonOfFile(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    if (!isContainer(f.peek(8)))
        return f.readAll();
    const Contents box = read(&f, f.size());
    return box.ok() ? box.json : QByteArray();
}

} // namespace flippad::container
