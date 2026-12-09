#include "media/GifImport.h"
#include <climits>
#include <functional>

#include <algorithm>
#include <cmath>

#include <QImageReader>

namespace flippad::media {

qint64 GifInfo::totalMs() const
{
    qint64 t = 0;
    for (const GifFrameInfo& f : frames)
        t += f.delayMs;
    return t;
}

int normalizedDelayMs(int rawDelayCs)
{
    return rawDelayCs <= 1 ? 100 : rawDelayCs * 10;
}

namespace {

struct Cursor {
    const QByteArray& data;
    qsizetype pos = 0;
    bool has(qsizetype n) const { return pos + n <= data.size(); }
    int u8(qsizetype at) const { return uchar(data[at]); }
    int le16(qsizetype at) const { return u8(at) | (u8(at + 1) << 8); }
    // pula sub-blocos (tamanho + bytes ... até um tamanho 0); false se o arquivo acabar antes
    bool skipSubBlocks()
    {
        while (has(1)) {
            const int n = u8(pos);
            ++pos;
            if (n == 0)
                return true;
            if (!has(n))
                return false;
            pos += n;
        }
        return false;
    }
};

} // namespace

GifInfo scanGif(const QByteArray& data, int maxFrames)
{
    GifInfo info;
    Cursor c{data};
    if (!c.has(13) || !(data.startsWith("GIF87a") || data.startsWith("GIF89a"))) {
        info.error = QStringLiteral("não é um GIF (assinatura ausente)");
        return info;
    }
    info.size = QSize(c.le16(6), c.le16(8));
    const int packed = c.u8(10);
    c.pos = 13;
    if (packed & 0x80) {
        const qsizetype table = 3 * (qsizetype(1) << ((packed & 7) + 1));
        if (!c.has(table)) {
            info.error = QStringLiteral("GIF truncado (paleta global)");
            return info;
        }
        c.pos += table;
    }
    GifFrameInfo pending; // valores do último controle gráfico (vale para o próximo quadro)
    bool trailer = false;
    while (c.has(1) && !trailer) {
        const int block = c.u8(c.pos);
        ++c.pos;
        if (block == 0x3B) { // fim
            trailer = true;
        } else if (block == 0x21) { // extensão
            if (!c.has(1)) {
                info.error = QStringLiteral("GIF truncado (extensão)");
                break;
            }
            const int label = c.u8(c.pos);
            ++c.pos;
            if (label == 0xF9 && c.has(6) && c.u8(c.pos) == 4) { // controle gráfico
                const int p = c.u8(c.pos + 1);
                pending.disposal = (p >> 2) & 7;
                pending.transparent = (p & 1) != 0;
                pending.rawDelayCs = c.le16(c.pos + 2);
                pending.delayMs = normalizedDelayMs(pending.rawDelayCs);
                c.pos += 5;
                if (!c.skipSubBlocks()) {
                    info.error = QStringLiteral("GIF truncado (controle gráfico)");
                    break;
                }
            } else if (label == 0xFF && c.has(12) && c.u8(c.pos) == 11 &&
                       (data.mid(c.pos + 1, 11) == "NETSCAPE2.0" || data.mid(c.pos + 1, 11) == "ANIMEXTS1.0")) {
                c.pos += 12;
                if (c.has(4) && c.u8(c.pos) == 3 && c.u8(c.pos + 1) == 1)
                    info.loopCount = c.le16(c.pos + 2);
                if (!c.skipSubBlocks()) {
                    info.error = QStringLiteral("GIF truncado (repetição)");
                    break;
                }
            } else if (!c.skipSubBlocks()) {
                info.error = QStringLiteral("GIF truncado (extensão)");
                break;
            }
        } else if (block == 0x2C) { // imagem
            if (!c.has(9)) {
                info.error = QStringLiteral("GIF truncado (descritor de imagem)");
                break;
            }
            GifFrameInfo frame = pending;
            frame.rect = QRect(c.le16(c.pos), c.le16(c.pos + 2), c.le16(c.pos + 4), c.le16(c.pos + 6));
            const int lp = c.u8(c.pos + 8);
            c.pos += 9;
            if (lp & 0x80) {
                const qsizetype table = 3 * (qsizetype(1) << ((lp & 7) + 1));
                if (!c.has(table)) {
                    info.error = QStringLiteral("GIF truncado (paleta local)");
                    break;
                }
                c.pos += table;
            }
            if (!c.has(1)) {
                info.error = QStringLiteral("GIF truncado (dados da imagem)");
                break;
            }
            ++c.pos; // tamanho mínimo do código LZW
            if (!c.skipSubBlocks()) {
                info.error = QStringLiteral("GIF truncado (dados da imagem)");
                break;
            }
            info.frames.append(frame);
            pending = GifFrameInfo(); // o controle gráfico vale só para a imagem seguinte
            if (info.frames.size() > maxFrames) {
                info.error = QStringLiteral("GIF com quadros demais (mais de %1)").arg(maxFrames);
                break;
            }
        } else {
            info.error = QStringLiteral("GIF com bloco desconhecido (0x%1)").arg(block, 2, 16, QLatin1Char('0'));
            break;
        }
    }
    if (info.error.isEmpty() && info.frames.isEmpty())
        info.error = QStringLiteral("GIF sem nenhuma imagem");
    if (info.error.isEmpty() && info.size.isEmpty())
        info.error = QStringLiteral("GIF com tamanho zero");
    return info;
}

HoldPlan planHolds(const QList<int>& delaysMs, int fps)
{
    HoldPlan plan;
    fps = std::max(1, fps);
    qint64 sourceStart = 0; // ms
    qint64 startTick = 0;
    int minDelay = INT_MAX;
    for (int d : delaysMs) {
        d = std::max(1, d);
        minDelay = std::min(minDelay, d);
        const qint64 sourceEnd = sourceStart + d;
        const qint64 idealEnd = qint64(std::llround(double(sourceEnd) * fps / 1000.0));
        const qint64 hold = std::max<qint64>(1, idealEnd - startTick);
        if (idealEnd - startTick < 1)
            ++plan.stretched;
        const qint64 startMs = qint64(std::llround(double(startTick) * 1000.0 / fps));
        plan.maxErrorMs = std::max(plan.maxErrorMs, int(std::abs(startMs - sourceStart)));
        plan.holds.append(int(std::min<qint64>(hold, 1000)));
        startTick += plan.holds.last();
        sourceStart = sourceEnd;
    }
    plan.sourceMs = sourceStart;
    plan.resultMs = qint64(std::llround(double(startTick) * 1000.0 / fps));
    if (plan.stretched > 0 && minDelay != INT_MAX) {
        const int needed = int(std::ceil(1000.0 / minDelay));
        plan.suggestedFps = needed > fps ? std::min(60, needed) : 0;
    }
    return plan;
}

QString decodeGifFrames(const QString& path, QSize targetSize, const std::atomic<bool>* cancel,
                        const std::function<bool(int, const QImage&, int)>& onFrame, const ImportLimits& limits)
{
    QImageReader reader(path, "gif");
    reader.setDecideFormatFromContent(true);
    reader.setAllocationLimit(limits.allocationLimitMB);
    if (!reader.canRead())
        return QStringLiteral("o GIF não pôde ser lido: %1").arg(reader.errorString());
    const QSize logical = reader.size();
    if (logical.isEmpty() || qint64(logical.width()) * logical.height() > limits.maxSourcePixels)
        return QStringLiteral("GIF com dimensões inválidas ou grandes demais (%1 x %2)").arg(logical.width()).arg(logical.height());
    if (targetSize.isEmpty())
        targetSize = logical;
    for (int index = 0;; ++index) {
        if (cancel && cancel->load(std::memory_order_relaxed))
            return QStringLiteral("cancelado");
        if (index >= limits.maxGifFrames)
            return QStringLiteral("GIF com quadros demais (mais de %1)").arg(limits.maxGifFrames);
        QImage frame;
        if (!reader.read(&frame)) {
            if (index == 0)
                return QStringLiteral("o GIF não pôde ser decodificado: %1").arg(reader.errorString());
            break; // fim (ou o resto do arquivo está corrompido: fica o que foi lido)
        }
        const int delay = reader.nextImageDelay(); // a duração do quadro que acabou de ser lido
        frame = frame.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        if (frame.size() != targetSize)
            frame = frame.scaled(targetSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        if (!onFrame(index, frame, delay <= 10 ? 100 : delay))
            return QStringLiteral("cancelado");
        if (!reader.canRead())
            break;
    }
    return QString();
}

} // namespace flippad::media
