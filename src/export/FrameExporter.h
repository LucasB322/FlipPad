#pragma once
#include <functional>

#include <QImage>
#include <QString>

#include "domain/AnimationSettings.h"
#include "domain/Scene.h"
#include "drawing/ContentRasterCache.h"
#include "drawing/MediaRasterizer.h"
#include "drawing/LayerComposite.h"

namespace flippad {

// Renderização FORA da tela, para exportar. Só o que está DENTRO do Stage entra na imagem final: o Backstage (a área de
// trabalho fora do quadro) fica no projeto editável, mas nunca aparece na exportação. Isso vale por construção: o
// OfflineRenderer usa um cache de rasters recortado pelo próprio Stage (área de trabalho = Stage), então o que está fora
// do quadro nem chega a ser rasterizado, e a imagem tem exatamente o tamanho do Stage.
//
// Trabalha sobre um instantâneo imutável do projeto (configurações + cena, com conteúdos compartilhados e imutáveis), por
// isso pode rodar em outra thread enquanto o usuário continua editando.
class OfflineRenderer {
public:
    OfflineRenderer(const AnimationSettings& settings, Scene scene);
    QSize stageSize() const { return stage_; }
    int frameCount() const { return int(scene_.frames.size()); }
    int holdOf(int frameIndex) const; // duração do quadro, em ticks (1/fps)
    int totalTicks() const;
    // Composição do quadro: camadas visíveis do fundo para o topo, com a opacidade de cada uma; a imagem tem o tamanho
    // do Stage. Sem papel = fundo transparente.
    QImage render(int frameIndex, bool withPaper = true) const;
    // Mega Update: quadros das camadas de vídeo (o FFmpeg, quando existe nesta compilação).
    void setVideoSource(std::shared_ptr<VideoFrameSource> source) { media_.setVideoSource(std::move(source)); }

private:
    QSize stage_;
    int fps_ = 12;
    Scene scene_;
    mutable ContentRasterCache cache_;
    mutable EffectCache effects_;
    mutable MediaRasterizer media_;
};

struct ExportOptions {
    bool transparentBackground = false; // PNG com fundo transparente (sem o papel)
    bool expandHolds = true;            // um quadro "segurado" N ticks vira N imagens (a sequência toca na taxa do projeto)
    QString prefix = QStringLiteral("quadro");
};

struct ExportResult {
    bool ok = false;
    bool cancelled = false;
    int files = 0;
    QString folder;
    QString firstFile;
    QString error;
};

// Grava um quadro como PNG (gravação atômica: nunca deixa um arquivo pela metade).
ExportResult exportFramePng(const OfflineRenderer& renderer, int frameIndex, const QString& filePath, bool transparentBackground);

// Grava a sequência de quadros como PNGs numerados (prefixo-0001.png ...). `progress(feitos, total)` é chamado a cada
// arquivo; devolver false cancela (os arquivos criados nesta chamada são removidos).
ExportResult exportSequencePng(const OfflineRenderer& renderer, const QString& folder, const ExportOptions& options,
                               const std::function<bool(int done, int total)>& progress = {});

} // namespace flippad
