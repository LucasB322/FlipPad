#pragma once
#include <QJsonObject>
#include <QString>

#include "domain/Stroke.h"

namespace flippad::brushv3 {

// Campos da Parte 2 do Mega Update (dispersão, variações, extremidades, curva de pressão, ponta de imagem, Blob, linha
// viva) num objeto JSON. O MESMO formato no projeto (.flipad) e na biblioteca de pincéis (.flipbrush). Só o que difere
// do padrão é gravado; ao ler, o que falta fica no padrão e o que vem fora da faixa é recusado com o motivo.
void write(const BrushSettings& b, QJsonObject& o);
bool read(const QJsonObject& o, BrushSettings* b, QString* error);

} // namespace flippad::brushv3
