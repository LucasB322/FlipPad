#include "media/SoundSynth.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace flippad::media {

namespace {

constexpr int kRate = 44100;
constexpr double kTwoPi = 2.0 * 3.14159265358979323846;

// Gerador determinístico (xorshift): o mesmo som em toda plataforma e a cada geração.
struct Noise {
    quint32 s;
    explicit Noise(quint32 seed) : s(seed ? seed : 0x9E3779B9u) {}
    double next() // -1..1
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return double(s) / 2147483648.0 - 1.0;
    }
};

struct Buffer {
    std::vector<double> v;
    explicit Buffer(double seconds) : v(size_t(std::llround(seconds * kRate)), 0.0) {}
    size_t size() const { return v.size(); }
    double t(size_t i) const { return double(i) / kRate; }
};

// Seno com frequência variável (fase integrada: sem estalos na varredura).
void tone(Buffer& b, double from, double to, double startSec, double lengthSec, double amp, double decay, double curve = 1.0)
{
    double phase = 0;
    const size_t s0 = size_t(std::max(0.0, startSec) * kRate);
    const size_t n = size_t(lengthSec * kRate);
    for (size_t i = 0; i < n && s0 + i < b.size(); ++i) {
        const double u = double(i) / double(std::max<size_t>(1, n - 1));
        const double f = from + (to - from) * std::pow(u, curve);
        phase += kTwoPi * f / kRate;
        const double attack = std::min(1.0, double(i) / (0.004 * kRate)); // 4 ms: sem clique no começo
        b.v[s0 + i] += amp * attack * std::exp(-decay * double(i) / kRate) * std::sin(phase);
    }
}

// Sino: parciais inarmônicas com decaimentos diferentes.
void bell(Buffer& b, double f, double startSec, double amp, double length = 1.6)
{
    const double ratios[] = {1.0, 2.0, 2.76, 5.4};
    const double gains[] = {1.0, 0.45, 0.3, 0.12};
    const double decays[] = {3.0, 4.5, 6.0, 9.0};
    for (int k = 0; k < 4; ++k)
        tone(b, f * ratios[k], f * ratios[k], startSec, length, amp * gains[k], decays[k]);
}

// Corda dedilhada (Karplus-Strong).
void pluck(Buffer& b, double f, double startSec, double amp, Noise& rng, double length = 1.2)
{
    const int period = std::max(2, int(std::lround(kRate / f)));
    std::vector<double> ring(static_cast<size_t>(period), 0.0);
    for (double& x : ring)
        x = rng.next();
    const size_t s0 = size_t(startSec * kRate);
    const size_t n = size_t(length * kRate);
    size_t idx = 0;
    for (size_t i = 0; i < n && s0 + i < b.size(); ++i) {
        const size_t j = (idx + 1) % ring.size();
        const double out = ring[idx];
        ring[idx] = 0.996 * 0.5 * (ring[idx] + ring[j]);
        idx = j;
        b.v[s0 + i] += amp * out;
    }
}

// Ruído filtrado (passa-baixa de um polo) com envelope.
void noiseBurst(Buffer& b, double startSec, double lengthSec, double amp, double cutoff, double decay, Noise& rng,
                double attackSec = 0.002)
{
    const double a = std::exp(-kTwoPi * cutoff / kRate);
    double y = 0;
    const size_t s0 = size_t(startSec * kRate);
    const size_t n = size_t(lengthSec * kRate);
    for (size_t i = 0; i < n && s0 + i < b.size(); ++i) {
        y = (1 - a) * rng.next() + a * y;
        const double attack = std::min(1.0, double(i) / std::max(1.0, attackSec * kRate));
        b.v[s0 + i] += amp * attack * std::exp(-decay * double(i) / kRate) * y * 4.0;
    }
}

// Batida grave (bumbo): seno que desce rápido.
void thump(Buffer& b, double startSec, double amp, double from = 140, double to = 45)
{
    tone(b, from, to, startSec, 0.35, amp, 14.0, 0.35);
}

// Normaliza para o pico pedido, faz fade nas bordas e converte para 16 bits.
PcmAudio finish(Buffer& b, double peak = 0.8, double edgeSec = 0.005)
{
    double maxAbs = 1e-9;
    for (double x : b.v)
        maxAbs = std::max(maxAbs, std::abs(x));
    const size_t edge = size_t(edgeSec * kRate);
    PcmAudio p;
    p.sampleRate = kRate;
    p.channels = 1;
    p.samples.resize(b.size());
    for (size_t i = 0; i < b.size(); ++i) {
        double g = peak / maxAbs;
        if (i < edge)
            g *= double(i) / double(edge);
        if (b.size() - i <= edge)
            g *= double(b.size() - i - 1) / double(edge);
        p.samples[i] = qint16(std::clamp(std::lround(b.v[i] * g * 32767.0), -32768L, 32767L));
    }
    return p;
}

// Ambiente em laço: o fim emenda no começo (cruza os últimos `fade` segundos com o início).
PcmAudio finishLoop(Buffer& b, double fadeSec = 0.4, double peak = 0.6)
{
    const size_t f = size_t(fadeSec * kRate);
    if (b.size() > 2 * f) {
        Buffer out(double(b.size() - f) / kRate);
        for (size_t i = 0; i < out.size(); ++i)
            out.v[i] = b.v[i];
        for (size_t i = 0; i < f; ++i) {
            const double u = double(i) / double(f);
            out.v[i] = b.v[i] * u + b.v[out.size() + i] * (1 - u);
        }
        return finish(out, peak, 0.0);
    }
    return finish(b, peak);
}

} // namespace

QList<QString> builtinSoundKeys()
{
    return {QStringLiteral("pop"),      QStringLiteral("boing"),       QStringLiteral("ding"),   QStringLiteral("whoosh"),
            QStringLiteral("salto"),    QStringLiteral("queda"),       QStringLiteral("clique"), QStringLiteral("brilho"),
            QStringLiteral("chuva"),    QStringLiteral("vento"),       QStringLiteral("mar"),    QStringLiteral("passos"),
            QStringLiteral("batida-porta"), QStringLiteral("papel"),   QStringLiteral("caixinha"), QStringLiteral("violao-pulos")};
}

// idiomas: textos desta tabela
BuiltinSound synthesizeBuiltin(const QString& key)
{
    BuiltinSound s;
    s.key = key;
    quint32 seed = 2166136261u; // FNV-1a da chave: a mesma semente em toda plataforma (o qHash do Qt varia com a CPU)
    for (QChar c : key)
        seed = (seed ^ c.unicode()) * 16777619u;
    Noise rng(seed);
    if (key == QLatin1String("pop")) {
        s.name = QStringLiteral("Pop"), s.category = QStringLiteral("sfx");
        Buffer b(0.18);
        tone(b, 900, 220, 0, 0.18, 1.0, 22.0, 0.5);
        s.pcm = finish(b);
    } else if (key == QLatin1String("boing")) {
        s.name = QStringLiteral("Boing"), s.category = QStringLiteral("sfx");
        Buffer b(0.9);
        double phase = 0;
        for (size_t i = 0; i < b.size(); ++i) { // frequência que sobe e oscila como uma mola
            const double t = b.t(i);
            const double f = 160 + 140 * (1 - std::exp(-t * 6)) + 40 * std::sin(kTwoPi * 9 * t) * std::exp(-t * 3);
            phase += kTwoPi * f / kRate;
            b.v[i] = std::exp(-t * 3.5) * std::sin(phase) * std::min(1.0, t / 0.004);
        }
        s.pcm = finish(b);
    } else if (key == QLatin1String("ding")) {
        s.name = QStringLiteral("Ding"), s.category = QStringLiteral("sfx");
        Buffer b(1.8);
        bell(b, 880, 0, 1.0);
        s.pcm = finish(b);
    } else if (key == QLatin1String("whoosh")) {
        s.name = QStringLiteral("Whoosh"), s.category = QStringLiteral("sfx");
        Buffer b(0.7);
        double y = 0;
        for (size_t i = 0; i < b.size(); ++i) { // ruído com filtro que abre e fecha
            const double u = double(i) / double(b.size());
            const double cutoff = 300 + 3500 * std::sin(3.14159265358979 * u);
            const double a = std::exp(-kTwoPi * cutoff / kRate);
            y = (1 - a) * rng.next() + a * y;
            b.v[i] = y * std::sin(3.14159265358979 * u);
        }
        s.pcm = finish(b);
    } else if (key == QLatin1String("salto")) {
        s.name = QStringLiteral("Salto"), s.category = QStringLiteral("sfx");
        Buffer b(0.35);
        tone(b, 220, 880, 0, 0.35, 1.0, 5.0, 0.7);
        s.pcm = finish(b);
    } else if (key == QLatin1String("queda")) {
        s.name = QStringLiteral("Queda"), s.category = QStringLiteral("sfx");
        Buffer b(1.1);
        tone(b, 1200, 180, 0, 0.9, 0.8, 1.5, 1.4);
        thump(b, 0.9, 1.0, 120, 40);
        noiseBurst(b, 0.9, 0.2, 0.5, 900, 25, rng);
        s.pcm = finish(b);
    } else if (key == QLatin1String("clique")) {
        s.name = QStringLiteral("Clique"), s.category = QStringLiteral("sfx");
        Buffer b(0.06);
        noiseBurst(b, 0, 0.06, 1.0, 6000, 120, rng, 0.0005);
        tone(b, 2400, 1800, 0, 0.03, 0.6, 150);
        s.pcm = finish(b, 0.7, 0.001);
    } else if (key == QLatin1String("brilho")) {
        s.name = QStringLiteral("Brilho mágico"), s.category = QStringLiteral("sfx");
        Buffer b(1.6);
        const double notes[] = {1318.5, 1568.0, 1975.5, 2637.0, 3136.0};
        for (int k = 0; k < 5; ++k)
            bell(b, notes[k], 0.07 * k, 0.5, 1.2);
        s.pcm = finish(b);
    } else if (key == QLatin1String("chuva")) {
        s.name = QStringLiteral("Chuva"), s.category = QStringLiteral("ambience");
        Buffer b(8.4);
        noiseBurst(b, 0, 8.4, 0.25, 2500, 0, rng, 0.5);
        for (int k = 0; k < 340; ++k) { // gotas: estalos curtos espalhados
            const double at = 8.3 * (rng.next() * 0.5 + 0.5);
            noiseBurst(b, at, 0.03, 0.15 + 0.1 * (rng.next() * 0.5 + 0.5), 5000, 160, rng, 0.0005);
        }
        s.pcm = finishLoop(b);
    } else if (key == QLatin1String("vento")) {
        s.name = QStringLiteral("Vento"), s.category = QStringLiteral("ambience");
        Buffer b(8.4);
        double y = 0;
        for (size_t i = 0; i < b.size(); ++i) {
            const double t = b.t(i);
            const double cutoff = 250 + 220 * std::sin(kTwoPi * 0.17 * t) + 120 * std::sin(kTwoPi * 0.41 * t + 1.0);
            const double a = std::exp(-kTwoPi * std::max(60.0, cutoff) / kRate);
            y = (1 - a) * rng.next() + a * y;
            b.v[i] = y * (0.6 + 0.4 * std::sin(kTwoPi * 0.23 * t));
        }
        s.pcm = finishLoop(b);
    } else if (key == QLatin1String("mar")) {
        s.name = QStringLiteral("Mar"), s.category = QStringLiteral("ambience");
        Buffer b(10.4);
        double y = 0;
        for (size_t i = 0; i < b.size(); ++i) { // ondas: ruído que cresce e quebra a cada ~5 s
            const double t = b.t(i);
            const double swell = std::pow(0.5 + 0.5 * std::sin(kTwoPi * t / 5.0 - 1.2), 2.2);
            const double cutoff = 300 + 1800 * swell;
            const double a = std::exp(-kTwoPi * cutoff / kRate);
            y = (1 - a) * rng.next() + a * y;
            b.v[i] = y * (0.15 + swell);
        }
        s.pcm = finishLoop(b);
    } else if (key == QLatin1String("passos")) {
        s.name = QStringLiteral("Passos"), s.category = QStringLiteral("foley");
        Buffer b(2.4);
        for (int k = 0; k < 4; ++k) {
            const double at = 0.1 + 0.55 * k;
            thump(b, at, 0.9, 110, 50);
            noiseBurst(b, at, 0.08, 0.4, 1800, 60, rng);
        }
        s.pcm = finish(b);
    } else if (key == QLatin1String("batida-porta")) {
        s.name = QStringLiteral("Batidas na porta"), s.category = QStringLiteral("foley");
        Buffer b(1.2);
        for (double at : {0.05, 0.3, 0.55}) {
            thump(b, at, 1.0, 190, 90);
            noiseBurst(b, at, 0.05, 0.6, 2500, 90, rng, 0.0005);
        }
        s.pcm = finish(b);
    } else if (key == QLatin1String("papel")) {
        s.name = QStringLiteral("Papel amassado"), s.category = QStringLiteral("foley");
        Buffer b(1.4);
        for (int k = 0; k < 60; ++k) {
            const double at = 1.3 * (rng.next() * 0.5 + 0.5);
            noiseBurst(b, at, 0.04, 0.3 + 0.4 * (rng.next() * 0.5 + 0.5), 4000 + 3000 * (rng.next() * 0.5 + 0.5), 90, rng, 0.0005);
        }
        s.pcm = finish(b);
    } else if (key == QLatin1String("caixinha")) {
        s.name = QStringLiteral("Caixinha de música"), s.category = QStringLiteral("music");
        Buffer b(8.6);
        // melodia original em dó maior, 120 bpm (colcheias): sem citar nenhuma música existente
        const int melody[] = {0, 4, 7, 12, 11, 7, 9, 7, 5, 4, 5, 7, 4, 2, 0, -1, 0, 4, 7, 9, 7, 4, 5, 2,
                              4, 7, 12, 11, 9, 7, 4, 2, 0, -1};
        double at = 0;
        for (int st : melody) {
            if (st >= 0)
                bell(b, 523.25 * std::pow(2.0, st / 12.0), at, 0.5, 1.2);
            at += 0.25;
        }
        s.pcm = finish(b, 0.7);
    } else if (key == QLatin1String("violao-pulos")) {
        s.name = QStringLiteral("Violão saltitante"), s.category = QStringLiteral("music");
        Buffer b(8.4);
        // acordes original C-Am-F-G dedilhados, 100 bpm
        const double chords[4][3] = {{261.6, 329.6, 392.0}, {220.0, 261.6, 329.6}, {174.6, 220.0, 261.6}, {196.0, 246.9, 293.7}};
        double at = 0;
        for (int bar = 0; bar < 4; ++bar) {
            for (int beat = 0; beat < 8; ++beat) {
                const double f = chords[bar][beat % 3] * (beat == 0 ? 0.5 : 1.0);
                pluck(b, f, at, beat == 0 ? 0.9 : 0.55, rng);
                at += 0.3;
            }
            thump(b, at - 2.4, 0.35, 90, 50);
        }
        s.pcm = finish(b, 0.7);
    }
    return s;
}
// idiomas: fim

} // namespace flippad::media
