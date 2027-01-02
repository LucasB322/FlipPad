#pragma once
#include <QString>
#include <QStringList>

namespace flippad::icons {

// Os ícones do ateliê (caminhos SVG numa grade de 24x24) e o nome falado de cada um (leitores de tela).
QString outline(const QString& name);    // contorno; "" se o ícone não existe
QString solid(const QString& name);      // preenchido (tocar, pausar, gravar...); "" se não tem
QString spokenName(const QString& name); // "Pincel", "Borracha"...; "" se não tem
QStringList names();                     // todos os ícones (testes)

} // namespace flippad::icons
