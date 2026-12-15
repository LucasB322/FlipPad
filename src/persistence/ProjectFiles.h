#pragma once
#include <QString>
#include <QStringList>

namespace flippad::projectfiles {

// Nomes e extensões dos projetos (V.3 fase 9).
// ".flipad" é a extensão oficial. Por dentro, o formato versionado e validado do ProjectSerializer (v5).
// ".flippad.json" (fases 1 a 8) continua abrindo; ao salvar, o projeto passa para ".flipad" ao lado, e o arquivo
// antigo NUNCA é alterado nem apagado (dá para voltar a ele a qualquer momento).
inline constexpr const char* kSuffix = ".flipad";
inline constexpr const char* kLegacySuffix = ".flippad.json";

bool isLegacy(const QString& path);
QString nameOf(const QString& path);                              // "Projeto 3"
QString savePathFor(const QString& path);                         // legado -> mesmo nome em .flipad
QString pathForName(const QString& folder, const QString& name);  // .flipad se existir; senão o legado; senão .flipad
QStringList names(const QString& folder);                         // mais recentes primeiro, sem repetir nomes
QString newPath(const QString& folder);                           // "Projeto N.flipad" que ainda não existe

} // namespace flippad::projectfiles
