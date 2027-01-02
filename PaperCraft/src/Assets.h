#pragma once
#include <QByteArray>
#include <QString>

namespace flippad::papercraft::assets {

// Os arquivos que vão dentro do programa e só existem nesta versão: os idiomas (:/i18n), as letras de outros alfabetos
// (:/fontes) e os sons do ateliê (:/sons). Ficam numa biblioteca própria para o aplicativo, as ferramentas e os testes usarem
// os mesmos.
QByteArray read(const QString& path); // vazio se não existir

} // namespace flippad::papercraft::assets
