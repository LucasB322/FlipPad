#pragma once
#include <QList>
#include <QString>

#include <optional>

#include "domain/AnimationFrame.h"
#include "domain/AudioTrack.h"
#include "domain/Layer.h"
#include "domain/Media.h"

namespace flippad {

// Cena: camadas (índice 0 = a de BAIXO/fundo, última = a do topo) e quadros.
// Relações: Documento 1..* Cena; Cena 1..* Camada; Cena 1..* Quadro;
// Quadro x Camada -> Célula (opcional) -> Conteúdo imutável (compartilhável).
// Nesta fase o documento tem exatamente UMA cena; o modelo e o formato de arquivo
// já são "por cena" para permitir várias no futuro sem migração.
// Mega Update, Parte 2: uma ponta de pincel de imagem do USUÁRIO usada por traços do projeto (as de fábrica vêm do código).
// `id` = "sha1-<hex>" dos bytes; `data` = máscara no formato próprio (drawing/BrushTips.h). Fica fora do histórico; as que
// nenhum traço usa não são salvas.
struct BrushTipData {
    static constexpr int kMaxTips = 256;
    static constexpr qint64 kMaxBytes = 1024 * 1024;
    QString id;
    QByteArray data;
    friend bool operator==(const BrushTipData&, const BrushTipData&) = default;
};

struct Scene {
    QString name = QStringLiteral("Cena 1");
    QList<Layer> layers;
    QList<AnimationFrame> frames;
    QList<MediaAsset> assets;   // Mega Update: arquivos originais (áudio, imagem, vídeo), um por conteúdo
    AudioArrangement audio;     // Mega Update: faixas e clipes de áudio (a faixa única da fase 7 vira 1 faixa + 1 clipe)
    QList<EmbeddedFont> fonts;       // V.3 fase 7: fontes incorporadas usadas pelos textos (licença permite)
    QList<BrushTipData> brushTips;   // Mega Update, Parte 2: pontas de pincel do usuário usadas pelos traços
};

// Verifica as invariantes de uma cena (usada ao montar um documento a partir de
// dados externos). Devolve false e uma descrição em `error` se algo estiver errado.
bool validateScene(const Scene& scene, QString* error);
// Uma camada de mídia aponta para um ativo do tipo certo e tem colocação dentro dos limites.
bool validateMediaLayer(const Layer& layer, const QList<MediaAsset>& assets, QString* error);
const MediaAsset* findAsset(const QList<MediaAsset>& assets, const QString& id);

} // namespace flippad
