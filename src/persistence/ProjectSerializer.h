#pragma once
#include <memory>

#include <QHash>
#include <QJsonDocument>
#include <QString>

#include "domain/AnimationDocument.h"

class QIODevice;

namespace flippad {

struct LoadResult {
    std::unique_ptr<AnimationDocument> document;
    QString error; // descrição legível quando document == nullptr
    bool usedBackup = false;  // o arquivo principal estava inválido e foi aberta a cópia de segurança (.bak)
    QString primaryError;     // por que o arquivo principal não pôde ser usado (quando usedBackup)
    bool ok() const { return document != nullptr; }
};

// Foto do projeto, copiada por VALOR: os conteúdos das células são imutáveis e compartilhados, então copiar a
// cena custa só ponteiros (e os contêineres do Qt são compartilhados até alguém escrever). Permite gravar em
// outra thread enquanto a interface continua viva.
struct ProjectSnapshot {
    AnimationSettings settings;
    Scene scene;
    int currentFrame = 0;
    LayerId currentLayer = kInvalidLayerId;
};

// Dados já lidos e VALIDADOS, ainda sem QObject: podem ser produzidos em qualquer thread; o documento é montado
// depois (AnimationDocument::fromScene) na thread que será dona dele.
struct ParsedProject {
    AnimationSettings settings;
    Scene scene;
    LayerId currentLayer = kInvalidLayerId;
    int currentFrame = 0;
    QString error;            // vazio = ok
    bool usedBackup = false;
    QString primaryError;
    bool ok() const { return error.isEmpty(); }
};

// Salvar/abrir projetos em JSON versionado (formato de PROTOTIPAGEM; o formato nativo
// .flipad com SQLite virá depois, e este módulo é a única parte que conhece o arquivo).
//
// Estrutura (versão 1):
//   format, version, generator, settings{canvasWidth, canvasHeight, framesPerSecond}
//   scenes[1]{ name, layers[{id,name,kind,visible,opacity,locked}] (de baixo p/ cima),
//              frames[{id,hold,cels[{layer,content}]}], currentFrame, currentLayer }
//   contents[{id, strokes[{id,tool,color,width,pressure,count,points(base64)}]}]
// Cada CONTEÚDO é gravado uma única vez; células de quadros duplicados apontam para o
// mesmo id, e o compartilhamento é restaurado ao abrir.
//
// Compatibilidade: não existia formato anterior em disco (a persistência nasce aqui, já
// com camadas), então não há o que migrar. O número de versão e a recusa explícita de
// versões futuras deixam o caminho pronto para migrações quando o formato mudar.
//
// Leitura defensiva: tudo é validado (tipos, faixas, referências, limites de tamanho) e
// qualquer problema vira uma mensagem de erro; nunca derruba o programa.
//
// Segurança dos dados: a gravação é por fluxo (sem montar a árvore JSON na memória) e atômica (QSaveFile); antes de
// substituir um arquivo íntegro, uma cópia dele fica em "<arquivo>.bak". Ao abrir, se o arquivo principal existe mas
// está inválido e a cópia é válida, a cópia é aberta (usedBackup).
class ProjectSerializer {
public:
    // v1: protótipo (pincel/borracha clássicos). v2 (V.3 fase 3): parâmetros do pincel de carimbos, opacidade, mistura e
    // preenchimento (remendos). v3 (V.3 fase 4): modo de mesclagem da camada ("blend") e modo de reprodução do projeto
    // ("playbackMode"), gravados só quando diferem do padrão (normal / loop). v4 (V.3 fase 5): cadeia de efeitos da
    // camada ("effects") e máscara ("mask"), também só quando existem. O programa lê v1 a v4 e grava sempre v4;
    // programas mais antigos recusam o v4 (em vez de abrir sem os efeitos, com outra aparência).
    // v5 (V.3 fase 7): traços de texto ("tool":"text" + objeto "text"), faixa de áudio da cena ("audio", com o arquivo
    // original em base64 e a forma de onda) e fontes incorporadas ("fonts", só as que algum texto usa). Lê v1 a v5.
    // v6 (Mega Update): o arquivo vira um recipiente binário (ProjectContainer: JSON + mídia em bytes); ativos de mídia
    // por conteúdo ("assets"), áudio em faixas e clipes ("audioLanes", "audioClips") e camadas de imagem/vídeo
    // ("content" + "media"). Lê v1 a v6; o "audio" do v5 vira uma faixa com um clipe. Ao salvar por cima de um arquivo
    // antigo, o original fica em "<arquivo>.v5".
    // v7 (dez/2026, coleção Papercraft): traços de material ("material" dentro de "brush"). Só é gravado num projeto que
    // tem algum: os outros continuam em v6, e qualquer FlipPad que lê o v6 os abre. Um programa mais antigo recusa o v7 em
    // vez de abrir o papelão como tinta lisa e perder o material ao salvar.
    static constexpr int kFormatVersion = 6;       // o de um projeto sem materiais
    static constexpr int kNewestFormatVersion = 7; // o mais novo que este programa lê e grava
    static int formatVersionFor(const ProjectSnapshot& snapshot);
    static constexpr qint64 kMaxContainerBytes = 4LL * 1024 * 1024 * 1024; // recipiente com vídeos
    static constexpr qint64 kMaxPatchPixels = 67'108'864;       // 8192 x 8192 por remendo
    static constexpr qint64 kMaxTotalPatchPixels = 268'435'456; // ~1 GiB de pixels no projeto inteiro

    // Limites que protegem contra arquivos malformados/maliciosos.
    static constexpr int kMaxLayers = 128;
    static constexpr int kMaxFrames = 20000;
    static constexpr qint64 kMaxFileBytes = 512LL * 1024 * 1024;
    static constexpr qint64 kMaxStrokesPerContent = 200000;
    static constexpr qint64 kMaxPointsPerStroke = 1000000;
    static constexpr qint64 kMaxTotalPoints = 60000000;

    static ProjectSnapshot snapshot(const AnimationDocument& document);

    static QJsonDocument toJson(const AnimationDocument& document);
    static QJsonDocument toJson(const ProjectSnapshot& snapshot);
    static LoadResult fromJson(const QJsonDocument& json);
    static ParsedProject parseProject(const QJsonDocument& json); // valida tudo; não cria o documento
    // Idem, com a mídia dos blocos binários do recipiente (v6; os ativos apontam para eles pelo id).
    static ParsedProject parseProject(const QJsonDocument& json, const QHash<QString, QByteArray>& blobs);

    // O que o editor consegue produzir precisa poder ser reaberto: confere os limites do leitor ANTES de gravar.
    static bool validate(const ProjectSnapshot& snapshot, QString* why);

    // Escreve o projeto como JSON compacto direto no dispositivo (mesmo conteúdo de toJson, sem a árvore na memória).
    // v6: recipiente binário (o dispositivo precisa aceitar seek).
    static bool write(const ProjectSnapshot& snapshot, QIODevice* device);
    // Só o JSON do projeto, em fluxo, com a mídia apontando para os blocos (usado dentro do recipiente).
    static bool writeJson(const ProjectSnapshot& snapshot, QIODevice* device);

    // Valida, guarda a cópia de segurança, grava de forma atômica. Uma falha nunca corrompe o projeto anterior.
    static bool save(const ProjectSnapshot& snapshot, const QString& path, QString* error = nullptr);
    static bool save(const AnimationDocument& document, const QString& path, QString* error = nullptr);

    static ParsedProject parseFile(const QString& path);
    static ParsedProject parseFileWithRecovery(const QString& path); // cai na cópia de segurança se preciso
    static LoadResult load(const QString& path);                      // idem, já montando o documento

    static QString backupPath(const QString& path) { return path + QLatin1String(".bak"); }
};

} // namespace flippad
