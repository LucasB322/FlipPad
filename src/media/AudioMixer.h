#pragma once
#include <memory>
#include <mutex>

#include <QList>

#include "media/AudioCodec.h"

namespace flippad::media {

// Onde a faixa toca na linha do tempo da animação (microssegundos). A animação começa em 0.
struct AudioWindow {
    qint64 startUs = 0;     // instante da animação em que o áudio começa (início do quadro inicial)
    qint64 trimStartUs = 0; // ponto do arquivo que toca nesse instante
    qint64 lengthUs = 0;    // quanto do arquivo toca (fim - início aproveitados)
    qint64 endUs() const { return startUs + lengthUs; }
    // Posição no arquivo para um instante da animação; -1 = fora da faixa (silêncio).
    qint64 sourceAt(qint64 animationUs) const
    {
        if (animationUs < startUs || animationUs >= endUs())
            return -1;
        return trimStartUs + (animationUs - startUs);
    }
    friend bool operator==(const AudioWindow&, const AudioWindow&) = default;
};

// Início do quadro `index` na animação: soma das exposições anteriores / FPS (o mesmo relógio da reprodução).
qint64 frameStartUs(const QList<int>& holds, int index, int fps);
// Quadro que está na tela no instante `us` (o último quadro se passar do fim).
int frameAtUs(const QList<int>& holds, qint64 us, int fps);

// Gera as amostras de saída a partir da faixa decodificada: aplica o trecho (início/fim), o deslocamento na animação, o
// volume e converte a taxa (interpolação linear) e os canais para o formato do dispositivo. Silêncio fora da faixa.
// Pode ser chamado da thread de áudio enquanto a interface muda a posição: tudo é protegido por um mutex (curto).
class AudioMixer {
public:
    void setSource(std::shared_ptr<const PcmAudio> pcm);
    void setWindow(const AudioWindow& window);
    void setVolume(float volume);
    void setOutputFormat(int sampleRate, int channels);
    int outputRate() const;
    int outputChannels() const;

    void seek(qint64 animationUs);  // próxima amostra gerada corresponde a este instante da animação
    qint64 position() const;        // instante da animação da próxima amostra
    // Escreve `frames` quadros (intercalados, 16 bits) e avança a posição. Devolve quantos quadros NÃO foram silêncio.
    qint64 render(qint16* out, qint64 frames);

private:
    mutable std::mutex mutex_;
    std::shared_ptr<const PcmAudio> pcm_;
    AudioWindow window_;
    float volume_ = 1.f;
    int rate_ = 44100;
    int channels_ = 2;
    qint64 positionFrames_ = 0; // em quadros de SAÍDA desde o instante 0 da animação
};

} // namespace flippad::media
