#pragma once
// Áudio "de uma faixa só" (como era antes do Mega Update) para os testes: o arquivo vira um ativo do projeto, numa faixa
// com um clipe — a mesma conversão que a leitura de um projeto v5 faz.
#include "domain/AnimationDocument.h"
#include "domain/AudioTrack.h"
#include "domain/Media.h"

namespace flippad {

inline bool setSingleAudio(AnimationDocument& doc, const AudioTrack& t)
{
    MediaAsset a;
    a.id = mediaAssetId(t.data);
    a.kind = MediaKind::Audio;
    a.name = t.name;
    a.format = t.format;
    a.data = t.data;
    a.durationUs = t.durationUs;
    a.peaks = t.peaks;
    const QString id = doc.addAsset(a);
    if (id.isEmpty())
        return false;
    AudioArrangement arr;
    AudioLane lane;
    lane.id = 1;
    lane.name = QStringLiteral("Áudio");
    arr.lanes << lane;
    AudioClip c;
    c.id = 2;
    c.laneId = 1;
    c.assetId = id;
    c.startFrame = t.startFrame;
    c.trimStartUs = t.trimStartUs;
    c.trimEndUs = t.trimEndUs;
    c.gain = t.volume;
    arr.clips << c;
    return doc.setAudio(arr);
}

// O ativo do clipe `index` (o último, por padrão) do arranjo.
inline const MediaAsset* clipAsset(const AnimationDocument& doc, int index = -1)
{
    const QList<AudioClip>& clips = doc.audio().clips;
    if (clips.isEmpty())
        return nullptr;
    const AudioClip& c = index < 0 ? clips.last() : clips.at(index);
    return doc.asset(c.assetId);
}

} // namespace flippad
