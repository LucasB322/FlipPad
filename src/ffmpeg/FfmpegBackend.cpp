#include "ffmpeg/FfmpegBackend.h"

#include <algorithm>
#include <cstring>
#include <mutex>
#include <vector>

#include <QFile>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libavutil/pixdesc.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

namespace flippad {

namespace {

QString averror(int code)
{
    char buf[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(code, buf, sizeof buf);
    return QString::fromUtf8(buf);
}

// Silencia o log da libav enquanto testa encoders (falhas esperadas, ex.: NVENC sem placa).
struct QuietLog {
    int previous = av_log_get_level();
    QuietLog() { av_log_set_level(AV_LOG_QUIET); }
    ~QuietLog() { av_log_set_level(previous); }
};

// Formatos aceitos por um encoder. FFmpeg 7.1+ (libavcodec 61.13) tem avcodec_get_supported_config; os campos
// AVCodec::pix_fmts/sample_fmts foram marcados obsoletos ali e saem nas versões seguintes.
const AVPixelFormat* supportedPixelFormats(const AVCodec* codec)
{
#if LIBAVCODEC_VERSION_INT >= AV_VERSION_INT(61, 13, 100)
    const void* list = nullptr;
    int count = 0;
    if (avcodec_get_supported_config(nullptr, codec, AV_CODEC_CONFIG_PIX_FORMAT, 0, &list, &count) < 0)
        return nullptr;
    return static_cast<const AVPixelFormat*>(list); // terminada em AV_PIX_FMT_NONE; nulo = qualquer um
#else
    return codec->pix_fmts;
#endif
}

const AVSampleFormat* supportedSampleFormats(const AVCodec* codec)
{
#if LIBAVCODEC_VERSION_INT >= AV_VERSION_INT(61, 13, 100)
    const void* list = nullptr;
    int count = 0;
    if (avcodec_get_supported_config(nullptr, codec, AV_CODEC_CONFIG_SAMPLE_FORMAT, 0, &list, &count) < 0)
        return nullptr;
    return static_cast<const AVSampleFormat*>(list);
#else
    return codec->sample_fmts;
#endif
}

AVPixelFormat pickFormat(const AVCodec* codec, std::initializer_list<AVPixelFormat> preferred)
{
    const AVPixelFormat* formats = supportedPixelFormats(codec);
    if (!formats)
        return *preferred.begin();
    for (AVPixelFormat want : preferred)
        for (const AVPixelFormat* p = formats; *p != AV_PIX_FMT_NONE; ++p)
            if (*p == want)
                return want;
    return AV_PIX_FMT_NONE;
}

AVPixelFormat opaqueFormat(const AVCodec* codec, VideoCodec kind)
{
    if (kind == VideoCodec::ProRes)
        return pickFormat(codec, {AV_PIX_FMT_YUV422P10LE, AV_PIX_FMT_P210LE, AV_PIX_FMT_YUV444P10LE});
    return pickFormat(codec, {AV_PIX_FMT_YUV420P, AV_PIX_FMT_NV12});
}

AVPixelFormat alphaFormat(const AVCodec* codec, VideoCodec kind)
{
    if (kind == VideoCodec::H264)
        return AV_PIX_FMT_NONE;
    if (kind == VideoCodec::Hevc && QByteArray(codec->name) != "hevc_videotoolbox")
        return AV_PIX_FMT_NONE; // só o HEVC da Apple grava alfa
    return pickFormat(codec, {AV_PIX_FMT_YUVA444P10LE, AV_PIX_FMT_BGRA});
}

bool isHardware(const QByteArray& name)
{
    return !name.startsWith("lib") && name != "prores_ks" && name != "prores_aw";
}

int bitrateFor(QSize size, int fps, ExportQuality q)
{
    const double bpp = q == ExportQuality::Low ? 0.05 : q == ExportQuality::Medium ? 0.1 : q == ExportQuality::High ? 0.18 : 0.3;
    return int(std::clamp(double(size.width()) * size.height() * fps * bpp, 300'000.0, 200'000'000.0));
}

// Opções de qualidade de cada encoder (o resto fica no padrão do encoder).
void applyQuality(AVCodecContext* ctx, AVDictionary** opts, const QByteArray& name, VideoCodec codec, ExportQuality q,
                  ProResProfile profile, bool alpha)
{
    const int qi = int(q);
    if (name == "libx264") {
        static const char* crf[] = {"28", "23", "18", "14"};
        av_dict_set(opts, "crf", crf[qi], 0);
        av_dict_set(opts, "preset", q == ExportQuality::Max ? "slow" : "medium", 0);
        av_dict_set(opts, "tune", "animation", 0);
        // memória: com os padrões, o x264 sozinho chega a ~1,9 GB em 4K e ~0,5 GB em 1080p (medido com o ffmpeg de
        // linha de comando). Acima de 1080p: menos quadros de antecipação, B-frames e referências (~0,8 GB em 4K).
        const qint64 pixels = qint64(ctx->width) * ctx->height;
        if (pixels > 1920LL * 1088)
            av_dict_set(opts, "x264-params", "rc-lookahead=10:bframes=3:ref=3", 0);
        else if (pixels > 1280LL * 720)
            av_dict_set(opts, "x264-params", "rc-lookahead=20", 0);
    } else if (name == "libx265") {
        static const char* crf[] = {"30", "26", "22", "18"};
        av_dict_set(opts, "crf", crf[qi], 0);
        av_dict_set(opts, "preset", q == ExportQuality::Max ? "slow" : "medium", 0);
        const qint64 pixels = qint64(ctx->width) * ctx->height;
        av_dict_set(opts, "x265-params", pixels > 1920LL * 1088 ? "log-level=error:rc-lookahead=10" : "log-level=error", 0);
    } else if (name == "prores_ks" || name == "prores_aw") {
        av_dict_set_int(opts, "profile", int(profile), 0);
        if (alpha)
            av_dict_set(opts, "alpha_bits", "16", 0);
    } else if (name == "prores_videotoolbox") {
        static const char* names[] = {"proxy", "lt", "standard", "hq", "4444", "xq"};
        av_dict_set(opts, "profile", names[int(profile)], 0);
    } else {
        ctx->bit_rate = bitrateFor(QSize(ctx->width, ctx->height), ctx->framerate.num, q);
        if (name.endsWith("_videotoolbox")) {
            av_dict_set(opts, "allow_sw", "1", 0);
            if (alpha && codec == VideoCodec::Hevc)
                av_dict_set(opts, "alpha_quality", "0.75", 0);
        }
    }
}

bool configureVideo(AVCodecContext* ctx, const AVCodec* codec, VideoCodec kind, QSize size, int fps, bool alpha)
{
    ctx->width = size.width();
    ctx->height = size.height();
    ctx->time_base = {1, fps};
    ctx->framerate = {fps, 1};
    ctx->gop_size = std::max(1, fps * 2);
    ctx->pix_fmt = alpha ? alphaFormat(codec, kind) : opaqueFormat(codec, kind);
    if (ctx->pix_fmt == AV_PIX_FMT_NONE)
        return false;
    ctx->colorspace = AVCOL_SPC_BT709;
    ctx->color_primaries = AVCOL_PRI_BT709;
    ctx->color_trc = AVCOL_TRC_BT709;
    ctx->color_range = AVCOL_RANGE_MPEG;
    return true;
}

bool tryOpenVideo(const AVCodec* codec, VideoCodec kind, bool alpha)
{
    AVCodecContext* ctx = avcodec_alloc_context3(codec);
    if (!ctx)
        return false;
    bool ok = configureVideo(ctx, codec, kind, QSize(256, 144), 24, alpha);
    if (ok) {
        AVDictionary* opts = nullptr;
        applyQuality(ctx, &opts, codec->name, kind, ExportQuality::Medium, alpha ? ProResProfile::P4444 : ProResProfile::Standard, alpha);
        ok = avcodec_open2(ctx, codec, &opts) >= 0;
        av_dict_free(&opts);
    }
    avcodec_free_context(&ctx);
    return ok;
}

AVSampleFormat pickSampleFormat(const AVCodec* codec)
{
    const AVSampleFormat* formats = supportedSampleFormats(codec);
    if (!formats)
        return AV_SAMPLE_FMT_S16;
    for (AVSampleFormat want : {AV_SAMPLE_FMT_FLTP, AV_SAMPLE_FMT_S16, AV_SAMPLE_FMT_FLT, AV_SAMPLE_FMT_S16P})
        for (const AVSampleFormat* p = formats; *p != AV_SAMPLE_FMT_NONE; ++p)
            if (*p == want)
                return want;
    return AV_SAMPLE_FMT_NONE;
}

bool configureAudio(AVCodecContext* ctx, const AVCodec* codec, int rate, int channels, ExportQuality q)
{
    ctx->sample_rate = rate;
    av_channel_layout_default(&ctx->ch_layout, channels);
    ctx->sample_fmt = pickSampleFormat(codec);
    if (ctx->sample_fmt == AV_SAMPLE_FMT_NONE)
        return false;
    ctx->time_base = {1, rate};
    if (codec->id == AV_CODEC_ID_AAC)
        ctx->bit_rate = q == ExportQuality::Low ? 96000 : q == ExportQuality::Medium ? 128000 : q == ExportQuality::High ? 192000 : 256000;
    return true;
}

bool tryOpenAudio(const AVCodec* codec)
{
    AVCodecContext* ctx = avcodec_alloc_context3(codec);
    if (!ctx)
        return false;
    bool ok = configureAudio(ctx, codec, 48000, 2, ExportQuality::Medium) && avcodec_open2(ctx, codec, nullptr) >= 0;
    avcodec_free_context(&ctx);
    return ok;
}

// ------------------------------------------------------------------ gravação

class FfmpegWriter final : public MediaWriter {
public:
    ~FfmpegWriter() override { release(); }

    bool open(const VideoEncodeParams& p, QString* error) override
    {
        params_ = p;
        const auto fail = [&](const QString& message) {
            if (error)
                *error = message;
            release();
            return false;
        };
        const char* muxer = p.container == VideoContainer::Mp4 ? "mp4" : "mov";
        const QByteArray path = p.path.toUtf8(); // o FFmpeg espera UTF-8 (no Windows também)
        int r = avformat_alloc_output_context2(&fmt_, nullptr, muxer, path.constData());
        if (r < 0 || !fmt_)
            return fail(QStringLiteral("Contêiner %1 indisponível: %2").arg(QString::fromLatin1(muxer), averror(r)));
        const AVCodec* vcodec = avcodec_find_encoder_by_name(p.encoder.toLatin1().constData());
        if (!vcodec)
            return fail(QStringLiteral("Encoder %1 indisponível.").arg(p.encoder));
        venc_ = avcodec_alloc_context3(vcodec);
        if (!configureVideo(venc_, vcodec, p.codec, p.size, p.fps, p.alpha))
            return fail(QStringLiteral("%1 não aceita este formato de pixel.").arg(p.encoder));
        if (fmt_->oformat->flags & AVFMT_GLOBALHEADER)
            venc_->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
        AVDictionary* vopts = nullptr;
        applyQuality(venc_, &vopts, vcodec->name, p.codec, p.quality, p.proresProfile, p.alpha);
        r = avcodec_open2(venc_, vcodec, &vopts);
        av_dict_free(&vopts);
        if (r < 0)
            return fail(QStringLiteral("Não foi possível abrir %1: %2").arg(p.encoder, averror(r)));
        vst_ = avformat_new_stream(fmt_, nullptr);
        avcodec_parameters_from_context(vst_->codecpar, venc_);
        vst_->time_base = venc_->time_base;
        vst_->avg_frame_rate = venc_->framerate;
        vst_->r_frame_rate = venc_->framerate;
        if (p.codec == VideoCodec::Hevc)
            vst_->codecpar->codec_tag = MKTAG('h', 'v', 'c', '1'); // o que os players da Apple exigem

        if (p.audio != AudioCodec::None) {
            const AVCodec* acodec = nullptr;
            if (p.audio == AudioCodec::Aac) {
                for (const char* name : {"aac_at", "libfdk_aac", "aac"})
                    if ((acodec = avcodec_find_encoder_by_name(name)))
                        break;
            } else {
                acodec = avcodec_find_encoder(AV_CODEC_ID_PCM_S16LE);
            }
            if (!acodec)
                return fail(QStringLiteral("Encoder de áudio indisponível."));
            aenc_ = avcodec_alloc_context3(acodec);
            if (!configureAudio(aenc_, acodec, p.sampleRate, p.channels, p.quality))
                return fail(QStringLiteral("O encoder de áudio não aceita 16 bits."));
            if (fmt_->oformat->flags & AVFMT_GLOBALHEADER)
                aenc_->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
            r = avcodec_open2(aenc_, acodec, nullptr);
            if (r < 0)
                return fail(QStringLiteral("Não foi possível abrir o encoder de áudio: %1").arg(averror(r)));
            ast_ = avformat_new_stream(fmt_, nullptr);
            avcodec_parameters_from_context(ast_->codecpar, aenc_);
            ast_->time_base = aenc_->time_base;
            frameSize_ = aenc_->frame_size > 0 ? aenc_->frame_size : 1024;
            aframe_ = av_frame_alloc();
        }

        r = avio_open(&fmt_->pb, path.constData(), AVIO_FLAG_WRITE);
        if (r < 0)
            return fail(QStringLiteral("Não foi possível criar o arquivo: %1").arg(averror(r)));
        AVDictionary* mopts = nullptr;
        av_dict_set(&mopts, "movflags", "+faststart", 0);
        r = avformat_write_header(fmt_, &mopts);
        av_dict_free(&mopts);
        if (r < 0)
            return fail(QStringLiteral("Não foi possível iniciar o %1: %2").arg(videoContainerName(p.container), averror(r)));

        frame_ = av_frame_alloc();
        frame_->format = venc_->pix_fmt;
        frame_->width = p.size.width();
        frame_->height = p.size.height();
        if (av_frame_get_buffer(frame_, 0) < 0)
            return fail(QStringLiteral("Memória insuficiente para o quadro de vídeo."));
        // QImage::Format_ARGB32 = B G R A na memória em little-endian (A R G B em big-endian)
        const AVPixelFormat src = Q_BYTE_ORDER == Q_LITTLE_ENDIAN ? AV_PIX_FMT_BGRA : AV_PIX_FMT_ARGB;
        sws_ = sws_getContext(p.size.width(), p.size.height(), src, p.size.width(), p.size.height(), venc_->pix_fmt,
                              SWS_BICUBIC | SWS_ACCURATE_RND | SWS_FULL_CHR_H_INT, nullptr, nullptr, nullptr);
        if (!sws_)
            return fail(QStringLiteral("Conversão de cores indisponível."));
        // RGB (cheio) -> YUV BT.709 com faixa limitada (o que os players esperam)
        const int* coef = sws_getCoefficients(SWS_CS_ITU709);
        sws_setColorspaceDetails(sws_, coef, 1, coef, 0, 0, 1 << 16, 1 << 16);
        pkt_ = av_packet_alloc();
        return true;
    }

    bool writeVideo(const QImage& image, QString* error) override
    {
        if (!venc_ || image.size() != params_.size || image.format() != QImage::Format_ARGB32) {
            if (error)
                *error = QStringLiteral("Quadro de vídeo inválido.");
            return false;
        }
        if (av_frame_make_writable(frame_) < 0) {
            if (error)
                *error = QStringLiteral("Memória insuficiente.");
            return false;
        }
        const uint8_t* src[1] = {image.constBits()};
        const int stride[1] = {int(image.bytesPerLine())};
        sws_scale(sws_, src, stride, 0, image.height(), frame_->data, frame_->linesize);
        frame_->pts = videoPts_++;
        return encode(venc_, vst_, frame_, error);
    }

    bool writeAudio(const qint16* data, qint64 frames, QString* error) override
    {
        if (!aenc_)
            return true;
        pending_.insert(pending_.end(), data, data + frames * params_.channels);
        while (qint64(pending_.size()) >= qint64(frameSize_) * params_.channels)
            if (!sendAudio(frameSize_, error))
                return false;
        return true;
    }

    bool finish(QString* error) override
    {
        if (aenc_) {
            const int left = int(pending_.size() / size_t(params_.channels));
            if (left > 0) {
                // último pedaço: menor, se o encoder aceitar; senão completa com silêncio (< 1 quadro de áudio)
                if (!(aenc_->codec->capabilities & (AV_CODEC_CAP_SMALL_LAST_FRAME | AV_CODEC_CAP_VARIABLE_FRAME_SIZE)))
                    pending_.resize(size_t(frameSize_) * size_t(params_.channels), 0);
                if (!sendAudio(int(pending_.size() / size_t(params_.channels)), error))
                    return false;
            }
            if (!encode(aenc_, ast_, nullptr, error))
                return false;
        }
        if (!encode(venc_, vst_, nullptr, error))
            return false;
        const int r = av_write_trailer(fmt_);
        if (r < 0) {
            if (error)
                *error = QStringLiteral("Falha ao fechar o arquivo: %1").arg(averror(r));
            return false;
        }
        release();
        return true;
    }

    void abort() override { release(); }

private:
    bool sendAudio(int samples, QString* error)
    {
        aframe_->nb_samples = samples;
        aframe_->format = aenc_->sample_fmt;
        aframe_->sample_rate = aenc_->sample_rate;
        av_channel_layout_copy(&aframe_->ch_layout, &aenc_->ch_layout);
        if (av_frame_get_buffer(aframe_, 0) < 0) {
            if (error)
                *error = QStringLiteral("Memória insuficiente para o áudio.");
            return false;
        }
        const int ch = params_.channels;
        const qint16* in = pending_.data();
        switch (aenc_->sample_fmt) {
        case AV_SAMPLE_FMT_FLTP:
            for (int c = 0; c < ch; ++c) {
                float* out = reinterpret_cast<float*>(aframe_->data[c]);
                for (int i = 0; i < samples; ++i)
                    out[i] = in[i * ch + c] / 32768.f;
            }
            break;
        case AV_SAMPLE_FMT_FLT: {
            float* out = reinterpret_cast<float*>(aframe_->data[0]);
            for (int i = 0; i < samples * ch; ++i)
                out[i] = in[i] / 32768.f;
            break;
        }
        case AV_SAMPLE_FMT_S16P:
            for (int c = 0; c < ch; ++c) {
                qint16* out = reinterpret_cast<qint16*>(aframe_->data[c]);
                for (int i = 0; i < samples; ++i)
                    out[i] = in[i * ch + c];
            }
            break;
        default: // S16 intercalado
            std::memcpy(aframe_->data[0], in, size_t(samples) * size_t(ch) * sizeof(qint16));
        }
        pending_.erase(pending_.begin(), pending_.begin() + qint64(samples) * ch);
        aframe_->pts = audioPts_;
        audioPts_ += samples;
        const bool ok = encode(aenc_, ast_, aframe_, error);
        av_frame_unref(aframe_);
        return ok;
    }

    bool encode(AVCodecContext* ctx, AVStream* st, const AVFrame* frame, QString* error)
    {
        int r = avcodec_send_frame(ctx, frame);
        if (r < 0) {
            if (error)
                *error = QStringLiteral("Falha ao codificar: %1").arg(averror(r));
            return false;
        }
        while ((r = avcodec_receive_packet(ctx, pkt_)) >= 0) {
            av_packet_rescale_ts(pkt_, ctx->time_base, st->time_base);
            pkt_->stream_index = st->index;
            r = av_interleaved_write_frame(fmt_, pkt_);
            if (r < 0) {
                if (error)
                    *error = QStringLiteral("Falha ao gravar o arquivo: %1").arg(averror(r));
                return false;
            }
        }
        if (r != AVERROR(EAGAIN) && r != AVERROR_EOF) {
            if (error)
                *error = QStringLiteral("Falha ao codificar: %1").arg(averror(r));
            return false;
        }
        return true;
    }

    void release()
    {
        // sem trailer ao desistir: o arquivo temporário incompleto é apagado pelo pipeline
        if (fmt_ && fmt_->pb)
            avio_closep(&fmt_->pb);
        avformat_free_context(fmt_);
        fmt_ = nullptr;
        avcodec_free_context(&venc_);
        avcodec_free_context(&aenc_);
        av_frame_free(&frame_);
        av_frame_free(&aframe_);
        av_packet_free(&pkt_);
        sws_freeContext(sws_);
        sws_ = nullptr;
    }

    VideoEncodeParams params_;
    AVFormatContext* fmt_ = nullptr;
    AVCodecContext* venc_ = nullptr;
    AVCodecContext* aenc_ = nullptr;
    AVStream* vst_ = nullptr;
    AVStream* ast_ = nullptr;
    AVFrame* frame_ = nullptr;
    AVFrame* aframe_ = nullptr;
    AVPacket* pkt_ = nullptr;
    SwsContext* sws_ = nullptr;
    int64_t videoPts_ = 0;
    int64_t audioPts_ = 0;
    int frameSize_ = 1024;
    std::vector<qint16> pending_;
};

// ------------------------------------------------------------------ leitura de áudio da memória

struct MemoryInput {
    const QByteArray* data;
    qint64 pos = 0;
};

int readMemory(void* opaque, uint8_t* buf, int size)
{
    auto* in = static_cast<MemoryInput*>(opaque);
    const qint64 left = in->data->size() - in->pos;
    if (left <= 0)
        return AVERROR_EOF;
    const int n = int(std::min<qint64>(left, size));
    std::memcpy(buf, in->data->constData() + in->pos, size_t(n));
    in->pos += n;
    return n;
}

int64_t seekMemory(void* opaque, int64_t offset, int whence)
{
    auto* in = static_cast<MemoryInput*>(opaque);
    if (whence == AVSEEK_SIZE)
        return in->data->size();
    qint64 base = 0;
    switch (whence & ~AVSEEK_FORCE) {
    case SEEK_SET: base = 0; break;
    case SEEK_CUR: base = in->pos; break;
    case SEEK_END: base = in->data->size(); break;
    default: return -1;
    }
    const qint64 to = base + offset;
    if (to < 0 || to > in->data->size())
        return -1;
    in->pos = to;
    return to;
}

// ------------------------------------------------------------------ backend

class FfmpegBackend final : public MediaBackend {
public:
    explicit FfmpegBackend(bool allowSoftwareProRes) : allowProRes_(allowSoftwareProRes)
    {
        av_log_set_level(AV_LOG_ERROR); // só erros (o detalhe dos encoders não interessa ao usuário)
    }

    const MediaCapabilities& capabilities() override
    {
        std::call_once(once_, [this] { detect(); });
        return caps_;
    }

    std::unique_ptr<MediaWriter> createWriter() override { return std::make_unique<FfmpegWriter>(); }

    MediaProbe probe(const QString& path) override
    {
        MediaProbe p;
        AVFormatContext* ctx = nullptr;
        const QByteArray file = path.toUtf8();
        int r = avformat_open_input(&ctx, file.constData(), nullptr, nullptr);
        if (r < 0) {
            p.error = QStringLiteral("não abre: %1").arg(averror(r));
            return p;
        }
        if ((r = avformat_find_stream_info(ctx, nullptr)) < 0) {
            p.error = QStringLiteral("sem informações: %1").arg(averror(r));
            avformat_close_input(&ctx);
            return p;
        }
        p.container = QString::fromLatin1(ctx->iformat->name);
        const int vi = av_find_best_stream(ctx, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
        const int ai = av_find_best_stream(ctx, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
        if (vi < 0) {
            p.error = QStringLiteral("sem vídeo");
            avformat_close_input(&ctx);
            return p;
        }
        const AVStream* vs = ctx->streams[vi];
        p.videoCodec = QString::fromLatin1(avcodec_get_name(vs->codecpar->codec_id));
        const AVPixFmtDescriptor* desc = av_pix_fmt_desc_get(AVPixelFormat(vs->codecpar->format));
        p.pixelFormat = desc ? QString::fromLatin1(desc->name) : QString();
        p.alpha = desc && (desc->flags & AV_PIX_FMT_FLAG_ALPHA);
        p.size = QSize(vs->codecpar->width, vs->codecpar->height);
        p.fps = av_q2d(vs->avg_frame_rate.num ? vs->avg_frame_rate : vs->r_frame_rate);
        if (ai >= 0) {
            const AVStream* as = ctx->streams[ai];
            p.audioCodec = QString::fromLatin1(avcodec_get_name(as->codecpar->codec_id));
            p.sampleRate = as->codecpar->sample_rate;
            p.channels = as->codecpar->ch_layout.nb_channels;
        }
        AVPacket* pkt = av_packet_alloc();
        int64_t audioDur = 0;
        int64_t videoDur = 0;
        while (av_read_frame(ctx, pkt) >= 0) {
            if (pkt->stream_index == vi) {
                ++p.videoFrames;
                videoDur += pkt->duration;
            } else if (pkt->stream_index == ai) {
                audioDur += pkt->duration;
            }
            av_packet_unref(pkt);
        }
        av_packet_free(&pkt);
        p.videoSeconds = vs->duration > 0 ? vs->duration * av_q2d(vs->time_base) : videoDur * av_q2d(vs->time_base);
        if (ai >= 0) {
            const AVStream* as = ctx->streams[ai];
            p.audioSeconds = as->duration > 0 ? as->duration * av_q2d(as->time_base) : audioDur * av_q2d(as->time_base);
        }
        avformat_close_input(&ctx);
        p.ok = true;
        return p;
    }

    std::optional<media::PcmAudio> decodeAudio(const QByteArray& data, qint64 maxDurationUs, QString* error,
                                               const std::atomic<bool>* cancel) override
    {
        const auto fail = [&](const QString& message) -> std::optional<media::PcmAudio> {
            if (error)
                *error = message;
            return std::nullopt;
        };
        MemoryInput input{&data, 0};
        constexpr int kBuffer = 64 * 1024;
        auto* buffer = static_cast<uint8_t*>(av_malloc(kBuffer));
        AVIOContext* io = avio_alloc_context(buffer, kBuffer, 0, &input, readMemory, nullptr, seekMemory);
        AVFormatContext* ctx = avformat_alloc_context();
        ctx->pb = io;
        ctx->flags |= AVFMT_FLAG_CUSTOM_IO;
        AVCodecContext* dec = nullptr;
        SwrContext* swr = nullptr;
        AVPacket* pkt = av_packet_alloc();
        AVFrame* frame = av_frame_alloc();
        const auto cleanup = [&] {
            av_frame_free(&frame);
            av_packet_free(&pkt);
            swr_free(&swr);
            avcodec_free_context(&dec);
            avformat_close_input(&ctx);
            if (io) {
                av_freep(&io->buffer);
                avio_context_free(&io);
            }
        };
        int r = avformat_open_input(&ctx, nullptr, nullptr, nullptr);
        if (r < 0) {
            cleanup();
            return fail(QStringLiteral("formato não reconhecido"));
        }
        avformat_find_stream_info(ctx, nullptr);
        const AVCodec* codec = nullptr;
        const int ai = av_find_best_stream(ctx, AVMEDIA_TYPE_AUDIO, -1, -1, &codec, 0);
        if (ai < 0 || !codec) {
            cleanup();
            return fail(QStringLiteral("sem faixa de áudio decodificável"));
        }
        dec = avcodec_alloc_context3(codec);
        avcodec_parameters_to_context(dec, ctx->streams[ai]->codecpar);
        if (avcodec_open2(dec, codec, nullptr) < 0) {
            cleanup();
            return fail(QStringLiteral("decodificador indisponível"));
        }
        media::PcmAudio out;
        out.sampleRate = dec->sample_rate;
        out.channels = std::clamp(dec->ch_layout.nb_channels, 1, 2);
        AVChannelLayout layout;
        av_channel_layout_default(&layout, out.channels);
        if (swr_alloc_set_opts2(&swr, &layout, AV_SAMPLE_FMT_S16, out.sampleRate, &dec->ch_layout, dec->sample_fmt, dec->sample_rate, 0, nullptr) < 0 ||
            swr_init(swr) < 0) {
            cleanup();
            return fail(QStringLiteral("conversão de áudio indisponível"));
        }
        const qint64 maxFrames = maxDurationUs * out.sampleRate / 1'000'000;
        const auto drain = [&]() -> bool {
            while (avcodec_receive_frame(dec, frame) >= 0) {
                const int cap = swr_get_out_samples(swr, frame->nb_samples);
                const size_t at = out.samples.size();
                out.samples.resize(at + size_t(cap) * size_t(out.channels));
                uint8_t* dst[1] = {reinterpret_cast<uint8_t*>(out.samples.data() + at)};
                const int got = swr_convert(swr, dst, cap, const_cast<const uint8_t**>(frame->extended_data), frame->nb_samples);
                out.samples.resize(at + size_t(std::max(0, got)) * size_t(out.channels));
                av_frame_unref(frame);
                if (out.frames() > maxFrames)
                    return false;
            }
            return true;
        };
        bool tooLong = false;
        while (!tooLong && av_read_frame(ctx, pkt) >= 0) {
            if (pkt->stream_index == ai && avcodec_send_packet(dec, pkt) >= 0)
                tooLong = !drain();
            av_packet_unref(pkt);
            if (cancel && cancel->load(std::memory_order_relaxed)) {
                cleanup();
                return fail(QStringLiteral("cancelado"));
            }
        }
        if (!tooLong) {
            avcodec_send_packet(dec, nullptr);
            tooLong = !drain();
        }
        cleanup();
        if (tooLong)
            return fail(QStringLiteral("áudio mais longo que o limite"));
        if (out.isEmpty())
            return fail(QStringLiteral("nenhuma amostra decodificada"));
        return out;
    }

private:
    void detect()
    {
        QuietLog quiet;
        caps_.backend = ffmpegVersionText();
        struct Candidate {
            VideoCodec codec;
            const char* name;
        };
        const QList<Candidate> candidates = {
            {VideoCodec::H264, "h264_videotoolbox"}, {VideoCodec::H264, "h264_mf"}, {VideoCodec::H264, "h264_mediacodec"},
            {VideoCodec::H264, "libx264"},           {VideoCodec::H264, "libopenh264"}, {VideoCodec::H264, "h264_nvenc"},
            {VideoCodec::H264, "h264_qsv"},          {VideoCodec::H264, "h264_amf"},
            {VideoCodec::Hevc, "hevc_videotoolbox"}, {VideoCodec::Hevc, "hevc_mf"}, {VideoCodec::Hevc, "hevc_mediacodec"},
            {VideoCodec::Hevc, "libx265"},           {VideoCodec::Hevc, "hevc_nvenc"}, {VideoCodec::Hevc, "hevc_qsv"},
            {VideoCodec::Hevc, "hevc_amf"},
            {VideoCodec::ProRes, "prores_videotoolbox"}, {VideoCodec::ProRes, "prores_ks"},
        };
        for (const Candidate& c : candidates) {
            if (c.codec == VideoCodec::ProRes && QByteArray(c.name) == "prores_ks" && !allowProRes_)
                continue;
            const AVCodec* codec = avcodec_find_encoder_by_name(c.name);
            if (!codec)
                continue; // nem existe nesta biblioteca
            if (!tryOpenVideo(codec, c.codec, false)) { // existe, mas não funciona aqui: nunca é oferecido
                caps_.rejectedEncoders << QString::fromLatin1(c.name);
                continue;
            }
            caps_.workingEncoders << QString::fromLatin1(c.name);
            if (caps_.encoderFor(c.codec))
                continue; // o preferido deste codec já foi escolhido
            VideoEncoderInfo info;
            info.codec = c.codec;
            info.encoder = QString::fromLatin1(c.name);
            info.hardware = isHardware(c.name);
            info.label = QStringLiteral("%1 (%2)").arg(videoCodecName(c.codec), info.encoder);
            info.alpha = alphaFormat(codec, c.codec) != AV_PIX_FMT_NONE && tryOpenVideo(codec, c.codec, true);
            if (c.codec == VideoCodec::ProRes)
                info.profiles = {ProResProfile::Proxy, ProResProfile::Lt, ProResProfile::Standard, ProResProfile::Hq, ProResProfile::P4444,
                                 ProResProfile::P4444Xq};
            caps_.video << info;
        }
        const AVOutputFormat* mp4 = av_guess_format("mp4", nullptr, nullptr);
        const AVOutputFormat* mov = av_guess_format("mov", nullptr, nullptr);
        const auto query = [](const AVOutputFormat* f, AVCodecID id) { return f && avformat_query_codec(f, id, FF_COMPLIANCE_NORMAL) == 1; };
        const QList<std::pair<VideoCodec, AVCodecID>> ids = {
            {VideoCodec::H264, AV_CODEC_ID_H264}, {VideoCodec::Hevc, AV_CODEC_ID_HEVC}, {VideoCodec::ProRes, AV_CODEC_ID_PRORES}};
        for (const auto& [kind, id] : ids) {
            if (mp4 && query(mp4, id))
                caps_.combos << std::pair{VideoContainer::Mp4, kind};
            if (mov && query(mov, id))
                caps_.combos << std::pair{VideoContainer::Mov, kind};
        }
        if (mp4)
            caps_.containers << VideoContainer::Mp4;
        if (mov)
            caps_.containers << VideoContainer::Mov;
        for (const char* name : {"aac_at", "libfdk_aac", "aac"}) {
            const AVCodec* codec = avcodec_find_encoder_by_name(name);
            if (codec && tryOpenAudio(codec)) {
                caps_.aac = true;
                caps_.aacEncoder = QString::fromLatin1(name);
                break;
            }
        }
        if (const AVCodec* pcm = avcodec_find_encoder(AV_CODEC_ID_PCM_S16LE); pcm && tryOpenAudio(pcm))
            caps_.pcm = true;
        for (VideoContainer c : {VideoContainer::Mp4, VideoContainer::Mov}) {
            const AVOutputFormat* f = c == VideoContainer::Mp4 ? mp4 : mov;
            if (caps_.aac && query(f, AV_CODEC_ID_AAC))
                caps_.audioCombos << std::pair{c, AudioCodec::Aac};
            if (caps_.pcm && query(f, AV_CODEC_ID_PCM_S16LE))
                caps_.audioCombos << std::pair{c, AudioCodec::Pcm};
        }
        const auto canDecode = [](AVCodecID id, const char* demuxer) {
            return avcodec_find_decoder(id) && av_find_input_format(demuxer);
        };
        if (canDecode(AV_CODEC_ID_MP3, "mp3"))
            caps_.decodableAudio << QStringLiteral("mp3");
        if (canDecode(AV_CODEC_ID_FLAC, "flac"))
            caps_.decodableAudio << QStringLiteral("flac");
        if (canDecode(AV_CODEC_ID_AAC, "aac"))
            caps_.decodableAudio << QStringLiteral("aac");
        if (canDecode(AV_CODEC_ID_AAC, "mov"))
            caps_.decodableAudio << QStringLiteral("m4a");
        if (canDecode(AV_CODEC_ID_MP2, "mp3"))
            caps_.decodableAudio << QStringLiteral("mp2");
        if (canDecode(AV_CODEC_ID_AC3, "ac3"))
            caps_.decodableAudio << QStringLiteral("ac3");
        if (canDecode(AV_CODEC_ID_ALAC, "caf") || canDecode(AV_CODEC_ID_PCM_S16LE, "caf"))
            caps_.decodableAudio << QStringLiteral("caf");
    }

    bool allowProRes_;
    std::once_flag once_;
    MediaCapabilities caps_;
};

} // namespace

std::unique_ptr<MediaBackend> createFfmpegBackend(bool allowSoftwareProRes)
{
    return std::make_unique<FfmpegBackend>(allowSoftwareProRes);
}

QString ffmpegVersionText()
{
    const unsigned v = avcodec_version();
    return QStringLiteral("FFmpeg %1 (libavcodec %2.%3.%4)")
        .arg(QString::fromLatin1(av_version_info()))
        .arg(AV_VERSION_MAJOR(v))
        .arg(AV_VERSION_MINOR(v))
        .arg(AV_VERSION_MICRO(v));
}

} // namespace flippad
