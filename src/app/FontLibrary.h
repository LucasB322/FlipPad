#pragma once
#include <QHash>
#include <QList>
#include <QObject>
#include <QStringList>
#include <QVariantList>

#include "domain/AudioTrack.h"
#include "media/FontFile.h"

namespace flippad {

class AnimationDocument;

// Fontes do FlipPad (V.3 fase 7): as do sistema e as IMPORTADAS pelo usuário (OTF, TTF, TTC), que ficam numa pasta do
// aplicativo e são registradas a cada abertura. A licença é respeitada assim:
//   - importar = o usuário instala no aparelho uma fonte que ele tem o direito de usar (a interface mostra a licença
//     declarada no arquivo e a permissão de incorporação);
//   - só fontes com incorporação INSTALÁVEL ou EDITÁVEL vão dentro do projeto (para o texto aparecer igual em outro
//     aparelho); restritas, "só visualizar/imprimir" e sem informação NUNCA são copiadas para o projeto;
//   - fontes que vieram dentro de um projeto são registradas só nesta execução (não são instaladas na pasta).
class FontLibrary : public QObject {
    Q_OBJECT
public:
    struct Imported {
        QString family;
        QString fileName;
        QString path;
        media::FontFileInfo info;
    };

    explicit FontLibrary(const QString& folder = QString(), QObject* parent = nullptr);

    QString folder() const { return folder_; }
    QStringList families() const;                 // sistema + importadas + as dos projetos, em ordem alfabética
    QString defaultFamily() const;
    bool hasFamily(const QString& family) const;
    const QList<Imported>& imported() const { return imported_; }
    QVariantList importedModel() const;           // para a interface: família, arquivo, licença, incorporável
    const Imported* importedFamily(const QString& family) const;

    // Importa uma fonte (copia para a pasta e registra). Devolve as famílias novas; `error` explica a recusa.
    QStringList importFile(const QString& path, QString* error);
    bool remove(const QString& family);           // tira da pasta (o texto que a usa cai na fonte padrão)
    // Se a família é uma fonte importada incorporável, a fonte para guardar no projeto.
    std::optional<EmbeddedFont> embeddable(const QString& family) const;
    // Registra as fontes guardadas num projeto (só nesta execução). Devolve as famílias de texto sem fonte disponível.
    void registerProjectFonts(const QList<EmbeddedFont>& fonts);
    QStringList missingFamilies(const AnimationDocument& document) const;

signals:
    void changed();

private:
    void loadFolder();
    QStringList registerData(const QByteArray& data);

    QString folder_;
    QList<Imported> imported_;
    QStringList projectFamilies_;
    QHash<QByteArray, QStringList> registered_; // conteúdo já registrado (não registra duas vezes)
};

} // namespace flippad
