#pragma once
#include <QList>
#include <QString>

#include "media/AudioCodec.h"

namespace flippad::media {

// Sons iniciais da biblioteca (Albums), SINTETIZADOS pelo próprio FlipPad: nenhum arquivo de terceiros, nenhuma licença
// a respeitar (domínio público, CC0). Cada som é gerado por código determinístico (mesma semente, mesmas amostras), em
// WAV 16 bits mono a 44,1 kHz. São pontos de partida para animação: efeitos curtos, ambientes em laço, foley e duas
// músicas simples. Não imitam gravações conhecidas.
struct BuiltinSound {
    QString key;      // identificador estável (ex.: "pop")
    QString name;     // nome mostrado
    QString category; // sfx, music, ambience, foley, voices
    PcmAudio pcm;
};

QList<QString> builtinSoundKeys();
BuiltinSound synthesizeBuiltin(const QString& key); // pcm vazio se a chave não existir

} // namespace flippad::media
