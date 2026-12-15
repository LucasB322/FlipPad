#include "domain/Media.h"

#include <algorithm>
#include <cmath>

#include <QCryptographicHash>
#include <QRegularExpression>
#include <QSet>

namespace flippad {

QString mediaKindName(MediaKind kind)
{
    switch (kind) {
    case MediaKind::Audio: return QStringLiteral("audio");
    case MediaKind::Image: return QStringLiteral("image");
    case MediaKind::Video: return QStringLiteral("video");
    }
    return QStringLiteral("audio");
}

std::optional<MediaKind> mediaKindFromName(const QString& name)
{
    for (int i = 0; i <= int(MediaKind::Video); ++i) {
        if (mediaKindName(MediaKind(i)) == name)
            return MediaKind(i);
    }
    return std::nullopt;
}

QString volumeCurveName(VolumeCurve curve)
{
    switch (curve) {
    case VolumeCurve::Linear: return QStringLiteral("linear");
    case VolumeCurve::Smooth: return QStringLiteral("smooth");
    case VolumeCurve::Hold: return QStringLiteral("hold");
    }
    return QStringLiteral("linear");
}

std::optional<VolumeCurve> volumeCurveFromName(const QString& name)
{
    for (int i = 0; i <= int(VolumeCurve::Hold); ++i) {
        if (volumeCurveName(VolumeCurve(i)) == name)
            return VolumeCurve(i);
    }
    return std::nullopt;
}

QString layerContentName(LayerContent content)
{
    switch (content) {
    case LayerContent::Drawing: return QStringLiteral("drawing");
    case LayerContent::Image: return QStringLiteral("image");
    case LayerContent::Video: return QStringLiteral("video");
    }
    return QStringLiteral("drawing");
}

std::optional<LayerContent> layerContentFromName(const QString& name)
{
    for (int i = 0; i <= int(LayerContent::Video); ++i) {
        if (layerContentName(LayerContent(i)) == name)
            return LayerContent(i);
    }
    return std::nullopt;
}

QString mediaAssetId(const QByteArray& data)
{
    return QStringLiteral("sha1-") + QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha1).toHex());
}

namespace {

bool fail(QString* why, const QString& text)
{
    if (why)
        *why = text;
    return false;
}

bool finiteIn(double v, double lo, double hi)
{
    return std::isfinite(v) && v >= lo && v <= hi;
}

} // namespace

bool validateAsset(const MediaAsset& a, QString* why)
{
    static const QRegularExpression idPattern(QStringLiteral("^sha1-[0-9a-f]{40}$"));
    static const QRegularExpression formatPattern(QStringLiteral("^[a-z0-9]{1,16}$"));
    if (!idPattern.match(a.id).hasMatch())
        return fail(why, QStringLiteral("ativo com id inválido"));
    if (a.name.size() > MediaAsset::kMaxNameLength || !formatPattern.match(a.format).hasMatch())
        return fail(why, QStringLiteral("ativo %1: nome ou formato inválido").arg(a.id));
    const qint64 limit = a.kind == MediaKind::Audio   ? MediaAsset::kMaxAudioBytes
                         : a.kind == MediaKind::Image ? MediaAsset::kMaxImageBytes
                                                      : MediaAsset::kMaxVideoBytes;
    if (a.data.isEmpty() || a.data.size() > limit)
        return fail(why, QStringLiteral("ativo %1: tamanho do arquivo fora do limite").arg(a.id));
    if (a.kind != MediaKind::Image && (a.durationUs <= 0 || a.durationUs > MediaAsset::kMaxDurationUs))
        return fail(why, QStringLiteral("ativo %1: duração inválida").arg(a.id));
    if (a.kind != MediaKind::Audio
        && (a.width < 1 || a.height < 1 || a.width > MediaAsset::kMaxSide || a.height > MediaAsset::kMaxSide))
        return fail(why, QStringLiteral("ativo %1: dimensões inválidas").arg(a.id));
    if (a.kind == MediaKind::Video && !finiteIn(a.frameRate, 0.1, 1000.0))
        return fail(why, QStringLiteral("ativo %1: taxa de quadros inválida").arg(a.id));
    const qint64 maxPeaks = a.durationUs / MediaAsset::kPeakIntervalUs + 2;
    if (a.peaks.size() > maxPeaks)
        return fail(why, QStringLiteral("ativo %1: forma de onda maior que o áudio").arg(a.id));
    return true;
}

float clipGainAt(const AudioClip& clip, qint64 t)
{
    const qint64 length = clip.lengthUs();
    if (t < 0 || t >= length)
        return 0.f;
    double gain = clip.gain;
    const QList<VolumeKey>& keys = clip.keys;
    if (!keys.isEmpty()) {
        if (t <= keys.first().timeUs) {
            gain *= keys.first().gain;
        } else if (t >= keys.last().timeUs) {
            gain *= keys.last().gain;
        } else {
            const auto next = std::upper_bound(keys.cbegin(), keys.cend(), t,
                                               [](qint64 v, const VolumeKey& k) { return v < k.timeUs; });
            const VolumeKey& b = *next;
            const VolumeKey& a = *(next - 1);
            const double span = double(b.timeUs - a.timeUs);
            double u = span > 0 ? double(t - a.timeUs) / span : 1.0;
            if (a.curve == VolumeCurve::Hold)
                u = 0;
            else if (a.curve == VolumeCurve::Smooth)
                u = u * u * (3.0 - 2.0 * u);
            gain *= a.gain + (b.gain - a.gain) * u;
        }
    }
    if (clip.fadeInUs > 0 && t < clip.fadeInUs)
        gain *= double(t) / double(clip.fadeInUs);
    if (clip.fadeOutUs > 0 && t > length - clip.fadeOutUs)
        gain *= double(length - t) / double(clip.fadeOutUs);
    return float(gain);
}

bool laneAudible(const AudioArrangement& arrangement, const AudioLane& lane)
{
    if (lane.muted)
        return false;
    const bool anySolo = std::any_of(arrangement.lanes.cbegin(), arrangement.lanes.cend(), [](const AudioLane& l) { return l.solo; });
    return !anySolo || lane.solo;
}

bool validateArrangement(const AudioArrangement& arr, const QList<MediaAsset>& assets, QString* why)
{
    if (arr.lanes.size() > AudioLane::kMaxLanes)
        return fail(why, QStringLiteral("faixas de áudio demais"));
    if (arr.clips.size() > AudioArrangement::kMaxClips)
        return fail(why, QStringLiteral("clipes de áudio demais"));
    QSet<quint64> laneIds;
    for (const AudioLane& lane : arr.lanes) {
        if (lane.id == 0 || lane.id > kMaxAudioId || laneIds.contains(lane.id))
            return fail(why, QStringLiteral("faixa de áudio com id repetido ou zero"));
        laneIds.insert(lane.id);
        if (lane.name.size() > AudioLane::kMaxNameLength || lane.group.size() > AudioLane::kMaxNameLength)
            return fail(why, QStringLiteral("faixa de áudio com nome longo demais"));
        if (!finiteIn(lane.volume, 0, AudioLane::kMaxVolume))
            return fail(why, QStringLiteral("faixa \"%1\": volume inválido").arg(lane.name));
    }
    QSet<quint64> clipIds;
    for (const AudioClip& c : arr.clips) {
        const QString where = QStringLiteral("clipe de áudio %1").arg(c.id);
        if (c.id == 0 || c.id > kMaxAudioId || c.groupId > kMaxAudioId || clipIds.contains(c.id))
            return fail(why, QStringLiteral("clipe de áudio com id repetido ou zero"));
        clipIds.insert(c.id);
        if (!laneIds.contains(c.laneId))
            return fail(why, where + QStringLiteral(": faixa inexistente"));
        const auto asset = std::find_if(assets.cbegin(), assets.cend(), [&](const MediaAsset& a) { return a.id == c.assetId; });
        // um clipe toca um arquivo de áudio, ou o áudio de um VÍDEO ("separar áudio e vídeo": o mesmo arquivo, sem cópia)
        if (asset == assets.cend() || !(asset->kind == MediaKind::Audio || (asset->kind == MediaKind::Video && asset->hasAudio)))
            return fail(why, where + QStringLiteral(": áudio inexistente"));
        if (c.name.size() > AudioClip::kMaxNameLength)
            return fail(why, where + QStringLiteral(": nome longo demais"));
        if (c.trimStartUs < 0 || c.trimEndUs > asset->durationUs
            || c.lengthUs() < std::min(AudioClip::kMinLengthUs, asset->durationUs))
            return fail(why, where + QStringLiteral(": trecho fora do arquivo"));
        if (c.startFrame < 0 || c.offsetUs < -AudioClip::kMaxOffsetUs || c.offsetUs > AudioClip::kMaxOffsetUs)
            return fail(why, where + QStringLiteral(": posição inválida"));
        if (!finiteIn(c.gain, 0, AudioClip::kMaxGain))
            return fail(why, where + QStringLiteral(": volume inválido"));
        if (c.fadeInUs < 0 || c.fadeOutUs < 0 || c.fadeInUs + c.fadeOutUs > c.lengthUs())
            return fail(why, where + QStringLiteral(": fade maior que o clipe"));
        if (c.keys.size() > AudioClip::kMaxKeys)
            return fail(why, where + QStringLiteral(": keyframes demais"));
        qint64 previous = 0;
        for (const VolumeKey& k : c.keys) {
            if (k.timeUs < previous || k.timeUs > c.lengthUs() || !finiteIn(k.gain, 0, 1))
                return fail(why, where + QStringLiteral(": keyframe de volume inválido"));
            previous = k.timeUs;
        }
    }
    return true;
}

} // namespace flippad
