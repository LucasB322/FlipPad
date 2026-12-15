#pragma once
#include <memory>

#include <QColor>
#include <QSize>
#include <QString>
#include <QVariantList>
#include <QVector>

#include "domain/AnimationDocument.h"

namespace flippad {

// Formatos do FlipPad 3D (Teatro > Criar Novo). Cada formato tem resoluções prontas na proporção exata.
struct FormatPreset {
    QString id;          // "wide", "ultrawide", "social", "square"
    QString name;        // "Wide Screen"
    QString ratio;       // "16:9"
    QVector<QSize> sizes;
    QStringList labels;  // "Leve", "HD", ...
    int defaultSize = 1;
};
const QVector<FormatPreset>& formatPresets();
const FormatPreset* findFormat(const QString& id);

struct BackgroundPreset {
    QString id;     // "papel", "branco", ...
    QString name;
    QColor color;
    bool fill;      // false = só o papel padrão (nada é pintado na camada Fundo)
};
const QVector<BackgroundPreset>& backgroundPresets();

inline constexpr int kNewProjectMaxFrames = 240;
inline const QList<int>& fpsPresets()
{
    static const QList<int> values{6, 8, 12, 15, 24, 30};
    return values;
}

// O que o usuário escolheu na tela de criação.
struct NewProjectSpec {
    QString name;
    QString format = QStringLiteral("wide");
    QSize size{1280, 720};
    int fps = 12;
    int frames = 8;
    QString background = QStringLiteral("papel");
    QString folder; // subpasta da biblioteca ("" = raiz)
};

// Monta o documento: as dimensões e o FPS escolhidos (usados pelo Stage e pela exportação), as 4 camadas padrão e os
// quadros iniciais. Um fundo de cor é pintado de verdade na camada "Fundo" (o mesmo conteúdo compartilhado por todos os
// quadros iniciais), então dá para apagar ou repintar depois com as ferramentas de sempre.
// Devolve nullptr com o motivo em `error` se a escolha não é válida.
std::unique_ptr<AnimationDocument> buildNewProject(const NewProjectSpec& spec, QString* error = nullptr);

// Os mesmos dados, prontos para o QML.
QVariantList formatsForQml();
QVariantList backgroundsForQml();

} // namespace flippad
