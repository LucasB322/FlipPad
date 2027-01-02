#include "export/GifEncoder.h"
#include "domain/Language.h"
#include <climits>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace flippad {

// ------------------------------------------------------------------ paleta

QImage gifPaletteSample(const QImage& finished)
{
    if (finished.width() <= 256 && finished.height() <= 256)
        return finished.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    return finished.scaled(256, 256, Qt::KeepAspectRatio, Qt::FastTransformation) // vizinho mais próximo: não inventa cores
        .convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

namespace {

struct Bin {
    double count = 0;
    double r = 0, g = 0, b = 0; // somas
};

struct Box {
    std::vector<int> bins;
    double weight = 0;
    int lo[3]{}, hi[3]{};
};

void fitBox(Box& box, const std::vector<Bin>& hist)
{
    box.weight = 0;
    for (int c = 0; c < 3; ++c) {
        box.lo[c] = 255;
        box.hi[c] = 0;
    }
    for (int i : box.bins) {
        const Bin& b = hist[size_t(i)];
        box.weight += b.count;
        const int v[3] = {int(b.r / b.count), int(b.g / b.count), int(b.b / b.count)};
        for (int c = 0; c < 3; ++c) {
            box.lo[c] = std::min(box.lo[c], v[c]);
            box.hi[c] = std::max(box.hi[c], v[c]);
        }
    }
}

int weightedDistance(int r1, int g1, int b1, int r2, int g2, int b2)
{
    const int dr = r1 - r2, dg = g1 - g2, db = b1 - b2;
    return 2 * dr * dr + 4 * dg * dg + 3 * db * db;
}

} // namespace

GifPalette buildGifPalette(const QList<QImage>& samples, const GifSettings& settings, bool transparent)
{
    GifPalette palette;
    const int maxColors = std::clamp(settings.colors, GifSettings::kMinColors, GifSettings::kMaxColors);
    if (settings.paletteMode == GifPaletteMode::Custom && !settings.customPalette.isEmpty()) {
        palette.colors = settings.customPalette.mid(0, transparent ? 255 : 256);
        if (transparent)
            palette.transparentIndex = int(palette.colors.size());
        return palette;
    }
    const int target = std::max(1, maxColors - (transparent ? 1 : 0));
    std::vector<Bin> hist(32768);
    for (const QImage& sample : samples) {
        const QImage img = sample.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        for (int y = 0; y < img.height(); ++y) {
            const QRgb* line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
            for (int x = 0; x < img.width(); ++x) {
                const QRgb p = line[x];
                const int a = qAlpha(p);
                if (transparent ? a < settings.alphaThreshold : a == 0)
                    continue;
                const QRgb c = qUnpremultiply(p);
                const int r = qRed(c), g = qGreen(c), b = qBlue(c);
                Bin& bin = hist[size_t((r >> 3) << 10 | (g >> 3) << 5 | (b >> 3))];
                bin.count += 1;
                bin.r += r;
                bin.g += g;
                bin.b += b;
            }
        }
    }
    Box all;
    for (int i = 0; i < int(hist.size()); ++i)
        if (hist[size_t(i)].count > 0)
            all.bins.push_back(i);
    if (all.bins.empty()) { // nada opaco: uma cor qualquer (o papel) para o arquivo ser válido
        palette.colors << qRgb(255, 255, 255);
    } else {
        fitBox(all, hist);
        std::vector<Box> boxes{std::move(all)};
        while (int(boxes.size()) < target) {
            int best = -1;
            double bestScore = 0;
            for (int i = 0; i < int(boxes.size()); ++i) {
                const Box& b = boxes[size_t(i)];
                if (b.bins.size() < 2)
                    continue;
                const int range = std::max({b.hi[0] - b.lo[0], b.hi[1] - b.lo[1], b.hi[2] - b.lo[2]});
                const double score = b.weight * double(range) * double(range) + double(b.bins.size()) * 1e-9;
                if (best < 0 || score > bestScore) {
                    best = i;
                    bestScore = score;
                }
            }
            if (best < 0)
                break; // cada caixa já é uma cor: menos cores que o pedido
            Box& box = boxes[size_t(best)];
            int channel = 0;
            for (int c = 1; c < 3; ++c)
                if (box.hi[c] - box.lo[c] > box.hi[channel] - box.lo[channel])
                    channel = c;
            const auto value = [&](int bin) {
                const Bin& b = hist[size_t(bin)];
                return channel == 0 ? b.r / b.count : channel == 1 ? b.g / b.count : b.b / b.count;
            };
            std::sort(box.bins.begin(), box.bins.end(), [&](int a, int b) { return value(a) < value(b) || (value(a) == value(b) && a < b); });
            double acc = 0;
            size_t cut = 1;
            for (size_t i = 0; i + 1 < box.bins.size(); ++i) {
                acc += hist[size_t(box.bins[i])].count;
                cut = i + 1;
                if (acc >= box.weight / 2)
                    break;
            }
            Box other;
            other.bins.assign(box.bins.begin() + long(cut), box.bins.end());
            box.bins.resize(cut);
            fitBox(box, hist);
            fitBox(other, hist);
            boxes.push_back(std::move(other));
        }
        // médias das caixas + refinamento (k-means sobre as caixas do histograma)
        std::vector<std::array<double, 3>> centers;
        for (const Box& b : boxes) {
            double r = 0, g = 0, bl = 0;
            for (int i : b.bins) {
                r += hist[size_t(i)].r;
                g += hist[size_t(i)].g;
                bl += hist[size_t(i)].b;
            }
            centers.push_back({r / b.weight, g / b.weight, bl / b.weight});
        }
        std::vector<int> used;
        for (const Box& b : boxes)
            used.insert(used.end(), b.bins.begin(), b.bins.end());
        for (int round = 0; round < 3; ++round) {
            std::vector<std::array<double, 4>> sums(centers.size(), {0, 0, 0, 0});
            for (int i : used) {
                const Bin& b = hist[size_t(i)];
                const double r = b.r / b.count, g = b.g / b.count, bl = b.b / b.count;
                size_t best = 0;
                double bestD = 1e18;
                for (size_t k = 0; k < centers.size(); ++k) {
                    const double dr = r - centers[k][0], dg = g - centers[k][1], db = bl - centers[k][2];
                    const double d = 2 * dr * dr + 4 * dg * dg + 3 * db * db;
                    if (d < bestD) {
                        bestD = d;
                        best = k;
                    }
                }
                sums[best][0] += b.r;
                sums[best][1] += b.g;
                sums[best][2] += b.b;
                sums[best][3] += b.count;
            }
            for (size_t k = 0; k < centers.size(); ++k)
                if (sums[k][3] > 0)
                    centers[k] = {sums[k][0] / sums[k][3], sums[k][1] / sums[k][3], sums[k][2] / sums[k][3]};
        }
        for (const auto& c : centers) {
            const QRgb rgb = qRgb(int(std::lround(c[0])), int(std::lround(c[1])), int(std::lround(c[2])));
            if (!palette.colors.contains(rgb))
                palette.colors << rgb;
        }
    }
    if (transparent)
        palette.transparentIndex = int(palette.colors.size());
    return palette;
}

// ------------------------------------------------------------------ quantização e dithering

GifQuantizer::GifQuantizer(GifPalette palette, GifDither dither, double strength, bool transparent, int alphaThreshold)
    : palette_(std::move(palette))
    , dither_(dither)
    , strength_(std::clamp(strength, 0.0, 1.0))
    , transparent_(transparent && palette_.transparentIndex >= 0)
    , alphaThreshold_(std::clamp(alphaThreshold, 1, 255))
    , lut_(size_t(1) << 18, qint16(-1))
{
    for (int i = 0; i < palette_.colors.size(); ++i)
        if (!exact_.contains(palette_.colors[i]))
            exact_.insert(palette_.colors[i], i);
}

int GifQuantizer::nearest(int r, int g, int b) const
{
    const auto it = exact_.constFind(qRgb(r, g, b));
    if (it != exact_.constEnd())
        return *it;
    const size_t key = size_t((r >> 2) << 12 | (g >> 2) << 6 | (b >> 2));
    qint16& cached = lut_[key];
    if (cached >= 0)
        return cached;
    // centro da célula de 6 bits: o resultado não depende de qual cor da célula chegou primeiro (determinístico)
    const int cr = (r & ~3) + 2, cg = (g & ~3) + 2, cb = (b & ~3) + 2;
    int best = 0, bestD = INT_MAX;
    for (int i = 0; i < palette_.colors.size(); ++i) {
        const QRgb c = palette_.colors[i];
        const int d = weightedDistance(cr, cg, cb, qRed(c), qGreen(c), qBlue(c));
        if (d < bestD) {
            bestD = d;
            best = i;
        }
    }
    cached = qint16(best);
    return best;
}

namespace {

constexpr int kBayer8[8][8] = {
    {0, 32, 8, 40, 2, 34, 10, 42},  {48, 16, 56, 24, 50, 18, 58, 26}, {12, 44, 4, 36, 14, 46, 6, 38},
    {60, 28, 52, 20, 62, 30, 54, 22}, {3, 35, 11, 43, 1, 33, 9, 41},  {51, 19, 59, 27, 49, 17, 57, 25},
    {15, 47, 7, 39, 13, 45, 5, 37},  {63, 31, 55, 23, 61, 29, 53, 21}};

int clamp255(double v)
{
    return v <= 0 ? 0 : v >= 255 ? 255 : int(std::lround(v));
}

} // namespace

QByteArray GifQuantizer::indices(const QImage& frame) const
{
    const QImage img = frame.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const int w = img.width(), h = img.height();
    QByteArray out(qsizetype(w) * h, '\0');
    uchar* dst = reinterpret_cast<uchar*>(out.data());
    const int tIndex = palette_.transparentIndex;
    const auto isTransparent = [&](QRgb p) { return transparent_ ? qAlpha(p) < alphaThreshold_ : false; };

    if (dither_ == GifDither::FloydSteinberg) {
        std::vector<float> cur(size_t(w + 2) * 3, 0.f), next(size_t(w + 2) * 3, 0.f);
        for (int y = 0; y < h; ++y) {
            const QRgb* line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
            std::fill(next.begin(), next.end(), 0.f);
            const bool ltr = (y % 2) == 0; // serpentina
            for (int k = 0; k < w; ++k) {
                const int x = ltr ? k : w - 1 - k;
                const QRgb p = line[x];
                if (isTransparent(p)) {
                    dst[qsizetype(y) * w + x] = uchar(tIndex);
                    continue;
                }
                const QRgb c = qUnpremultiply(p);
                float* e = &cur[size_t(x + 1) * 3];
                const int r = clamp255(qRed(c) + e[0]), g = clamp255(qGreen(c) + e[1]), b = clamp255(qBlue(c) + e[2]);
                const int idx = nearest(r, g, b);
                dst[qsizetype(y) * w + x] = uchar(idx);
                const QRgb q = palette_.colors[idx];
                const float er = float(r - qRed(q)), eg = float(g - qGreen(q)), eb = float(b - qBlue(q));
                const int dir = ltr ? 1 : -1;
                const auto spread = [&](std::vector<float>& row, int xx, float f) {
                    if (xx < 0 || xx >= w)
                        return;
                    float* t = &row[size_t(xx + 1) * 3];
                    t[0] += er * f;
                    t[1] += eg * f;
                    t[2] += eb * f;
                };
                spread(cur, x + dir, 7.f / 16);
                spread(next, x - dir, 3.f / 16);
                spread(next, x, 5.f / 16);
                spread(next, x + dir, 1.f / 16);
            }
            std::swap(cur, next);
        }
        return out;
    }
    const int n = std::max(2, int(palette_.colors.size()));
    const double amplitude = dither_ == GifDither::Ordered ? 255.0 / std::max(1.0, std::cbrt(double(n)) - 1.0) * strength_ : 0.0;
    for (int y = 0; y < h; ++y) {
        const QRgb* line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for (int x = 0; x < w; ++x) {
            const QRgb p = line[x];
            if (isTransparent(p)) {
                dst[qsizetype(y) * w + x] = uchar(tIndex);
                continue;
            }
            const QRgb c = qUnpremultiply(p);
            if (amplitude <= 0) {
                dst[qsizetype(y) * w + x] = uchar(nearest(qRed(c), qGreen(c), qBlue(c)));
                continue;
            }
            const double t = ((kBayer8[y & 7][x & 7] + 0.5) / 64.0 - 0.5) * amplitude;
            dst[qsizetype(y) * w + x] = uchar(nearest(clamp255(qRed(c) + t), clamp255(qGreen(c) + t), clamp255(qBlue(c) + t)));
        }
    }
    return out;
}

QImage GifQuantizer::toImage(const QByteArray& indices, QSize size) const
{
    QImage out(size, QImage::Format_ARGB32_Premultiplied);
    const uchar* src = reinterpret_cast<const uchar*>(indices.constData());
    for (int y = 0; y < size.height(); ++y) {
        QRgb* line = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < size.width(); ++x) {
            const int i = src[qsizetype(y) * size.width() + x];
            line[x] = i < palette_.colors.size() ? (palette_.colors[i] | 0xFF000000u) : 0u;
        }
    }
    return out;
}

// ------------------------------------------------------------------ LZW e arquivo

QByteArray gifLzwEncode(const QByteArray& indices, int minCodeSize)
{
    minCodeSize = std::clamp(minCodeSize, 2, 8);
    const int clearCode = 1 << minCodeSize;
    const int endCode = clearCode + 1;
    QByteArray data;
    data.reserve(indices.size() / 2 + 16);
    quint32 bitBuffer = 0;
    int bitCount = 0;
    int codeSize = minCodeSize + 1;
    const auto putCode = [&](int code) {
        bitBuffer |= quint32(code) << bitCount;
        bitCount += codeSize;
        while (bitCount >= 8) {
            data.append(char(bitBuffer & 0xFF));
            bitBuffer >>= 8;
            bitCount -= 8;
        }
    };
    // dicionário: (prefixo << 8 | byte) -> código; tabela aberta de 2^14 posições (até 4096 códigos)
    constexpr int kHash = 1 << 14;
    std::vector<qint32> keys(kHash, -1);
    std::vector<qint16> codes(kHash, 0);
    int nextCode = endCode + 1;
    const auto reset = [&] {
        std::fill(keys.begin(), keys.end(), -1);
        nextCode = endCode + 1;
        codeSize = minCodeSize + 1;
    };
    putCode(clearCode);
    const uchar* src = reinterpret_cast<const uchar*>(indices.constData());
    const qsizetype n = indices.size();
    if (n > 0) {
        int prefix = src[0] & ((1 << minCodeSize) - 1);
        for (qsizetype i = 1; i < n; ++i) {
            const int k = src[i] & ((1 << minCodeSize) - 1);
            const qint32 key = (prefix << 8) | k;
            size_t h = (size_t(key) * 2654435761u) & (kHash - 1);
            while (keys[h] != -1 && keys[h] != key)
                h = (h + 1) & (kHash - 1);
            if (keys[h] == key) {
                prefix = codes[h];
                continue;
            }
            putCode(prefix);
            if (nextCode < 4095) { // como o giflib: limpa antes de usar o código 4095
                keys[h] = key;
                codes[h] = qint16(nextCode);
                // o decodificador aumenta o tamanho do código quando o próximo código não cabe mais
                if (nextCode == (1 << codeSize) && codeSize < 12)
                    ++codeSize;
                ++nextCode;
            } else {
                putCode(clearCode);
                reset();
            }
            prefix = k;
        }
        putCode(prefix);
    }
    putCode(endCode);
    if (bitCount > 0)
        data.append(char(bitBuffer & 0xFF));
    QByteArray out;
    out.reserve(data.size() + data.size() / 255 + 3);
    out.append(char(minCodeSize));
    for (qsizetype i = 0; i < data.size(); i += 255) {
        const qsizetype len = std::min<qsizetype>(255, data.size() - i);
        out.append(char(len));
        out.append(data.constData() + i, len);
    }
    out.append(char(0));
    return out;
}

namespace {

void le16(QByteArray& b, int v)
{
    b.append(char(v & 0xFF));
    b.append(char((v >> 8) & 0xFF));
}

int tableBits(int colors)
{
    int bits = 1;
    while ((1 << bits) < colors && bits < 8)
        ++bits;
    return bits;
}

} // namespace

GifWriter::GifWriter(QIODevice* device, QSize size, GifPalette palette, int loopCount)
    : device_(device)
    , size_(size)
    , palette_(std::move(palette))
    , loopCount_(loopCount)
{
}

bool GifWriter::put(const QByteArray& bytes)
{
    if (device_->write(bytes) != bytes.size()) {
        error_ = say("Falha ao gravar o GIF: %1").arg(device_->errorString());
        return false;
    }
    return true;
}

bool GifWriter::writeHeader()
{
    headerDone_ = true;
    const int bits = tableBits(palette_.size());
    QByteArray h("GIF89a");
    le16(h, size_.width());
    le16(h, size_.height());
    h.append(char(0x80 | ((bits - 1) << 4) | (bits - 1))); // tabela global, resolução, tamanho
    h.append(char(palette_.transparentIndex >= 0 ? palette_.transparentIndex : 0)); // fundo
    h.append(char(0));
    for (int i = 0; i < (1 << bits); ++i) {
        const QRgb c = i < palette_.colors.size() ? palette_.colors[i] : qRgb(0, 0, 0);
        h.append(char(qRed(c)));
        h.append(char(qGreen(c)));
        h.append(char(qBlue(c)));
    }
    // N vezes no total = N-1 repetições (como os navegadores leem); uma vez = sem a extensão
    if (loopCount_ == 0 || loopCount_ > 1) {
        h.append("\x21\xFF\x0BNETSCAPE2.0\x03\x01", 16);
        le16(h, loopCount_ == 0 ? 0 : std::min(65535, loopCount_ - 1));
        h.append(char(0));
    }
    return put(h);
}

bool GifWriter::writeFrame(const Pending& frame, const QByteArray* previous)
{
    const int w = size_.width(), h = size_.height();
    const uchar* cur = reinterpret_cast<const uchar*>(frame.indices.constData());
    const bool transparent = palette_.transparentIndex >= 0;
    // retângulo a gravar
    int x0 = w, y0 = h, x1 = -1, y1 = -1;
    const uchar* prev = previous ? reinterpret_cast<const uchar*>(previous->constData()) : nullptr;
    for (int y = 0; y < h; ++y) {
        const uchar* row = cur + qsizetype(y) * w;
        const uchar* prow = prev ? prev + qsizetype(y) * w : nullptr;
        for (int x = 0; x < w; ++x) {
            const bool keep = transparent ? row[x] != palette_.transparentIndex : (!prow || row[x] != prow[x]);
            if (keep) {
                x0 = std::min(x0, x);
                x1 = std::max(x1, x);
                y0 = std::min(y0, y);
                y1 = std::max(y1, y);
            }
        }
    }
    if (x1 < 0) { // nada a desenhar (tudo transparente ou igual): 1 pixel, só para a duração
        x0 = y0 = 0;
        x1 = y1 = 0;
    }
    const int rw = x1 - x0 + 1, rh = y1 - y0 + 1;
    QByteArray sub(qsizetype(rw) * rh, '\0');
    for (int y = 0; y < rh; ++y)
        std::memcpy(sub.data() + qsizetype(y) * rw, cur + qsizetype(y + y0) * w + x0, size_t(rw));
    QByteArray b;
    b.append("\x21\xF9\x04", 3);
    const int disposal = transparent ? 2 : 1;
    b.append(char((disposal << 2) | (transparent ? 1 : 0)));
    le16(b, frame.delayCs);
    b.append(char(transparent ? palette_.transparentIndex : 0));
    b.append(char(0));
    b.append(char(0x2C));
    le16(b, x0);
    le16(b, y0);
    le16(b, rw);
    le16(b, rh);
    b.append(char(0)); // sem tabela local, sem entrelaçamento
    b.append(gifLzwEncode(sub, std::max(2, tableBits(palette_.size()))));
    if (!put(b))
        return false;
    ++written_;
    return true;
}

bool GifWriter::addFrame(const QByteArray& indices, int delayCs)
{
    if (indices.size() != qsizetype(size_.width()) * size_.height()) {
        error_ = say("Quadro do GIF com tamanho errado.");
        return false;
    }
    if (!headerDone_ && !writeHeader())
        return false;
    delayCs = std::clamp(delayCs, 0, 65535);
    if (havePending_ && pending_.indices == indices && pending_.delayCs + delayCs <= 65535) {
        pending_.delayCs += delayCs; // igual ao anterior: só estende a duração
        return true;
    }
    if (havePending_) {
        if (!writeFrame(pending_, lastWritten_.isEmpty() ? nullptr : &lastWritten_))
            return false;
        lastWritten_ = pending_.indices;
    }
    pending_ = {indices, delayCs};
    havePending_ = true;
    return true;
}

bool GifWriter::finish()
{
    if (!headerDone_ && !writeHeader())
        return false;
    if (havePending_) {
        if (!writeFrame(pending_, lastWritten_.isEmpty() ? nullptr : &lastWritten_))
            return false;
        lastWritten_ = pending_.indices;
        havePending_ = false;
    }
    return put(QByteArray(1, char(0x3B)));
}

} // namespace flippad
