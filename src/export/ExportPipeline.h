#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <optional>

#include <QImage>
#include <QList>
#include <QString>
#include <QStringList>

#include "domain/AnimationSettings.h"
#include "domain/Scene.h"
#include "export/ExportPlan.h"
#include "export/ExportSettings.h"
#include "export/FrameExporter.h"
#include "export/GifEncoder.h"
#include "export/MediaBackend.h"
#include "media/AudioMixer.h"

namespace flippad {

// Instantâneo CONSISTENTE do Flipbook para exportar (V.3 fase 8): configurações + cena copiadas de uma vez (listas
// copiadas; conteúdos imutáveis compartilhados por ponteiro), com a faixa de áudio. O usuário continua editando enquanto
// a exportação lê só daqui.
struct ExportSnapshot {
    AnimationSettings settings;
    Scene scene;
    int currentFrame = 0;
    QList<int> holds() const;
    QList<FrameId> frameIds() const;
};

// O que é possível com estas escolhas nesta plataforma. Mensagens em português, prontas para a interface.
bool exportTransparencyAvailable(const ExportSettings& settings, const MediaCapabilities* caps, QString* reason = nullptr);
bool exportLoops(const ExportSettings& settings); // a saída recomeça sozinha? (GIF com laço)
bool exportUsesEvenSize(const ExportSettings& settings);
// Vazio = pode exportar. `notes` recebe avisos que não impedem (ex.: ampliação, áudio ignorado).
QString validateExport(const ExportSettings& settings, const MediaCapabilities* caps, const ExportSnapshot& snapshot,
                       QStringList* notes = nullptr);

// Gera os quadros FINAIS de uma exportação (a mesma conta para a prévia e para o arquivo): plano (One Shot / Ping Pong),
// composição das camadas no tamanho do documento (OfflineRenderer: só o Stage, nunca a interface), filtros de saída
// (tamanho, fundo/transparência) e, no GIF, paleta + dithering. Não é thread-safe: um por thread.
class ExportFrameSource {
public:
    ExportFrameSource(const ExportSnapshot& snapshot, const ExportSettings& settings);
    const QList<PlanStep>& plan() const { return plan_; }
    QSize outputSize() const { return size_; }
    bool transparentOutput() const { return transparent_; }
    int fps() const { return fps_; }
    int totalTicks() const { return planTicks(plan_); }
    QList<int> gifDelays(int* clamped = nullptr) const;
    // Quadro do projeto pronto para codificar: tamanho de saída, ARGB32 pré-multiplicado, papel só sem transparência.
    QImage finished(int frameIndex) const;
    // Só o GIF: paleta (amostras de até 16 quadros), quantizador e o quadro como vai aparecer no arquivo.
    const GifPalette& gifPalette() const;
    const GifQuantizer& gifQuantizer() const;
    // Como o quadro vai ficar no arquivo, para a prévia: GIF com paleta e dithering; JPG comprimido; sem alfa = papel.
    QImage preview(int frameIndex) const;
    QImage thumbnail(int frameIndex, int height) const;

private:
    ExportSettings settings_;
    QList<PlanStep> plan_;
    QList<FrameId> frameIds_;
    QSize size_;
    bool transparent_ = false;
    int fps_ = 12;
    std::unique_ptr<OfflineRenderer> renderer_;
    mutable std::optional<GifPalette> palette_;
    mutable std::unique_ptr<GifQuantizer> quantizer_;
};

enum class ExportStage { Preparing, Rendering, Validating, Finalizing };

struct ExportProgressInfo {
    ExportStage stage = ExportStage::Preparing;
    int done = 0;
    int total = 0;
};

struct ExportJob {
    ExportSnapshot snapshot;
    ExportSettings settings;
    QString target;                              // arquivo final (vídeo, GIF, imagem) ou PASTA final (sequência)
    QString sequencePrefix = QStringLiteral("quadro");
};

struct ExportOutcome {
    bool ok = false;
    bool cancelled = false;
    QString path;          // o arquivo ou a pasta finalizados
    int files = 0;
    int encodedFrames = 0; // quadros de vídeo / do GIF / arquivos
    qint64 bytes = 0;
    QString error;
    QStringList notes;
    MediaProbe probe;      // vídeo: o que a releitura encontrou
};

// Pipeline completo, SÍNCRONO (chame de uma thread de trabalho): validação das escolhas -> preparo do áudio -> fila de
// renderização (uma thread compõe e filtra os quadros em ordem, até 4 à frente) -> codificação nesta thread ->
// releitura e validação da saída -> finalização atômica (o arquivo final só aparece pronto: grava-se num temporário ao
// lado e renomeia). Cancelar ou falhar não deixa nada pela metade e não toca num arquivo de mesmo nome que já existia.
// `backend` pode ser nulo (sem vídeo nem áudio comprimido).
ExportOutcome runExport(const ExportJob& job, MediaBackend* backend, const std::atomic_bool& cancel,
                        const std::function<void(const ExportProgressInfo&)>& progress = {});

// Áudio da exportação: a faixa da cena mixada (trecho, quadro inicial, volume) em 48 kHz estéreo 16 bits, com
// exatamente a duração do vídeo. Na volta do Ping Pong há silêncio (como na reprodução do editor). Exposto para testes.
// O áudio da exportação: as vozes do arranjo (as mesmas da reprodução), cada ativo decodificado uma vez.
struct ExportAudio {
    std::vector<media::MixVoice> voices;
};
std::optional<ExportAudio> prepareExportAudio(const ExportSnapshot& snapshot, MediaBackend* backend, QString* error);
std::vector<qint16> renderExportAudio(const ExportAudio& audio, const QList<PlanStep>& plan, const QList<int>& holds, int fps,
                                      int sampleRate = 48000);

} // namespace flippad
