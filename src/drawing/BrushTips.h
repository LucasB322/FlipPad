#pragma once
#include <QByteArray>
#include <QImage>
#include <QList>
#include <QString>

namespace flippad::tips {

// Pontas de pincel de IMAGEM (Mega Update, Parte 2 — Texture Stamp Engine). Uma ponta é uma máscara de cobertura
// (Format_Alpha8, até kMaxSide px no lado maior) pintada na cor do pincel, carimbo a carimbo.
//
// O registro é global e IMUTÁVEL por id, seguro entre threads:
//   - pontas de fábrica: "flippad.tip.<nome>@1", desenhadas por código nesta casa (nenhum arquivo de terceiros). O
//     "@1" é a versão do desenho: se um dia mudar, o novo ganha "@2" e o "@1" continua existindo (projetos antigos iguais);
//   - pontas do usuário (PNG importado): "sha1-<hex>" do conteúdo convertido, guardadas no projeto que as usa e na
//     biblioteca de pincéis (nunca dependem de um caminho de arquivo).
constexpr int kMaxSide = 256;
constexpr qint64 kMaxImportBytes = 16LL * 1024 * 1024;

struct TipInfo {
    QString id;
    QString name;
    QString category; // "Natureza", "Cenários", "Texturas", "Elementos"
};

// A máscara (nula = id desconhecido). Pontas de fábrica são desenhadas na primeira vez que alguém pede.
QImage mask(const QString& id);
bool known(const QString& id);
bool isBuiltin(const QString& id);
QList<TipInfo> builtin();

// Converte uma imagem qualquer em ponta: com transparência, a cobertura é o alfa; sem, é o escuro (preto pinta, branco
// não). Reduz para caber em kMaxSide e corta as bordas vazias. Registra e devolve o id ("" + erro se não serve).
QString addImage(const QImage& image, QString* error);
QString addFile(const QString& path, QString* error);

// Formato próprio, igual em toda plataforma: "FTIP" + largura e altura (uint16 LE) + bytes da máscara, compactado.
QByteArray encode(const QImage& alpha8);
QImage decode(const QByteArray& data, QString* error);
// Registra uma ponta lida de um projeto ou de uma biblioteca; confere que o id é o do conteúdo.
bool registerEncoded(const QString& id, const QByteArray& data, QString* error);
// Id de uma máscara do usuário: "sha1-" + SHA-1 dos bytes codificados.
QString idFor(const QImage& alpha8);
// Quantas pontas do usuário estão registradas (0 = nada a guardar nos projetos).
int userTipCount();

} // namespace flippad::tips
