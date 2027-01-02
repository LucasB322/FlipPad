#pragma once
#include <QJsonObject>
#include <QList>
#include <QString>

#include "domain/Layer.h"

namespace flippad::effects {

// Mega Update, Parte 2 — o catálogo de efeitos (VFX) no domínio: que parâmetros cada tipo usa, as faixas válidas, o
// JSON dos campos novos e das chaves de animação. A avaliação no quadro está em effectAt (Layer.h).

struct Field {
    const char* key;
    float LayerEffect::*member;
    float min, max;
};
// Os 11 valores numéricos (a mesma ordem das chaves de animação: EffectKey::values).
const QList<Field>& fields();
// Os campos numéricos que o tipo usa (os outros não fazem diferença nele).
QList<Field> fieldsOf(EffectType type);
bool usesPeriod(EffectType type);
bool usesSeed(EffectType type);
bool usesColor(EffectType type);
// O tipo muda sozinho com o quadro (sem chaves)?
bool animated(EffectType type);

// JSON: campos da Parte 2 (só os que o tipo usa) e as chaves. Ao ler, o que falta fica no padrão do tipo; o que vem fora
// da faixa é recusado com o motivo. Os 5 tipos antigos continuam com o formato de antes (mais as chaves, se houver).
void writeExtras(const LayerEffect& e, QJsonObject& o);
bool readExtras(const QJsonObject& o, LayerEffect* e, QString* error);

} // namespace flippad::effects
