#pragma once
#include <QList>
#include <QString>

#include "brushes/BrushPreset.h"

namespace flippad::brushcollections {

// COLEÇÕES de fábrica: um grupo de pincéis, com a sua própria categoria, que um módulo acrescenta à biblioteca. A
// biblioteca não sabe quem são; ela só junta os pincéis aos dela (e trata todos igual: favoritos, ajustes, restaurar,
// duplicar, exportar).
//
// A Papercraft é a primeira, e sai inteira do registro de materiais (src/materials): cada material já traz nome, descrição,
// ajustes e o jeito do pincel. Uma coleção de tecido, madeira ou argila é outra chamada a fromMaterials().
struct Collection {
    QString id;       // "papercraft"
    QString category; // "Papercraft"
    QList<BrushPreset> presets;
};

// Vale para as bibliotecas criadas depois. Falso: coleção repetida, vazia ou com um id de pincel fora do padrão
// "flippad.<coleção>.<nome>".
bool add(Collection collection);
QList<Collection> all();

// Os materiais (ids do registro) viram pincéis de uma coleção.
Collection fromMaterials(const QString& id, const QString& category, const QStringList& materialIds);

inline const QString kPapercraft = QStringLiteral("Papercraft");
// Papel, papelão, cartolina e papel amassado. Chamar de novo não faz nada.
void addPapercraft();

} // namespace flippad::brushcollections
