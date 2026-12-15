#pragma once
#include <atomic>
#include <optional>
#include <vector>

#include <QByteArray>
#include <QString>

namespace flippad::media {

// Áudio decodificado: amostras de 16 bits intercaladas (L R L R ...). 16 bits bastam para uma faixa de apoio e cabem
// em metade da memória de float: 10 minutos em estéreo a 48 kHz são ~110 MB.
struct PcmAudio {
    int sampleRate = 0;
    int channels = 0;
    std::vector<qint16> samples;

    qint64 frames() const { return channels > 0 ? qint64(samples.size()) / channels : 0; }
    qint64 durationUs() const { return sampleRate > 0 ? frames() * 1'000'000 / sampleRate : 0; }
    bool isEmpty() const { return samples.empty() || sampleRate <= 0 || channels <= 0; }
};

// Formatos de áudio reconhecidos pelo CONTEÚDO. Com decodificador próprio (igual em toda plataforma): WAV, AIFF, MP3,
// MP1/MP2 e CAF com PCM. Do decodificador da plataforma (FFmpeg no computador, Qt Multimedia no celular): FLAC, AAC, M4A,
// AC3 e CAF comprimido (AAC, ALAC...).
struct AudioFormatInfo {
    QString format;   // wav, aiff, mp3, mp2, caf, flac, aac, m4a, ac3 ("" = desconhecido)
    QString label;
    bool ownDecoder = false;
    QString error;    // reconhecido mas recusado (ex.: Ogg, WMA), com o motivo
};
AudioFormatInfo identifyAudio(const QByteArray& head);
// Idem com o arquivo inteiro: passa por cima da etiqueta ID3 para saber a camada MPEG (MP2 com ID3 continua MP2).
AudioFormatInfo identifyAudioData(const QByteArray& data);
// Formatos que PODEM ter decodificador próprio (o CAF só quando é PCM: confira com identifyAudio(...).ownDecoder).
QStringList audioFormatsHandledHere(); // {"wav","aiff","mp3","mp2","caf"}

constexpr int kMaxAudioChannels = 8;
constexpr int kMinSampleRate = 4000;
constexpr int kMaxSampleRate = 384000;

// Decodificadores próprios. Conferem tudo contra o tamanho do arquivo; recusam durações acima de `maxDurationUs`
// ANTES de alocar. Aceitam: WAV PCM 8/16/24/32 bits e float 32/64 (inclusive WAVE_FORMAT_EXTENSIBLE); AIFF PCM 8/16/24/32
// e AIFF-C "NONE", "sowt" (little-endian), "fl32"/"fl64". Mais de 2 canais são misturados em estéreo.
std::optional<PcmAudio> decodeWav(const QByteArray& data, qint64 maxDurationUs, QString* error);
std::optional<PcmAudio> decodeAiff(const QByteArray& data, qint64 maxDurationUs, QString* error);
// CAF (Core Audio Format, da Apple) com PCM inteiro de 8 a 32 bits ou float 32/64, big ou little-endian. CAF comprimido
// (AAC, ALAC, IMA4...) é recusado aqui com o motivo e vai para o decodificador da plataforma.
std::optional<PcmAudio> decodeCaf(const QByteArray& data, qint64 maxDurationUs, QString* error);
// MPEG áudio camadas I, II e III (MP1, MP2, MP3; MPEG-1/2/2.5, mono ou estéreo), com a etiqueta ID3 e o atraso/enchimento do codificador (Xing/LAME)
// descontados: a duração é a do áudio de verdade. `cancel` é conferido a cada bloco (decodificação em segundo plano).
std::optional<PcmAudio> decodeMp3(const QByteArray& data, qint64 maxDurationUs, QString* error,
                                  const std::atomic<bool>* cancel = nullptr);
std::optional<PcmAudio> decodeOwn(const QString& format, const QByteArray& data, qint64 maxDurationUs, QString* error,
                                  const std::atomic<bool>* cancel = nullptr);

// WAV PCM 16 bits (gravações do microfone).
QByteArray encodeWav(const PcmAudio& audio);

// Mistura para no máximo 2 canais (o que a reprodução usa) e acrescenta amostras.
void appendDownmixed(PcmAudio& out, const qint16* interleaved, qint64 frames, int channels);

// Forma de onda simplificada: um valor 0..255 (maior amplitude absoluta de todos os canais) a cada `intervalUs`.
QByteArray computePeaks(const PcmAudio& audio, qint64 intervalUs);

} // namespace flippad::media
