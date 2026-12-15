// MP3 com decodificador próprio (minimp3, CC0; ver third_party/minimp3/LEIAME.md), igual em toda plataforma.
// Antes o MP3 dependia do Qt Multimedia, que pode ficar sem decodificador sem avisar (o plugin preferido não carrega e o Qt
// passa a um "backend" vazio): o arquivo era aceito e a faixa nunca aparecia na timeline.
// Mega Update: sem MINIMP3_ONLY_MP3, o mesmo decodificador lê também MPEG camada I e II (MP1/MP2).
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_NO_STDIO
#include "minimp3_ex.h"

#include "media/AudioCodec.h"

#include <memory>
#include <vector>

namespace flippad::media {

std::optional<PcmAudio> decodeMp3(const QByteArray& data, qint64 maxDurationUs, QString* error, const std::atomic<bool>* cancel)
{
    const auto fail = [error](const QString& why) -> std::optional<PcmAudio> {
        if (error)
            *error = why;
        return std::nullopt;
    };
    // A abertura lê a etiqueta Xing/LAME (atraso e enchimento do codificador: duração exata) ou varre só os cabeçalhos
    // dos quadros. Formato e duração são conferidos ANTES de decodificar e de alocar as amostras.
    mp3dec_ex_t dec;
    const int opened = mp3dec_ex_open_buf(&dec, reinterpret_cast<const uint8_t*>(data.constData()), size_t(data.size()), 0);
    if (opened != 0)
        return fail(opened == MP3D_E_MEMORY ? QStringLiteral("memória insuficiente para ler o MP3")
                                            : QStringLiteral("o arquivo não tem áudio MP3 válido"));
    const std::unique_ptr<mp3dec_ex_t, void (*)(mp3dec_ex_t*)> closer(&dec, mp3dec_ex_close);
    const int channels = dec.info.channels;
    const int rate = dec.info.hz;
    if (dec.samples == 0 || channels < 1 || channels > 2 || rate < kMinSampleRate || rate > kMaxSampleRate)
        return fail(QStringLiteral("o arquivo não tem áudio MP1/MP2/MP3 válido"));
    const qint64 frames = qint64(dec.samples / size_t(channels));
    if (frames * 1'000'000 / rate > maxDurationUs)
        return fail(QStringLiteral("áudio longo demais (o máximo é %1 minutos)").arg(maxDurationUs / 60'000'000));

    PcmAudio out;
    out.sampleRate = rate;
    out.samples.reserve(size_t(dec.samples));
    std::vector<mp3d_sample_t> chunk(size_t(MINIMP3_MAX_SAMPLES_PER_FRAME) * 32); // par: quadros inteiros em mono e estéreo
    for (;;) {
        if (cancel && cancel->load(std::memory_order_relaxed))
            return fail(QStringLiteral("cancelado"));
        const size_t got = mp3dec_ex_read(&dec, chunk.data(), chunk.size());
        if (got > 0)
            appendDownmixed(out, chunk.data(), qint64(got / size_t(channels)), channels);
        if (got < chunk.size())
            break; // fim do arquivo, ou um erro no meio (dec.last_error)
    }
    if (out.isEmpty())
        return fail(QStringLiteral("o arquivo não tem áudio MP3 válido"));
    // Arquivo cortado ou com um trecho estragado: fica o que foi decodificado até ali, como fazem os tocadores.
    return out;
}

} // namespace flippad::media
