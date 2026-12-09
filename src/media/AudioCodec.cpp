#include "media/AudioCodec.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <QStringList>

namespace flippad::media {

QStringList audioFormatsHandledHere()
{
    return {QStringLiteral("wav"), QStringLiteral("aiff")};
}

AudioFormatInfo identifyAudio(const QByteArray& h)
{
    AudioFormatInfo info;
    const auto at = [&](int i) { return i < h.size() ? uchar(h[i]) : 0; };
    if (h.size() >= 12 && h.startsWith("RIFF") && h.mid(8, 4) == "WAVE")
        return {QStringLiteral("wav"), QStringLiteral("WAV"), true, {}};
    if (h.size() >= 12 && h.startsWith("FORM") && (h.mid(8, 4) == "AIFF" || h.mid(8, 4) == "AIFC"))
        return {QStringLiteral("aiff"), h.mid(8, 4) == "AIFC" ? QStringLiteral("AIFF-C") : QStringLiteral("AIFF"), true, {}};
    if (h.startsWith("fLaC"))
        return {QStringLiteral("flac"), QStringLiteral("FLAC"), false, {}};
    if (h.startsWith("ID3"))
        return {QStringLiteral("mp3"), QStringLiteral("MP3"), false, {}};
    if (h.size() >= 12 && h.mid(4, 4) == "ftyp") {
        const QByteArray brand = h.mid(8, 4);
        if (brand.startsWith("hei") || brand == "mif1" || brand == "msf1" || brand == "avif" || brand == "hevc")
            return info; // imagem HEIF/AVIF, não áudio
        if (brand.startsWith("qt") || brand == "M4V " || brand == "3gp4" || brand == "3gp5")
            return {QString(), QString(), false, QStringLiteral("vídeo (MOV/M4V/3GP) não é importado como áudio: use M4A, MP3, WAV, AIFF ou FLAC")};
        return {QStringLiteral("m4a"), QStringLiteral("M4A (AAC)"), false, {}};
    }
    if (at(0) == 0xFF && (at(1) & 0xF6) == 0xF0) // ADTS (AAC solto): sincronismo de 12 bits e camada 00
        return {QStringLiteral("aac"), QStringLiteral("AAC"), false, {}};
    if (at(0) == 0xFF && (at(1) & 0xE0) == 0xE0 && ((at(1) >> 1) & 3) != 0) // quadro MPEG de áudio (camada 1-3)
        return {QStringLiteral("mp3"), QStringLiteral("MP3"), false, {}};
    if (h.startsWith("OggS"))
        return {QString(), QString(), false, QStringLiteral("Ogg (Vorbis/Opus) não é suportado: converta para MP3, WAV, AIFF, FLAC ou M4A")};
    if (h.size() >= 16 && uchar(h[0]) == 0x30 && uchar(h[1]) == 0x26 && uchar(h[2]) == 0xB2 && uchar(h[3]) == 0x75)
        return {QString(), QString(), false, QStringLiteral("WMA não é suportado: converta para MP3, WAV, AIFF, FLAC ou M4A")};
    if (h.startsWith("#!AMR") || h.startsWith("caff") || h.startsWith(".snd") || h.startsWith("MThd"))
        return {QString(), QString(), false, QStringLiteral("este formato de áudio não é suportado: use MP3, WAV, AIFF, FLAC, AAC ou M4A")};
    return info;
}

namespace {

constexpr qint16 clamp16(double v)
{
    return qint16(v >= 32767.0 ? 32767 : v <= -32768.0 ? -32768 : (v < 0 ? v - 0.5 : v + 0.5));
}

quint32 le32(const QByteArray& d, qsizetype i)
{
    return quint32(uchar(d[i])) | (quint32(uchar(d[i + 1])) << 8) | (quint32(uchar(d[i + 2])) << 16) | (quint32(uchar(d[i + 3])) << 24);
}
quint32 le16(const QByteArray& d, qsizetype i)
{
    return quint32(uchar(d[i])) | (quint32(uchar(d[i + 1])) << 8);
}
quint32 be32(const QByteArray& d, qsizetype i)
{
    return (quint32(uchar(d[i])) << 24) | (quint32(uchar(d[i + 1])) << 16) | (quint32(uchar(d[i + 2])) << 8) | quint32(uchar(d[i + 3]));
}
quint32 be16(const QByteArray& d, qsizetype i)
{
    return (quint32(uchar(d[i])) << 8) | quint32(uchar(d[i + 1]));
}

enum class Sample { Int, Float };

// Converte `frames` quadros (cada um com `channels` amostras de `bits` bits) em PCM 16 bits estéreo/mono.
bool convert(const char* src, qint64 frames, int channels, int bits, Sample kind, bool bigEndian, PcmAudio* out)
{
    const int bytes = bits / 8;
    std::vector<qint16> frame(size_t(channels), 0);
    std::vector<qint16> tmp;
    const qint64 chunk = 4096;
    tmp.reserve(size_t(chunk * channels));
    for (qint64 f0 = 0; f0 < frames; f0 += chunk) {
        const qint64 n = std::min(chunk, frames - f0);
        tmp.clear();
        for (qint64 f = 0; f < n; ++f) {
            for (int c = 0; c < channels; ++c) {
                const uchar* p = reinterpret_cast<const uchar*>(src) + ((f0 + f) * channels + c) * bytes;
                quint64 raw = 0;
                for (int k = 0; k < bytes; ++k)
                    raw |= quint64(p[bigEndian ? k : bytes - 1 - k]) << (8 * (bytes - 1 - k)); // raw em big-endian lógico
                qint16 v = 0;
                if (kind == Sample::Float) {
                    double x = 0;
                    if (bytes == 4) {
                        const quint32 u = quint32(raw);
                        float fl;
                        std::memcpy(&fl, &u, 4);
                        x = fl;
                    } else {
                        double dl;
                        std::memcpy(&dl, &raw, 8);
                        x = dl;
                    }
                    v = std::isfinite(x) ? clamp16(x * 32767.0) : 0;
                } else if (bytes == 1) {
                    v = qint16((int(raw) - 128) * 256); // WAV de 8 bits é sem sinal (o AIFF de 8 bits chega já corrigido)
                } else {
                    const qint64 shift = 64 - bits;
                    const qint64 s = qint64(raw << shift) >> shift; // estende o sinal
                    v = qint16(s >> (bits - 16));
                }
                tmp.push_back(v);
            }
        }
        appendDownmixed(*out, tmp.data(), n, channels);
    }
    return true;
}

bool fail(QString* error, const QString& why)
{
    if (error)
        *error = why;
    return false;
}

bool checkShape(int channels, double rate, int bits, qint64 frames, qint64 maxDurationUs, QString* error)
{
    if (channels < 1 || channels > kMaxAudioChannels)
        return fail(error, QStringLiteral("quantidade de canais não suportada (%1)").arg(channels));
    if (!(rate >= kMinSampleRate && rate <= kMaxSampleRate))
        return fail(error, QStringLiteral("taxa de amostragem não suportada (%1 Hz)").arg(rate));
    if (bits != 8 && bits != 16 && bits != 24 && bits != 32 && bits != 64)
        return fail(error, QStringLiteral("%1 bits por amostra não é suportado").arg(bits));
    if (frames <= 0)
        return fail(error, QStringLiteral("o arquivo não tem amostras de áudio"));
    if (double(frames) / rate * 1e6 > double(maxDurationUs))
        return fail(error, QStringLiteral("áudio longo demais (%1 min; o máximo é %2 min)")
                               .arg(double(frames) / rate / 60.0, 0, 'f', 1).arg(double(maxDurationUs) / 60e6, 0, 'f', 0));
    return true;
}

} // namespace

void appendDownmixed(PcmAudio& out, const qint16* in, qint64 frames, int channels)
{
    const int outCh = std::min(2, channels);
    if (out.channels == 0)
        out.channels = outCh;
    out.samples.reserve(out.samples.size() + size_t(frames * out.channels));
    for (qint64 f = 0; f < frames; ++f) {
        const qint16* s = in + f * channels;
        if (channels <= 2 && out.channels == channels) {
            for (int c = 0; c < channels; ++c)
                out.samples.push_back(s[c]);
        } else if (out.channels == 1) {
            int sum = 0;
            for (int c = 0; c < channels; ++c)
                sum += s[c];
            out.samples.push_back(qint16(sum / channels));
        } else { // vários canais -> estéreo: pares para a esquerda, ímpares para a direita
            int l = 0, r = 0, nl = 0, nr = 0;
            for (int c = 0; c < channels; ++c)
                (c % 2 == 0 ? (l += s[c], ++nl) : (r += s[c], ++nr));
            out.samples.push_back(qint16(l / std::max(1, nl)));
            out.samples.push_back(qint16(nr ? r / nr : l / std::max(1, nl)));
        }
    }
}

std::optional<PcmAudio> decodeWav(const QByteArray& d, qint64 maxDurationUs, QString* error)
{
    if (d.size() < 12 || !d.startsWith("RIFF") || d.mid(8, 4) != "WAVE")
        return fail(error, QStringLiteral("não é um WAV")), std::nullopt;
    int format = 0, channels = 0, bits = 0, blockAlign = 0;
    quint32 rate = 0;
    qsizetype dataAt = -1;
    qint64 dataLen = 0;
    qsizetype pos = 12;
    while (pos + 8 <= d.size()) {
        const QByteArray id = d.mid(pos, 4);
        qint64 len = le32(d, pos + 4);
        const qsizetype body = pos + 8;
        if (id == "fmt ") {
            if (len < 16 || body + len > d.size())
                return fail(error, QStringLiteral("WAV com cabeçalho de formato inválido")), std::nullopt;
            format = int(le16(d, body));
            channels = int(le16(d, body + 2));
            rate = le32(d, body + 4);
            blockAlign = int(le16(d, body + 12));
            bits = int(le16(d, body + 14));
            if (format == 0xFFFE && len >= 40) // WAVE_FORMAT_EXTENSIBLE: o tipo real está nos 2 primeiros bytes do GUID
                format = int(le16(d, body + 24));
        } else if (id == "data") {
            dataAt = body;
            dataLen = std::min<qint64>(len, d.size() - body); // gravações interrompidas declaram um tamanho maior
            break;
        }
        if (len > d.size()) // tamanho absurdo: o resto do arquivo não é confiável
            break;
        pos = body + len + (len & 1); // blocos têm tamanho par
    }
    if (format == 0 || dataAt < 0)
        return fail(error, QStringLiteral("WAV sem formato ou sem dados")), std::nullopt;
    if (format != 1 && format != 3)
        return fail(error, QStringLiteral("WAV comprimido (código %1) não é suportado: use PCM").arg(format)), std::nullopt;
    const Sample kind = format == 3 ? Sample::Float : Sample::Int;
    if ((kind == Sample::Float && bits != 32 && bits != 64) || blockAlign != channels * (bits / 8) || blockAlign <= 0)
        return fail(error, QStringLiteral("WAV com amostras inconsistentes (%1 bits, bloco %2)").arg(bits).arg(blockAlign)), std::nullopt;
    const qint64 frames = dataLen / blockAlign;
    if (!checkShape(channels, rate, bits, frames, maxDurationUs, error))
        return std::nullopt;
    PcmAudio out;
    out.sampleRate = int(rate);
    out.samples.reserve(size_t(frames * std::min(2, channels)));
    convert(d.constData() + dataAt, frames, channels, bits, kind, false, &out);
    return out;
}

namespace {
double extended80(const QByteArray& d, qsizetype i)
{
    const int exponent = int(be16(d, i) & 0x7FFF);
    const bool negative = (uchar(d[i]) & 0x80) != 0;
    const quint64 mantissa = (quint64(be32(d, i + 2)) << 32) | be32(d, i + 6);
    if (exponent == 0 && mantissa == 0)
        return 0.0;
    const double v = std::ldexp(double(mantissa), exponent - 16383 - 63);
    return negative ? -v : v;
}
} // namespace

std::optional<PcmAudio> decodeAiff(const QByteArray& d, qint64 maxDurationUs, QString* error)
{
    if (d.size() < 12 || !d.startsWith("FORM") || (d.mid(8, 4) != "AIFF" && d.mid(8, 4) != "AIFC"))
        return fail(error, QStringLiteral("não é um AIFF")), std::nullopt;
    const bool aifc = d.mid(8, 4) == "AIFC";
    int channels = 0, bits = 0;
    qint64 frames = 0;
    double rate = 0;
    QByteArray compression = "NONE";
    qsizetype ssnd = -1;
    qint64 ssndLen = 0;
    qsizetype pos = 12;
    while (pos + 8 <= d.size()) {
        const QByteArray id = d.mid(pos, 4);
        const qint64 len = be32(d, pos + 4);
        const qsizetype body = pos + 8;
        if (id == "COMM") {
            if (len < 18 || body + 18 > d.size())
                return fail(error, QStringLiteral("AIFF com cabeçalho inválido")), std::nullopt;
            channels = int(be16(d, body));
            frames = be32(d, body + 2);
            bits = int(be16(d, body + 6));
            rate = extended80(d, body + 8);
            if (aifc && len >= 22 && body + 22 <= d.size())
                compression = d.mid(body + 18, 4);
        } else if (id == "SSND") {
            if (body + 8 > d.size())
                return fail(error, QStringLiteral("AIFF com dados truncados")), std::nullopt;
            const qint64 offset = be32(d, body);
            ssnd = body + 8 + offset;
            ssndLen = std::min<qint64>(len - 8 - offset, d.size() - ssnd);
        }
        if (len > d.size())
            break;
        pos = body + len + (len & 1);
    }
    if (channels == 0 || ssnd < 0 || ssndLen < 0 || ssnd > d.size())
        return fail(error, QStringLiteral("AIFF sem cabeçalho ou sem dados")), std::nullopt;
    Sample kind = Sample::Int;
    bool bigEndian = true;
    if (compression == "sowt") {
        bigEndian = false;
    } else if (compression == "fl32" || compression == "FL32") {
        kind = Sample::Float, bits = 32;
    } else if (compression == "fl64" || compression == "FL64") {
        kind = Sample::Float, bits = 64;
    } else if (compression != "NONE" && compression != "twos" && compression != "in24" && compression != "in32") {
        return fail(error, QStringLiteral("AIFF-C comprimido (\"%1\") não é suportado").arg(QString::fromLatin1(compression))), std::nullopt;
    }
    // AIFF guarda a amostra alinhada à esquerda em bytes inteiros (ex.: 12 bits ocupam 2 bytes)
    const int stored = (bits + 7) / 8 * 8;
    const int blockAlign = channels * stored / 8;
    if (blockAlign <= 0)
        return fail(error, QStringLiteral("AIFF com amostras inconsistentes")), std::nullopt;
    frames = std::min(frames, ssndLen / blockAlign);
    if (!checkShape(channels, rate, stored, frames, maxDurationUs, error))
        return std::nullopt;
    PcmAudio out;
    out.sampleRate = int(std::lround(rate));
    if (stored == 8 && kind == Sample::Int) { // AIFF de 8 bits é COM sinal: passa para o formato sem sinal do conversor
        QByteArray shifted = d.mid(ssnd, frames * blockAlign);
        for (char& c : shifted)
            c = char(uchar(c) ^ 0x80);
        convert(shifted.constData(), frames, channels, 8, kind, true, &out);
    } else {
        convert(d.constData() + ssnd, frames, channels, stored, kind, bigEndian, &out);
    }
    return out;
}

std::optional<PcmAudio> decodeOwn(const QString& format, const QByteArray& data, qint64 maxDurationUs, QString* error)
{
    if (format == QLatin1String("wav"))
        return decodeWav(data, maxDurationUs, error);
    if (format == QLatin1String("aiff"))
        return decodeAiff(data, maxDurationUs, error);
    if (error)
        *error = QStringLiteral("formato sem decodificador próprio: %1").arg(format);
    return std::nullopt;
}

QByteArray encodeWav(const PcmAudio& a)
{
    const quint32 dataBytes = quint32(a.samples.size() * 2);
    QByteArray out;
    out.reserve(44 + int(dataBytes));
    const auto put32 = [&](quint32 v) { for (int i = 0; i < 4; ++i) out.append(char((v >> (8 * i)) & 0xFF)); };
    const auto put16 = [&](quint32 v) { for (int i = 0; i < 2; ++i) out.append(char((v >> (8 * i)) & 0xFF)); };
    out.append("RIFF");
    put32(36 + dataBytes);
    out.append("WAVEfmt ");
    put32(16);
    put16(1);
    put16(quint32(a.channels));
    put32(quint32(a.sampleRate));
    put32(quint32(a.sampleRate * a.channels * 2));
    put16(quint32(a.channels * 2));
    put16(16);
    out.append("data");
    put32(dataBytes);
    for (qint16 s : a.samples)
        put16(quint16(s));
    return out;
}

QByteArray computePeaks(const PcmAudio& a, qint64 intervalUs)
{
    if (a.isEmpty() || intervalUs <= 0)
        return {};
    const double perBucket = double(a.sampleRate) * double(intervalUs) / 1e6;
    const qint64 frames = a.frames();
    const qint64 buckets = qint64(std::ceil(double(frames) / perBucket));
    QByteArray peaks(buckets, 0);
    for (qint64 b = 0; b < buckets; ++b) {
        const qint64 from = qint64(double(b) * perBucket);
        const qint64 to = std::min(frames, qint64(double(b + 1) * perBucket));
        int peak = 0;
        for (qint64 f = from; f < to; ++f)
            for (int c = 0; c < a.channels; ++c)
                peak = std::max(peak, std::abs(int(a.samples[size_t(f * a.channels + c)])));
        peaks[b] = char(std::min(255, (peak * 255 + 16383) / 32767));
    }
    return peaks;
}

} // namespace flippad::media
