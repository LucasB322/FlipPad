#pragma once
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

#include <QList>

#include "domain/Media.h"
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

// Uma voz: um trecho de áudio decodificado tocando na linha do tempo da animação (Mega Update: uma por clipe).
struct MixVoice {
    std::shared_ptr<const PcmAudio> pcm;
    AudioWindow window;            // nunca começa antes de 0 (o trecho anterior já foi cortado)
    float gain = 1.f;              // ganho fixo da voz (o volume da faixa)
    std::optional<AudioClip> clip; // envelope do clipe (ganho, keyframes, fades), em tempo relativo ao início do CLIPE
    qint64 envelopeOffsetUs = 0;   // quanto do clipe já passou no início da janela (clipe que começa antes de 0)
};

// Início de um clipe na animação: início do quadro `startFrame` + ajuste fino (pode ser negativo).
qint64 clipStartUs(const AudioClip& clip, const QList<int>& holds, int fps);
// As vozes de um arranjo: só faixas que tocam (mudo/solo) e clipes cujo áudio já foi decodificado (`pcmFor` devolve
// nullptr para os outros, que ficam em silêncio até decodificar). Usado na reprodução e na exportação: o mesmo cálculo.
std::vector<MixVoice> voicesFor(const AudioArrangement& arrangement, const QList<int>& holds, int fps,
                                const std::function<std::shared_ptr<const PcmAudio>(const QString&)>& pcmFor);

// Gera as amostras de saída somando as vozes: aplica o trecho, a posição na animação, o volume e o envelope de cada
// uma, converte a taxa (interpolação linear) e os canais para o formato do dispositivo. Silêncio fora dos trechos. A
// posição de cada amostra vem do instante absoluto dela (sem acumular erro: nada de dessincronia progressiva).
// Pode ser chamado da thread de áudio enquanto a interface muda as vozes: tudo é protegido por um mutex (curto).
// setSource/setWindow/setVolume formam uma voz extra, a "fonte única" (o uso anterior a faixas, mantido).
class AudioMixer {
public:
    void setSource(std::shared_ptr<const PcmAudio> pcm);
    void setWindow(const AudioWindow& window);
    void setVolume(float volume);
    void setVoices(std::vector<MixVoice> voices);
    int voiceCount() const;
    void setOutputFormat(int sampleRate, int channels);
    int outputRate() const;
    int outputChannels() const;
    void seek(qint64 animationUs);  // próxima amostra gerada corresponde a este instante da animação
    qint64 position() const;        // instante da animação da próxima amostra
    // Escreve `frames` quadros (intercalados, 16 bits) e avança a posição. Devolve quantos quadros NÃO foram silêncio.
    qint64 render(qint16* out, qint64 frames);

private:
    void mixVoice(const PcmAudio& src, const AudioWindow& window, float gain, const AudioClip* clip, qint64 envelopeOffsetUs,
                  qint64 frames);
    mutable std::mutex mutex_;
    std::shared_ptr<const PcmAudio> pcm_;
    AudioWindow window_;
    float volume_ = 1.f;
    std::vector<MixVoice> voices_;
    std::vector<float> mix_;
    std::vector<quint8> sounding_;
    int rate_ = 44100;
    int channels_ = 2;
    qint64 positionFrames_ = 0; // em quadros de SAÍDA desde o instante 0 da animação
};

} // namespace flippad::media
