#pragma once
#include <QByteArray>
#include <QString>
#include <QStringList>

namespace flippad::media {

// Permissão de incorporação da fonte (tabela OS/2, campo fsType, da especificação OpenType). Ela diz se a fonte pode
// IR DENTRO de um documento; instalar a fonte no aparelho é um direito que vem da licença que o usuário tem.
enum class FontEmbedding {
    Installable,  // 0x0000: pode ser incorporada e instalada no destino
    Editable,     // 0x0008: pode ser incorporada em documentos editáveis
    PreviewPrint, // 0x0004: só visualizar/imprimir (documento NÃO editável): o FlipPad não incorpora
    Restricted,   // 0x0002: não pode ser incorporada
    Unknown,      // sem tabela OS/2: na dúvida, não incorpora
};

struct FontFileInfo {
    QString format;          // ttf, otf, ttc
    int fontCount = 0;       // > 1 nas coleções (TTC)
    QStringList families;    // famílias declaradas na tabela "name" (sem repetição)
    QString fullName;
    QString copyright;
    QString license;         // descrição da licença (name id 13)
    QString licenseUrl;      // name id 14
    quint16 fsType = 0;      // valor bruto (o mais restritivo, numa coleção)
    FontEmbedding embedding = FontEmbedding::Unknown;
    bool bitmapOnly = false; // 0x0200: só bitmaps podem ser incorporados (contornos não)
    QString error;           // arquivo inválido

    bool ok() const { return error.isEmpty(); }
    // Pode ir dentro do projeto: instalável ou editável, com contornos.
    bool canEmbed() const { return ok() && (embedding == FontEmbedding::Installable || embedding == FontEmbedding::Editable) && !bitmapOnly; }
    QString embeddingLabel() const;
};

// Lê e confere a estrutura de uma fonte OpenType/TrueType (TTF, OTF) ou de uma coleção (TTC). Não confia em nada:
// toda tabela é conferida contra o tamanho do arquivo antes de ser lida. WOFF/WOFF2 e outros formatos são recusados.
FontFileInfo inspectFont(const QByteArray& data);

} // namespace flippad::media
