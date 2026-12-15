#include "ffmpeg/FfmpegVideo.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <deque>
#include <mutex>

#include <QList>
#include <QTransform>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/display.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

namespace flippad {

namespace {

struct Memory {
    QByteArray data;
    qint64 pos = 0;
};

int readMemory(void* opaque, uint8_t* buf, int size)
{
    auto* in = static_cast<Memory*>(opaque);
    const qint64 left = in->data.size() - in->pos;
    if (left <= 0)
        return AVERROR_EOF;
    const int n = int(std::min<qint64>(left, size));
    std::memcpy(buf, in->data.constData() + in->pos, size_t(n));
    in->pos += n;
    return n;
}

int64_t seekMemory(void* opaque, int64_t offset, int whence)
{
    auto* in = static_cast<Memory*>(opaque);
    if (whence == AVSEEK_SIZE)
        return in->data.size();
    qint64 base = 0;
    switch (whence & ~AVSEEK_FORCE) {
    case SEEK_SET: base = 0; break;
    case SEEK_CUR: base = in->pos; break;
    case SEEK_END: base = in->data.size(); break;
    default: return -1;
    }
    const qint64 to = base + offset;
    if (to < 0 || to > in->data.size())
        return -1;
    in->pos = to;
    return to;
}

// Rotação gravada no arquivo (celular em pé: 90 ou 270), em graus no sentido horário.
int rotationOf(const AVStream* s)
{
    const uint8_t* matrix = nullptr;
#if LIBAVCODEC_VERSION_INT >= AV_VERSION_INT(60, 29, 100)
    if (const AVPacketSideData* sd = av_packet_side_data_get(s->codecpar->coded_side_data, s->codecpar->nb_coded_side_data,
                                                             AV_PKT_DATA_DISPLAYMATRIX))
        matrix = sd->data;
#else
    matrix = av_stream_get_side_data(s, AV_PKT_DATA_DISPLAYMATRIX, nullptr);
#endif
    if (!matrix)
        return 0;
    const double counterClockwise = av_display_rotation_get(reinterpret_cast<const int32_t*>(matrix));
    if (std::isnan(counterClockwise))
        return 0;
    int cw = int(std::lround(-counterClockwise)) % 360;
    if (cw < 0)
        cw += 360;
    return (cw + 45) / 90 * 90 % 360;
}

// Abre o contêiner na memória. Devolve o índice do vídeo (ou < 0 com `error`).
int openInput(Memory* mem, AVFormatContext** out, AVIOContext** io, QString* error)
{
    constexpr int kBuffer = 64 * 1024;
    auto* buffer = static_cast<uint8_t*>(av_malloc(kBuffer));
    *io = avio_alloc_context(buffer, kBuffer, 0, mem, readMemory, nullptr, seekMemory);
    AVFormatContext* ctx = avformat_alloc_context();
    ctx->pb = *io;
    int r = avformat_open_input(&ctx, nullptr, nullptr, nullptr);
    if (r < 0) {
        *error = QStringLiteral("o arquivo não é um vídeo que o FFmpeg leia");
        *out = nullptr;
        return -1;
    }
    *out = ctx;
    if ((r = avformat_find_stream_info(ctx, nullptr)) < 0) {
        *error = QStringLiteral("o vídeo não tem informações legíveis");
        return -1;
    }
    const int vi = av_find_best_stream(ctx, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (vi < 0)
        *error = QStringLiteral("o arquivo não tem vídeo");
    return vi;
}

void closeInput(AVFormatContext** ctx, AVIOContext** io)
{
    if (*ctx)
        avformat_close_input(ctx);
    if (*io) {
        av_freep(&(*io)->buffer);
        avio_context_free(io);
    }
}

} // namespace

// ================================================================================================ sondagem
VideoProbe probeVideoData(const QByteArray& data)
{
    VideoProbe p;
    Memory mem{data, 0};
    AVFormatContext* ctx = nullptr;
    AVIOContext* io = nullptr;
    const int vi = openInput(&mem, &ctx, &io, &p.error);
    if (vi < 0) {
        closeInput(&ctx, &io);
        return p;
    }
    const QString container = QString::fromLatin1(ctx->iformat->name);
    if (!container.contains(QLatin1String("mp4")) && !container.contains(QLatin1String("mov"))) {
        p.error = QStringLiteral("use vídeos MP4 ou MOV (este é %1)").arg(container);
        closeInput(&ctx, &io);
        return p;
    }
    const AVStream* vs = ctx->streams[vi];
    const AVCodec* codec = avcodec_find_decoder(vs->codecpar->codec_id);
    if (!codec) {
        p.error = QStringLiteral("sem decodificador para o vídeo %1").arg(QString::fromLatin1(avcodec_get_name(vs->codecpar->codec_id)));
        closeInput(&ctx, &io);
        return p;
    }
    // "mov,mp4,m4a,3gp,3g2,mj2": a marca do arquivo diz se é QuickTime
    const QByteArray head = data.left(12);
    p.format = head.mid(4, 4) == "ftyp" && head.mid(8, 4) == "qt  " ? QStringLiteral("mov") : QStringLiteral("mp4");
    p.videoCodec = QString::fromLatin1(avcodec_get_name(vs->codecpar->codec_id));
    p.width = vs->codecpar->width;
    p.height = vs->codecpar->height;
    if (rotationOf(vs) % 180 == 90)
        std::swap(p.width, p.height);
    const AVRational rate = vs->avg_frame_rate.num ? vs->avg_frame_rate : vs->r_frame_rate;
    p.frameRate = rate.den ? av_q2d(rate) : 0;
    if (vs->duration > 0)
        p.durationUs = av_rescale_q(vs->duration, vs->time_base, AVRational{1, 1'000'000});
    else if (ctx->duration > 0)
        p.durationUs = ctx->duration; // AV_TIME_BASE = µs
    p.hasAudio = av_find_best_stream(ctx, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0) >= 0;
    closeInput(&ctx, &io);
    if (p.width <= 0 || p.height <= 0 || p.durationUs <= 0) {
        p.error = QStringLiteral("o vídeo não tem tamanho ou duração legíveis");
        return p;
    }
    p.ok = true;
    return p;
}

// ================================================================================================ leitor
// Os quadros decodificados por último ficam guardados em sequência (até ~96 MB): voltar quadro a quadro — o que a
// rotoscopia faz o tempo todo — não busca nem decodifica de novo enquanto o quadro pedido estiver ali.
struct FfmpegVideoReader::State {
    static constexpr qint64 kRecentBytes = 96LL * 1024 * 1024;
    static constexpr size_t kRecentFrames = 120;

    Memory mem;
    AVFormatContext* ctx = nullptr;
    AVIOContext* io = nullptr;
    AVCodecContext* dec = nullptr;
    AVPacket* pkt = nullptr;
    std::deque<AVFrame*> recent; // em ordem de tempo, sem buracos; o último pode ser depois do alvo (o próximo)
    qint64 recentBytes = 0;
    bool eof = false;     // o arquivo acabou (o decodificador está entregando o que segurava)
    bool drained = false; // e não tem mais nada
    int stream = -1;
    int rotation = 0;
    AVRational timeBase{1, 1};
    int64_t startPts = 0;
    int seeks = 0;
    SwsContext* sws = nullptr;
    std::array<int, 5> swsKey{}; // largura, altura e formato de origem; largura e altura de destino
    QString error;
    // o último quadro convertido (tocar parado no mesmo quadro não converte de novo)
    int64_t imagePts = AV_NOPTS_VALUE;
    int imageSide = 0;
    QImage image;

    ~State()
    {
        clearRecent();
        av_packet_free(&pkt);
        avcodec_free_context(&dec);
        sws_freeContext(sws);
        closeInput(&ctx, &io);
    }

    int64_t ptsOf(const AVFrame* f) const
    {
        return f->best_effort_timestamp != AV_NOPTS_VALUE ? f->best_effort_timestamp : f->pts;
    }

    static qint64 bytesOf(const AVFrame* f)
    {
        qint64 n = 0;
        for (int i = 0; i < AV_NUM_DATA_POINTERS && f->buf[i]; ++i)
            n += qint64(f->buf[i]->size);
        return n;
    }

    void clearRecent()
    {
        for (AVFrame* f : recent)
            av_frame_free(&f);
        recent.clear();
        recentBytes = 0;
    }

    void remember(AVFrame* f)
    {
        recent.push_back(f);
        recentBytes += bytesOf(f);
        while (recent.size() > 2 && (recentBytes > kRecentBytes || recent.size() > kRecentFrames)) {
            AVFrame* old = recent.front();
            recent.pop_front();
            recentBytes -= bytesOf(old);
            av_frame_free(&old);
        }
    }

    // Próximo quadro do decodificador em `into` (false = acabou)
    bool decodeNext(AVFrame* into)
    {
        while (true) {
            const int r = avcodec_receive_frame(dec, into);
            if (r == 0)
                return true;
            if (r != AVERROR(EAGAIN))
                return false; // AVERROR_EOF ou erro
            if (eof)
                return false;
            const int rr = av_read_frame(ctx, pkt);
            if (rr < 0) {
                eof = true;
                avcodec_send_packet(dec, nullptr); // esvazia o que o decodificador segura
                continue;
            }
            if (pkt->stream_index == stream)
                avcodec_send_packet(dec, pkt);
            av_packet_unref(pkt);
        }
    }

    // O quadro-chave em que uma busca até `target` começaria (AV_NOPTS_VALUE = o arquivo não diz)
    int64_t keyframeAtOrBefore(int64_t target) const
    {
#if LIBAVFORMAT_VERSION_INT >= AV_VERSION_INT(58, 78, 100)
        const AVIndexEntry* e = avformat_index_get_entry_from_timestamp(ctx->streams[stream], target, AVSEEK_FLAG_BACKWARD);
        return e ? e->timestamp : AV_NOPTS_VALUE;
#else
        Q_UNUSED(target);
        return AV_NOPTS_VALUE;
#endif
    }

    void seekTo(int64_t target)
    {
        av_seek_frame(ctx, stream, target, AVSEEK_FLAG_BACKWARD);
        avcodec_flush_buffers(dec);
        ++seeks;
        clearRecent();
        eof = false;
        drained = false;
    }
};

FfmpegVideoReader::FfmpegVideoReader(const QByteArray& data)
    : d_(std::make_unique<State>())
{
    d_->mem = Memory{data, 0};
    d_->stream = openInput(&d_->mem, &d_->ctx, &d_->io, &d_->error);
    if (d_->stream < 0)
        return;
    const AVStream* vs = d_->ctx->streams[d_->stream];
    const AVCodec* codec = avcodec_find_decoder(vs->codecpar->codec_id);
    if (!codec) {
        d_->error = QStringLiteral("sem decodificador de vídeo");
        d_->stream = -1;
        return;
    }
    d_->dec = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(d_->dec, vs->codecpar);
    d_->dec->thread_count = 0; // automático
    if (avcodec_open2(d_->dec, codec, nullptr) < 0) {
        d_->error = QStringLiteral("o decodificador de vídeo não abriu");
        d_->stream = -1;
        return;
    }
    d_->pkt = av_packet_alloc();
    d_->timeBase = vs->time_base;
    d_->startPts = vs->start_time != AV_NOPTS_VALUE ? vs->start_time : 0;
    d_->rotation = rotationOf(vs);
}

FfmpegVideoReader::~FfmpegVideoReader() = default;

bool FfmpegVideoReader::ok() const
{
    return d_->stream >= 0;
}

QString FfmpegVideoReader::error() const
{
    return d_->error;
}

int FfmpegVideoReader::seekCount() const
{
    return d_->seeks;
}

QImage FfmpegVideoReader::frameAt(qint64 timeUs, int maxSide)
{
    State& s = *d_;
    if (s.stream < 0)
        return {};
    const int64_t target = s.startPts + av_rescale_q(std::max<qint64>(0, timeUs), AVRational{1, 1'000'000}, s.timeBase);
    const auto ticks = [&](qint64 us) { return av_rescale_q(us, AVRational{1, 1'000'000}, s.timeBase); };
    // Onde começar: antes do que está guardado, só buscando; depois, continuar decodificando é mais barato, a não ser
    // que haja um quadro-chave bem adiante (ou, sem índice, um pulo de mais de 2 s)
    bool seek = s.recent.empty() || target < s.ptsOf(s.recent.front());
    if (!seek && !s.drained && target >= s.ptsOf(s.recent.back())) {
        const int64_t last = s.ptsOf(s.recent.back());
        const int64_t key = s.keyframeAtOrBefore(target);
        seek = key != AV_NOPTS_VALUE ? key - last > ticks(1'000'000) : target - last > ticks(2'000'000);
    }
    if (seek)
        s.seekTo(target);
    // decodifica até aparecer um quadro depois do alvo (ou o arquivo acabar)
    while (!s.drained && (s.recent.empty() || s.ptsOf(s.recent.back()) <= target)) {
        AVFrame* f = av_frame_alloc();
        if (!f || !s.decodeNext(f)) {
            av_frame_free(&f);
            s.drained = true;
            break;
        }
        s.remember(f);
    }
    // o quadro na tela: o último que começa até o alvo (ou o primeiro, se o alvo vem antes de todos)
    const AVFrame* f = nullptr;
    for (auto it = s.recent.rbegin(); it != s.recent.rend() && !f; ++it)
        if (s.ptsOf(*it) <= target)
            f = *it;
    if (!f && !s.recent.empty())
        f = s.recent.front();
    if (!f)
        return {};
    const int64_t pts = s.ptsOf(f);
    if (pts == s.imagePts && maxSide == s.imageSide && !s.image.isNull())
        return s.image;
    // converte para BGRA (QImage ARGB32 neste processador), reduzindo ao lado máximo
    QSize size(f->width, f->height);
    if (size.width() > maxSide || size.height() > maxSide)
        size = size.scaled(maxSide, maxSide, Qt::KeepAspectRatio);
    size = size.expandedTo(QSize(1, 1));
    // o conversor é refeito só quando o tamanho ou o formato mudam (sws_getCachedContext saiu das versões novas)
    const std::array<int, 5> key{f->width, f->height, f->format, size.width(), size.height()};
    if (!s.sws || key != s.swsKey) {
        sws_freeContext(s.sws);
        s.sws = sws_getContext(f->width, f->height, AVPixelFormat(f->format), size.width(), size.height(), AV_PIX_FMT_BGRA,
                               SWS_BICUBIC, nullptr, nullptr, nullptr);
        s.swsKey = key;
    }
    if (!s.sws)
        return {};
    const int* coef = sws_getCoefficients(f->colorspace == AVCOL_SPC_BT709 || (f->colorspace == AVCOL_SPC_UNSPECIFIED && f->height >= 720)
                                              ? SWS_CS_ITU709
                                              : SWS_CS_DEFAULT);
    sws_setColorspaceDetails(s.sws, coef, f->color_range == AVCOL_RANGE_JPEG ? 1 : 0, coef, 1, 0, 1 << 16, 1 << 16);
    QImage out(size, QImage::Format_ARGB32);
    uint8_t* dst[4] = {out.bits(), nullptr, nullptr, nullptr};
    const int stride[4] = {int(out.bytesPerLine()), 0, 0, 0};
    sws_scale(s.sws, f->data, f->linesize, 0, f->height, dst, stride);
    if (s.rotation != 0)
        out = out.transformed(QTransform().rotate(s.rotation));
    s.image = out.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    s.imagePts = pts;
    s.imageSide = maxSide;
    return s.image;
}

// ================================================================================================ fonte de quadros
namespace {

class FfmpegVideoSource final : public VideoFrameSource {
public:
    QImage frameAt(const MediaAsset& asset, qint64 timeUs, int maxSide) override
    {
        std::lock_guard<std::mutex> lock(mutex_);
        int at = -1;
        for (int i = 0; i < open_.size(); ++i)
            if (open_[i].id == asset.id)
                at = i;
        if (at < 0) {
            auto reader = std::make_shared<FfmpegVideoReader>(asset.data);
            if (!reader->ok())
                return {};
            if (open_.size() >= 4) // os vídeos menos usados fecham (abrem de novo se voltarem)
                open_.removeFirst();
            open_.append(Open{asset.id, std::move(reader)});
            at = int(open_.size()) - 1;
        } else {
            open_.move(at, open_.size() - 1);
            at = int(open_.size()) - 1;
        }
        return open_[at].reader->frameAt(timeUs, maxSide);
    }

private:
    struct Open {
        QString id;
        std::shared_ptr<FfmpegVideoReader> reader;
    };
    std::mutex mutex_;
    QList<Open> open_;
};

} // namespace

std::shared_ptr<VideoFrameSource> createFfmpegVideoSource()
{
    return std::make_shared<FfmpegVideoSource>();
}

} // namespace flippad
