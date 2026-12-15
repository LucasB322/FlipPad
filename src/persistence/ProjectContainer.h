#pragma once
#include <QByteArray>
#include <QHash>
#include <QString>

class QIODevice;

namespace flippad::container {

// Recipiente binário do .flipad (Mega Update, formato v6). A mídia vai em bytes, sem base64: um vídeo de 200 MB ocupa
// 200 MB, e não ~270 MB de texto que precisaria ser lido inteiro para virar JSON.
//
//   cabeçalho: 8 bytes  "FLIPAD" 0x1A 0x01
//   blocos:    [etiqueta: 4 bytes ASCII][tamanho do conteúdo: uint64 little-endian][conteúdo]
//     "JSON"   o projeto (exatamente um, o primeiro bloco)
//     "BLOB"   um arquivo de mídia: [uint16 LE tamanho do nome][nome UTF-8][bytes]; o nome é o id do ativo
//              ("sha1-<hex>"), e a leitura confere o SHA-1 dos bytes
//     "END!"   tamanho 0, o último: sem ele o arquivo está truncado
//   Etiquetas desconhecidas são puladas (blocos opcionais de versões futuras).
inline constexpr char kMagic[8] = {'F', 'L', 'I', 'P', 'A', 'D', '\x1A', '\x01'};

bool isContainer(const QByteArray& head); // pelos primeiros bytes do arquivo

struct Contents {
    QByteArray json;
    QHash<QString, QByteArray> blobs;
    QString error; // vazio = ok
    bool ok() const { return error.isEmpty(); }
};

// Lê e confere o recipiente inteiro (o dispositivo precisa informar o tamanho).
Contents read(QIODevice* device, qint64 maxTotalBytes);

// Gravação: begin, beginChunk("JSON") + conteúdo escrito direto no dispositivo + endChunk, blob*, finish.
// endChunk volta para preencher o tamanho: o dispositivo precisa aceitar seek (arquivo, QSaveFile, QBuffer).
class Writer {
public:
    explicit Writer(QIODevice* device)
        : device_(device)
    {
    }
    bool begin();
    bool beginChunk(const char tag[4]);
    bool endChunk();
    bool blob(const QString& name, const QByteArray& data);
    bool finish();
    bool ok() const { return ok_; }

private:
    bool put(const char* data, qint64 size);
    QIODevice* device_;
    qint64 chunkStart_ = -1;
    bool ok_ = true;
};

// O arquivo termina com o bloco final (cópia de segurança só de arquivo íntegro).
bool endsCleanly(const QString& path);

// O JSON de um projeto salvo: o bloco "JSON" do recipiente v6, ou o arquivo inteiro num formato antigo (v1 a v5).
// Vazio se o arquivo não abre ou o recipiente está estragado (diagnóstico e testes).
QByteArray jsonOfFile(const QString& path);

} // namespace flippad::container
