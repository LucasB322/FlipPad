#pragma once
#include <QList>
#include <QString>

#include <optional>

#include "domain/AnimationFrame.h"
#include "domain/AudioTrack.h"
#include "domain/Layer.h"

namespace flippad {

// Cena: camadas (índice 0 = a de BAIXO/fundo, última = a do topo) e quadros.
// Relações: Documento 1..* Cena; Cena 1..* Camada; Cena 1..* Quadro;
// Quadro x Camada -> Célula (opcional) -> Conteúdo imutável (compartilhável).
// Nesta fase o documento tem exatamente UMA cena; o modelo e o formato de arquivo
// já são "por cena" para permitir várias no futuro sem migração.
struct Scene {
    QString name = QStringLiteral("Cena 1");
    QList<Layer> layers;
    QList<AnimationFrame> frames;
    std::optional<AudioTrack> audio; // V.3 fase 7: a única faixa de áudio complementar (opcional)
    QList<EmbeddedFont> fonts;       // V.3 fase 7: fontes incorporadas usadas pelos textos (licença permite)
};

// Verifica as invariantes de uma cena (usada ao montar um documento a partir de
// dados externos). Devolve false e uma descrição em `error` se algo estiver errado.
bool validateScene(const Scene& scene, QString* error);

} // namespace flippad
