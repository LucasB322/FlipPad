#include "media/FontFile.h"

#include <algorithm>

namespace flippad::media {

QString FontFileInfo::embeddingLabel() const
{
    switch (embedding) {
    case FontEmbedding::Installable: return bitmapOnly ? QStringLiteral("só bitmaps") : QStringLiteral("instalável");
    case FontEmbedding::Editable: return bitmapOnly ? QStringLiteral("só bitmaps") : QStringLiteral("editável");
    case FontEmbedding::PreviewPrint: return QStringLiteral("só visualizar e imprimir");
    case FontEmbedding::Restricted: return QStringLiteral("restrita");
    case FontEmbedding::Unknown: return QStringLiteral("não informada");
    }
    return QString();
}

namespace {

struct Bytes {
    const QByteArray& d;
    bool in(qint64 at, qint64 n) const { return at >= 0 && n >= 0 && at + n <= d.size(); }
    quint32 u16(qint64 at) const { return (quint32(uchar(d[at])) << 8) | uchar(d[at + 1]); }
    quint32 u32(qint64 at) const { return (u16(at) << 16) | u16(at + 2); }
};

int restrictiveness(FontEmbedding e)
{
    switch (e) {
    case FontEmbedding::Installable: return 0;
    case FontEmbedding::Editable: return 1;
    case FontEmbedding::PreviewPrint: return 2;
    case FontEmbedding::Restricted: return 3;
    case FontEmbedding::Unknown: return 4;
    }
    return 4;
}

FontEmbedding embeddingOf(quint16 fsType)
{
    // Bits 0-3 são exclusivos; se vierem vários, vale o MENOS restritivo (regra da especificação).
    const int bits = fsType & 0x000F;
    if (bits == 0)
        return FontEmbedding::Installable;
    if (bits & 0x0008)
        return FontEmbedding::Editable;
    if (bits & 0x0004)
        return FontEmbedding::PreviewPrint;
    return FontEmbedding::Restricted; // 0x0002 (e 0x0001, reservado, tratado como restrição)
}

QString decodeName(const QByteArray& raw, quint32 platform, quint32 encoding)
{
    if (platform == 0 || (platform == 3 && (encoding == 0 || encoding == 1 || encoding == 10))) { // UTF-16BE
        QString s;
        for (qsizetype i = 0; i + 1 < raw.size(); i += 2)
            s.append(QChar(ushort((uchar(raw[i]) << 8) | uchar(raw[i + 1]))));
        return s;
    }
    if (platform == 1 && encoding == 0)
        return QString::fromLatin1(raw); // Mac Roman: ASCII é igual; o resto é aproximado
    return QString();
}

struct SingleFont {
    QStringList families;
    QString fullName, copyright, license, licenseUrl;
    bool hasOs2 = false;
    quint16 fsType = 0;
};

// Uma fonte começando em `base` (0 no TTF/OTF, o deslocamento da coleção no TTC). Os deslocamentos das tabelas são
// SEMPRE a partir do início do arquivo.
QString readFont(const Bytes& b, qint64 base, SingleFont* out)
{
    if (!b.in(base, 12))
        return QStringLiteral("cabeçalho da fonte fora do arquivo");
    const quint32 version = b.u32(base);
    if (version != 0x00010000 && version != 0x4F54544F /*OTTO*/ && version != 0x74727565 /*true*/)
        return QStringLiteral("versão de fonte desconhecida");
    const quint32 numTables = b.u16(base + 4);
    if (numTables == 0 || numTables > 512 || !b.in(base + 12, qint64(numTables) * 16))
        return QStringLiteral("diretório de tabelas inválido");
    qint64 nameOff = -1, nameLen = 0, os2Off = -1, os2Len = 0;
    for (quint32 i = 0; i < numTables; ++i) {
        const qint64 rec = base + 12 + qint64(i) * 16;
        const quint32 tag = b.u32(rec);
        const qint64 off = b.u32(rec + 8), len = b.u32(rec + 12);
        if (!b.in(off, len))
            return QStringLiteral("tabela fora do arquivo");
        if (tag == 0x6E616D65) // name
            nameOff = off, nameLen = len;
        else if (tag == 0x4F532F32) // OS/2
            os2Off = off, os2Len = len;
    }
    if (os2Off >= 0 && os2Len >= 10) {
        out->hasOs2 = true;
        out->fsType = quint16(b.u16(os2Off + 8));
    }
    if (nameOff < 0 || nameLen < 6)
        return QStringLiteral("fonte sem a tabela de nomes");
    const quint32 count = b.u16(nameOff + 2), storage = b.u16(nameOff + 4);
    if (!b.in(nameOff + 6, qint64(count) * 12) || storage > nameLen)
        return QStringLiteral("tabela de nomes inválida");
    // por id: o melhor registro (Windows/Unicode em inglês primeiro)
    QString best[17];
    int bestScore[17] = {};
    for (quint32 i = 0; i < count; ++i) {
        const qint64 rec = nameOff + 6 + qint64(i) * 12;
        const quint32 platform = b.u16(rec), encoding = b.u16(rec + 2), language = b.u16(rec + 4), id = b.u16(rec + 6);
        const quint32 length = b.u16(rec + 8), offset = b.u16(rec + 10);
        if (id > 16 || !b.in(nameOff + storage + offset, length) || offset + length + storage > nameLen)
            continue;
        const QString text = decodeName(b.d.mid(nameOff + storage + offset, length), platform, encoding).trimmed();
        if (text.isEmpty())
            continue;
        const int score = (platform == 3 ? 4 : platform == 0 ? 3 : 1) * 2 + ((platform == 3 && language == 0x0409) || platform == 0 ? 1 : 0);
        if (score > bestScore[id]) {
            bestScore[id] = score;
            best[id] = text;
        }
    }
    const QString family = !best[16].isEmpty() ? best[16] : best[1]; // família tipográfica (16) ou a de compatibilidade (1)
    if (family.isEmpty())
        return QStringLiteral("fonte sem nome de família");
    out->families = QStringList{family};
    out->fullName = best[4];
    out->copyright = best[0];
    out->license = best[13];
    out->licenseUrl = best[14];
    return QString();
}

} // namespace

FontFileInfo inspectFont(const QByteArray& data)
{
    FontFileInfo info;
    const Bytes b{data};
    if (data.size() < 12) {
        info.error = QStringLiteral("arquivo pequeno demais para ser uma fonte");
        return info;
    }
    const QByteArray tag = data.left(4);
    if (tag == "wOFF" || tag == "wOF2") {
        info.error = QStringLiteral("fontes WOFF/WOFF2 (para a web) não são aceitas: use OTF, TTF ou TTC");
        return info;
    }
    QList<qint64> bases;
    if (tag == "ttcf") {
        info.format = QStringLiteral("ttc");
        const quint32 n = b.u32(8); // tag, versão maior/menor, quantidade de fontes
        if (n == 0 || n > 256 || !b.in(12, qint64(n) * 4)) {
            info.error = QStringLiteral("coleção de fontes (TTC) inválida");
            return info;
        }
        for (quint32 i = 0; i < n; ++i)
            bases.append(b.u32(12 + qint64(i) * 4));
    } else {
        info.format = tag == "OTTO" ? QStringLiteral("otf") : QStringLiteral("ttf");
        bases.append(0);
    }
    int worst = -1;
    for (qint64 base : bases) {
        SingleFont f;
        const QString why = readFont(b, base, &f);
        if (!why.isEmpty()) {
            info.error = (bases.size() > 1 ? QStringLiteral("fonte %1 da coleção: ").arg(info.fontCount + 1) : QString()) + why;
            return info;
        }
        ++info.fontCount;
        for (const QString& family : f.families)
            if (!info.families.contains(family))
                info.families.append(family);
        if (info.fullName.isEmpty())
            info.fullName = f.fullName;
        if (info.copyright.isEmpty())
            info.copyright = f.copyright;
        if (info.license.isEmpty())
            info.license = f.license;
        if (info.licenseUrl.isEmpty())
            info.licenseUrl = f.licenseUrl;
        const FontEmbedding e = f.hasOs2 ? embeddingOf(f.fsType) : FontEmbedding::Unknown;
        const bool bitmap = f.hasOs2 && (f.fsType & 0x0200);
        if (restrictiveness(e) > worst) { // numa coleção vale a fonte MAIS restritiva
            worst = restrictiveness(e);
            info.embedding = e;
            info.fsType = f.fsType;
        }
        info.bitmapOnly = info.bitmapOnly || bitmap;
    }
    return info;
}

} // namespace flippad::media
