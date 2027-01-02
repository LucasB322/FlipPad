#include "materials/MaterialTile.h"

#include <algorithm>
#include <cmath>

namespace flippad::materials {

namespace {

constexpr double kPi = 3.14159265358979323846;

quint32 mix32(quint32 h)
{
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h;
}

// valor -1..1 no nó (i, j) de uma grade que se repete a cada (li, lj) nós
float lattice(int i, int j, int li, int lj, quint32 salt)
{
    const quint32 a = quint32(((i % li) + li) % li), b = quint32(((j % lj) + lj) % lj);
    return float(mix32(a * 0x9e3779b1u ^ (b + 0x7f4a7c15u) * 0x85ebca6bu ^ salt) & 0xffffu) / 32767.5f - 1.f;
}

float fade(float t) { return t * t * t * (t * (t * 6.f - 15.f) + 10.f); }

qint8 toByte(float v) { return qint8(std::clamp(int(std::lround(v * 127.f)), -127, 127)); }

} // namespace

quint32 Rng::next()
{
    state_ += 0x6D2B79F5u;
    quint32 t = state_;
    t = (t ^ (t >> 15)) * (t | 1u);
    t ^= t + (t ^ (t >> 7)) * (t | 61u);
    return t ^ (t >> 14);
}

TileBuilder::TileBuilder(quint32 seed)
    : tone(size_t(n) * n, 0.f)
    , grain(size_t(n) * n, 0.f)
    , fiber(size_t(n) * n, 0.f)
    , height(size_t(n) * n, 0.f)
    , creaseX(size_t(n) * n, 0.f)
    , creaseY(size_t(n) * n, 0.f)
    , creaseHeight(size_t(n) * n, 0.f)
    , rng(seed)
{
}

quint32 TileBuilder::salt() { return rng.next(); }

void TileBuilder::noise(Field& f, double cell, double amplitude) { noise(f, cell, cell, amplitude); }

void TileBuilder::noise(Field& f, double cellX, double cellY, double amplitude)
{
    const int lx = std::max(1, int(std::lround(n / std::max(1.0, cellX)))), ly = std::max(1, int(std::lround(n / std::max(1.0, cellY))));
    const quint32 s = salt();
    // os pesos de cada coluna são os mesmos em todas as linhas
    std::vector<int> column(n);
    std::vector<float> weight(n);
    for (int x = 0; x < n; ++x) {
        const double u = double(x) * lx / n;
        column[size_t(x)] = int(u);
        weight[size_t(x)] = fade(float(u - int(u)));
    }
    std::vector<float> top(size_t(lx) + 1), bottom(size_t(lx) + 1);
    int loaded = -1;
    for (int y = 0; y < n; ++y) {
        const double v = double(y) * ly / n;
        const int j = int(v);
        const float ty = fade(float(v - j));
        if (j != loaded) {
            for (int i = 0; i <= lx; ++i) {
                top[size_t(i)] = lattice(i, j, lx, ly, s);
                bottom[size_t(i)] = lattice(i, j + 1, lx, ly, s);
            }
            loaded = j;
        }
        float* row = &f[size_t(y) * n];
        for (int x = 0; x < n; ++x) {
            const size_t i = size_t(column[size_t(x)]);
            const float tx = weight[size_t(x)];
            const float a = top[i] + (top[i + 1] - top[i]) * tx, b = bottom[i] + (bottom[i + 1] - bottom[i]) * tx;
            row[x] += float(amplitude) * (a + (b - a) * ty);
        }
    }
}

void TileBuilder::ridges(Field& f, double cell, double amplitude, double sharp, double warp)
{
    Field r(size_t(n) * n, 0.f), wx(size_t(n) * n, 0.f), wy(size_t(n) * n, 0.f);
    noise(r, cell, 1.0);
    noise(wx, cell * 1.3, warp);
    noise(wy, cell * 1.3, warp);
    noise(wx, cell * 0.45, warp * 0.35);
    noise(wy, cell * 0.45, warp * 0.35);
    std::vector<float> curve(1025); // (1 - x)^sharp, tabelado
    for (size_t i = 0; i < curve.size(); ++i)
        curve[i] = float(std::pow(1.0 - double(i) / 1024.0, sharp));
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const size_t i = at(x, y);
            const float px = float(x) + wx[i], py = float(y) + wy[i];
            const int ix = int(std::floor(px)), iy = int(std::floor(py));
            const float fx = px - float(ix), fy = py - float(iy);
            const float top = r[at(ix, iy)] + (r[at(ix + 1, iy)] - r[at(ix, iy)]) * fx;
            const float bottom = r[at(ix, iy + 1)] + (r[at(ix + 1, iy + 1)] - r[at(ix, iy + 1)]) * fx;
            const float v = std::min(1.f, std::abs(top + (bottom - top) * fy));
            f[i] += float(amplitude) * curve[size_t(v * 1024.f)];
        }
}

void TileBuilder::speckle(Field& f, double amplitude)
{
    const quint32 s = salt();
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
            f[at(x, y)] += float(amplitude) * lattice(x, y, n, n, s);
}

void TileBuilder::stampLine(Field& f, double x0, double y0, double x1, double y1, double bend, double width, float value, bool profile)
{
    // uma linha levemente curva (parábola), em pontos de meio pixel; `profile`: perfil de vinco (suave nas margens)
    const double dx = x1 - x0, dy = y1 - y0, len = std::max(1e-6, std::hypot(dx, dy));
    const double nx = -dy / len, ny = dx / len;
    const int reach = int(std::ceil(width * (profile ? 1.6 : 1.0) + 1));
    const int steps = std::max(1, int(std::ceil(len * 1.4)));
    const double share = profile ? 1.0 : 1.0;
    for (int k = 0; k <= steps; ++k) {
        const double t = double(k) / steps, arc = bend * 4 * t * (1 - t);
        const double cx = x0 + dx * t + nx * arc, cy = y0 + dy * t + ny * arc;
        const double ends = std::min(1.0, std::min(t, 1 - t) * len / std::max(1.0, width * 3)); // afina nas pontas
        const int ix = int(std::floor(cx)), iy = int(std::floor(cy));
        for (int oy = -reach; oy <= reach; ++oy)
            for (int ox = -reach; ox <= reach; ++ox) {
                const double d = std::abs((ix + ox + 0.5 - cx) * nx + (iy + oy + 0.5 - cy) * ny);
                const double along = std::abs((ix + ox + 0.5 - cx) * ny - (iy + oy + 0.5 - cy) * nx);
                if (along > 0.75)
                    continue;
                const double w = profile ? std::exp(-(d * d) / (2 * width * width * 0.30)) : std::clamp(width / 2 + 0.5 - d, 0.0, 1.0);
                if (w < 0.01)
                    continue;
                float& p = f[at(ix + ox, iy + oy)];
                const float v = float(value * w * ends * share);
                p = value >= 0 ? std::max(p, v) : std::min(p, v); // cruzamentos não somam
            }
    }
}

void TileBuilder::fibers(Field& f, int count, double minLength, double maxLength, double width, double amplitude, double dark, double spread)
{
    Field light(size_t(n) * n, 0.f), shade(size_t(n) * n, 0.f);
    for (int k = 0; k < count; ++k) {
        const double x = rng.unit() * n, y = rng.unit() * n;
        const double angle = (rng.unit() - 0.5) * kPi * 2 * spread;
        const double len = rng.range(minLength, maxLength);
        const bool isDark = rng.unit() < dark;
        const double strength = amplitude * rng.range(0.35, 1.0);
        stampLine(isDark ? shade : light, x, y, x + std::cos(angle) * len, y + std::sin(angle) * len, rng.range(-0.22, 0.22) * len,
                  width * rng.range(0.7, 1.3), float(isDark ? -strength : strength), false);
    }
    for (size_t i = 0; i < f.size(); ++i)
        f[i] += light[i] + shade[i];
}

void TileBuilder::flutes(Field& f, int waves, double amplitude, double wobble)
{
    Field shift(size_t(n) * n, 0.f);
    noise(shift, 170, 90, wobble * 1024 / (2 * kPi)); // em 1/1024 de volta
    std::vector<float> wave(1024);
    for (size_t i = 0; i < wave.size(); ++i)
        wave[i] = float(amplitude * std::cos(2 * kPi * double(i) / 1024.0));
    for (int y = 0; y < n; ++y) {
        const float turn = float(1024.0 * waves * y / n);
        float* row = &f[size_t(y) * n];
        const float* off = &shift[size_t(y) * n];
        for (int x = 0; x < n; ++x)
            row[x] += wave[size_t(int(std::floor(turn + off[x])) & 1023)];
    }
}

void TileBuilder::facets(double cell, double slope, double edgeTone, double warp)
{
    const int cells = std::max(2, int(std::lround(n / cell)));
    const double side = double(n) / cells;
    struct Facet {
        float x, y, sx, sy;
    };
    std::vector<Facet> grid(size_t(cells) * cells);
    for (int j = 0; j < cells; ++j)
        for (int i = 0; i < cells; ++i) {
            const double angle = rng.unit() * 2 * kPi, tilt = slope * rng.range(0.25, 1.0);
            grid[size_t(j) * cells + i] = {float((i + rng.range(0.08, 0.92)) * side), float((j + rng.range(0.08, 0.92)) * side),
                                           float(std::cos(angle) * tilt), float(std::sin(angle) * tilt)};
        }
    Field wx(size_t(n) * n, 0.f), wy(size_t(n) * n, 0.f);
    noise(wx, cell * 0.8, warp);
    noise(wy, cell * 0.8, warp);
    for (int y = 0; y < n; ++y) {
        for (int x = 0; x < n; ++x) {
            const size_t k = at(x, y);
            const float px = float(x) + wx[k], py = float(y) + wy[k];
            const int ci = int(std::floor(px / float(side))), cj = int(std::floor(py / float(side)));
            float d1 = 1e9f, d2 = 1e9f; // ao quadrado: a raiz só no fim
            const Facet* best = nullptr;
            for (int oj = -1; oj <= 1; ++oj)
                for (int oi = -1; oi <= 1; ++oi) {
                    const int gi = ci + oi, gj = cj + oj;
                    const Facet& c = grid[size_t(((gj % cells) + cells) % cells) * cells + size_t(((gi % cells) + cells) % cells)];
                    // a face mora na célula (gi, gj): traz o centro para perto do ponto, dando a volta no ladrilho
                    const float cx = c.x + float((gi - (((gi % cells) + cells) % cells)) * side);
                    const float cy = c.y + float((gj - (((gj % cells) + cells) % cells)) * side);
                    const float d = (px - cx) * (px - cx) + (py - cy) * (py - cy);
                    if (d < d1) {
                        d2 = d1;
                        d1 = d;
                        best = &c;
                    } else if (d < d2) {
                        d2 = d;
                    }
                }
            creaseX[k] += best->sx;
            creaseY[k] += best->sy;
            const float gap = std::sqrt(d2) - std::sqrt(d1); // distância até a quina entre duas faces
            if (gap < 5.f)
                tone[k] += float(edgeTone) * std::max(0.f, 1.f - gap / 2.4f);
        }
    }
}

void TileBuilder::pressedLines(int count, double width, double depth, double minLength, double maxLength, double toneAlong)
{
    Field line(size_t(n) * n, 0.f);
    for (int k = 0; k < count; ++k) {
        const double x = rng.unit() * n, y = rng.unit() * n, angle = rng.unit() * kPi, len = rng.range(minLength, maxLength);
        stampLine(line, x, y, x + std::cos(angle) * len, y + std::sin(angle) * len, rng.range(-0.05, 0.05) * len, width * rng.range(0.7, 1.4), 1.f, true);
    }
    for (size_t i = 0; i < line.size(); ++i) {
        creaseHeight[i] += float(depth) * line[i];
        tone[i] += float(toneAlong) * line[i];
    }
}

void TileBuilder::foldGrid(int across, int down, double slope, double softness, double wear, double ridge)
{
    Field shake(size_t(n) * n, 0.f), worn(size_t(n) * n, 0.f);
    noise(shake, 120, 2.2); // a dobra feita à mão não é perfeitamente reta
    noise(worn, 7, 1.0);
    // o perfil de uma dobra em passos de 1/8 px, com o sinal de vale ou montanha já dentro
    struct Profile {
        std::vector<float> lean, crease;
    };
    const auto profile = [&](int parts) {
        const double period = double(n) / parts;
        const int steps = int(std::ceil(2 * period * 8));
        Profile p{std::vector<float>(size_t(steps)), std::vector<float>(size_t(steps))};
        for (int i = 0; i < steps; ++i) {
            const double u = double(i) / 8 / period;
            const int k = int(std::floor(u + 0.5));       // a dobra mais próxima
            const double d = (u - k) * period;            // px até ela
            const double side = k % 2 ? -1.0 : 1.0;       // ora vale, ora montanha
            p.lean[size_t(i)] = float(side * std::tanh(d / softness) * (0.35 + 0.65 * std::exp(-std::abs(d) / (period * 0.20))));
            p.crease[size_t(i)] = float(std::exp(-std::abs(d) / 1.1));
        }
        return p;
    };
    const Profile h = profile(across), v = profile(down);
    const auto index = [](float at, const Profile& p) {
        const int size = int(p.lean.size()), i = int(std::floor(at * 8.f)) % size;
        return size_t(i < 0 ? i + size : i);
    };
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const size_t i = at(x, y), ix = index(float(x) + shake[i], h), iy = index(float(y) + shake[i], v);
            creaseX[i] += float(slope) * h.lean[ix];
            creaseY[i] += float(slope) * v.lean[iy];
            const float line = std::max(h.crease[ix], v.crease[iy]);
            tone[i] += float(wear) * line * (0.55f + 0.45f * worn[i]);
            creaseHeight[i] += float(ridge) * line;
        }
}

std::shared_ptr<const Tile> TileBuilder::finish(double reliefGain, double creaseGain) const
{
    auto tile = std::make_shared<Tile>();
    tile->texels.resize(size_t(n) * n);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const size_t i = at(x, y);
            Texel& t = tile->texels[i];
            t.tone = toByte(tone[i]);
            t.grain = toByte(grain[i]);
            t.fiber = toByte(fiber[i]);
            t.slopeX = toByte(float(reliefGain) * (height[at(x + 1, y)] - height[at(x - 1, y)]));
            t.slopeY = toByte(float(reliefGain) * (height[at(x, y + 1)] - height[at(x, y - 1)]));
            t.creaseX = toByte(creaseX[i] + float(creaseGain) * (creaseHeight[at(x + 1, y)] - creaseHeight[at(x - 1, y)]));
            t.creaseY = toByte(creaseY[i] + float(creaseGain) * (creaseHeight[at(x, y + 1)] - creaseHeight[at(x, y - 1)]));
        }
    return tile;
}

} // namespace flippad::materials
