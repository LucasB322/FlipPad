#pragma once
#include <algorithm>
#include <cmath>

#include <QByteArray>
#include <QString>
#include <QtGlobal>

namespace flippad {

// A ÚNICA faixa de áudio complementar da cena (V.3 fase 7). O FlipPad não é editor de áudio: uma faixa, que começa num
// quadro, com início/fim aproveitados do arquivo e volume. O arquivo ORIGINAL (MP3, WAV, ...) fica guardado no projeto,
// sem recompressão; a forma de onda simplificada (`peaks`) também, para aparecer mesmo onde o formato não decodifica.
//
// Tempo: a animação começa em 0; o quadro de índice i começa em (soma das exposições antes dele) / FPS. O áudio toca a
// partir do início do quadro `startFrame`, do ponto `trimStartUs` do arquivo até `trimEndUs`.
struct AudioTrack {
    static constexpr qint64 kMaxDataBytes = 100LL * 1024 * 1024; // arquivo original
    static constexpr qint64 kMaxDurationUs = 15LL * 60 * 1'000'000; // 15 minutos
    static constexpr qint64 kPeakIntervalUs = 10'000;              // um valor da forma de onda a cada 10 ms
    static constexpr qint64 kMinLengthUs = 50'000;                 // trecho mínimo aproveitado
    static constexpr float kMaxVolume = 2.f;                        // 200%
    static constexpr int kMaxNameLength = 200;

    QString name;          // nome do arquivo de origem (exibição)
    QString format;        // wav, aiff, mp3, flac, aac, m4a
    QByteArray data;       // bytes do arquivo original
    qint64 durationUs = 0; // duração do arquivo inteiro
    qint64 trimStartUs = 0;
    qint64 trimEndUs = 0;
    int startFrame = 0;    // índice do quadro onde o áudio começa
    float volume = 1.f;    // 0..kMaxVolume
    QByteArray peaks;      // 0..255 (máximo absoluto, todos os canais) por kPeakIntervalUs

    qint64 lengthUs() const { return trimEndUs - trimStartUs; }

    // Corrige faixas fora dos limites (usado ao editar; a leitura do arquivo RECUSA valores inválidos).
    AudioTrack sanitized() const
    {
        AudioTrack t = *this;
        t.durationUs = std::clamp<qint64>(t.durationUs, 0, kMaxDurationUs);
        t.trimStartUs = std::clamp<qint64>(t.trimStartUs, 0, std::max<qint64>(0, t.durationUs - kMinLengthUs));
        t.trimEndUs = std::clamp<qint64>(t.trimEndUs <= 0 ? t.durationUs : t.trimEndUs, t.trimStartUs + std::min(kMinLengthUs, t.durationUs),
                                         t.durationUs);
        t.startFrame = std::max(0, t.startFrame);
        t.volume = std::isfinite(t.volume) ? std::clamp(t.volume, 0.f, kMaxVolume) : 1.f;
        return t;
    }
    bool isValid() const
    {
        return !data.isEmpty() && data.size() <= kMaxDataBytes && durationUs > 0 && durationUs <= kMaxDurationUs &&
               trimStartUs >= 0 && trimEndUs <= durationUs && lengthUs() >= std::min(kMinLengthUs, durationUs) &&
               startFrame >= 0 && std::isfinite(volume) && volume >= 0.f && volume <= kMaxVolume && name.size() <= kMaxNameLength;
    }
    friend bool operator==(const AudioTrack&, const AudioTrack&) = default;
};

// Fonte importada usada por algum texto e cuja licença PERMITE incorporar (OS/2 fsType instalável ou editável): vai
// dentro do projeto para o texto aparecer igual em outro aparelho. Fontes com incorporação restrita nunca entram aqui.
struct EmbeddedFont {
    static constexpr qint64 kMaxBytes = 32LL * 1024 * 1024;
    static constexpr int kMaxFonts = 32;
    QString family;
    QString fileName;
    QByteArray data;
    friend bool operator==(const EmbeddedFont&, const EmbeddedFont&) = default;
};

} // namespace flippad
