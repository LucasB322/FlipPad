#pragma once
#include <optional>

#include <QByteArray>
#include <QJsonObject>
#include <QString>

#include "domain/Stroke.h"

namespace flippad {

// Uma predefinição de pincel da biblioteca do FlipPad. `settings.width` e `settings.opacity` são o tamanho e a opacidade
// iniciais; a cor e a ferramenta vêm do uso (pintar, apagar, misturar), não da predefinição.
struct BrushPreset {
    enum class Kind { Paint, Smudge }; // pintura (também serve à borracha) ou mistura
    QString id;
    QString name;
    QString category;
    Kind kind = Kind::Paint;
    BrushSettings settings;
    float stabilization = 0.f; // 0..1
    bool builtin = false;
    // Mega Update, Parte 2
    QString description;   // uma frase: para que serve
    QByteArray tipData;    // ponta de imagem do usuário (formato próprio), para o pincel viajar entre aparelhos
    friend bool operator==(const BrushPreset&, const BrushPreset&) = default;
};

namespace brushjson {
QJsonObject toJson(const BrushPreset& preset);
// Lê e VALIDA (faixas, textos, tipos). Campos desconhecidos são ignorados; ausentes ficam no padrão.
std::optional<BrushPreset> fromJson(const QJsonObject& o, QString* error);
} // namespace brushjson

} // namespace flippad
