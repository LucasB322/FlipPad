#pragma once
#include <QColor>

namespace flippad {

// Cores do "papel" e da grade. Funções (e não globais) para evitar ordem de
// inicialização estática.
inline QColor paperColor() { return QColor(0xF7, 0xFC, 0xFF); }
inline QColor gridColor() { return QColor(0xCF, 0xE8, 0xF6); }

} // namespace flippad
