#pragma once
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include "brushes/BrushPreset.h"

namespace flippad {

// Biblioteca interna de pincéis do FlipPad: predefinições PRÓPRIAS (nomes e parâmetros originais), em categorias, com
// favoritos, ajustes guardados, pincéis personalizados, importação/exportação e "restaurar padrões".
//
// Formato próprio de troca: arquivo .flipbrush (JSON) {"format":"flippad-brushes","version":1,"presets":[...]}.
// O estado da biblioteca do usuário usa o mesmo formato, mais "favorites" e "removed" (padrões ocultos não existem:
// padrões nunca são apagados, só restaurados).
class BrushLibrary {
public:
    static constexpr int kFormatVersion = 1;
    static constexpr int kMaxPresetsPerFile = 500;
    static constexpr qint64 kMaxFileBytes = 16 * 1024 * 1024; // pincéis com ponta de imagem levam a imagem junto
    static constexpr int kMaxCollections = 64;
    static inline const QString kCustomCategory = QStringLiteral("Meus pincéis");

    BrushLibrary(); // começa com os padrões de fábrica

    static QList<BrushPreset> factoryPresets();
    static QStringList factoryFavorites();
    static QString defaultPaintId() { return QStringLiteral("flippad.caneta"); }
    static QString defaultSmudgeId() { return QStringLiteral("flippad.dedo"); }

    const QList<BrushPreset>& presets() const { return presets_; }
    QStringList categories() const;                 // na ordem de aparição; os personalizados por último
    QList<BrushPreset> inCategory(const QString& category) const;
    QList<BrushPreset> favorites() const;
    const BrushPreset* find(const QString& id) const;

    bool isFavorite(const QString& id) const { return favorites_.contains(id); }
    bool setFavorite(const QString& id, bool favorite);
    // Ajusta os parâmetros de uma predefinição (padrão ou personalizada). Mantém id, nome, categoria e tipo.
    bool update(const QString& id, const BrushSettings& settings, float stabilization);
    // Cria um pincel personalizado (categoria "Meus pincéis") a partir de parâmetros; devolve o id novo.
    QString createCustom(const QString& name, BrushPreset::Kind kind, const BrushSettings& settings, float stabilization);
    bool rename(const QString& id, const QString& name);      // só personalizados
    bool remove(const QString& id);                           // só personalizados
    // Mega Update, Parte 2
    QString duplicate(const QString& id);                     // cópia personalizada ("Nome (cópia)"); devolve o id
    bool isModified(const QString& id) const;                 // padrão ajustado pelo usuário?
    bool resetPreset(const QString& id);                      // um padrão volta aos parâmetros de fábrica
    bool setTip(const QString& id, const QString& tip, const QByteArray& tipData); // ponta de imagem ("" = forma)
    QList<BrushPreset> search(const QString& text) const;    // nome, categoria e descrição; sem acento/maiúscula
    struct Collection {
        QString name;
        QStringList ids;
    };
    QStringList collectionNames() const;
    QList<BrushPreset> inCollection(const QString& name) const;
    QStringList collectionsOf(const QString& id) const;
    QString createCollection(const QString& name);            // nome único; "" se o limite foi atingido
    bool removeCollection(const QString& name);               // os pincéis continuam na biblioteca
    bool setInCollection(const QString& collection, const QString& id, bool in);
    // Padrões de fábrica voltam aos parâmetros originais e os favoritos voltam aos de fábrica. Pincéis personalizados
    // são MANTIDOS (o usuário pode apagá-los um a um).
    void restoreDefaults();

    // Persistência e troca. Os erros vêm em português claro.
    QByteArray serialize(const QStringList& onlyIds = {}, bool withState = true) const;
    bool load(const QByteArray& data, QString* error);        // estado do usuário (substitui o atual; padrões garantidos)
    bool saveFile(const QString& path, QString* error) const;
    bool loadFile(const QString& path, QString* error);
    bool exportFile(const QString& path, const QStringList& ids, QString* error) const;
    // Importa predefinições de um .flipbrush. Ids que já existem ganham id novo; nomes repetidos ganham sufixo. Tudo
    // entra como personalizado. Devolve os ids criados (vazio + erro se o arquivo for inválido).
    QStringList importFile(const QString& path, QString* error);
    QStringList importData(const QByteArray& data, QString* error);

private:
    QString uniqueId(const QString& base) const;
    QString uniqueName(const QString& base) const;

    QList<BrushPreset> presets_;
    QSet<QString> favorites_;
    QList<Collection> collections_;
};

} // namespace flippad
