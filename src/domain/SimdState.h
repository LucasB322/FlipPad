#pragma once

namespace flippad {

// Limpa a metade alta dos registradores AVX (vzeroupper) em CPUs x86 com AVX; em outras CPUs não faz nada.
//
// Achado ao investigar a abertura (dez/2026): rotinas de desenho do Qt GUI (QImage::fill, QPainter...) do Qt 6.4.2 do
// Ubuntu deixam esses registradores "sujos". Daí em diante, toda conta em SSE daquela linha de execução (e das linhas
// criadas a partir dela, que herdam o estado) fica muito mais lenta: a síntese dos sons iniciais levou 1,7 s em vez de
// 0,1 s numa máquina de teste (medido; um vzeroupper devolve o tempo normal). Chame no começo de trabalhos de conta
// pesada que rodam depois de o Qt desenhar algo. Custa uma instrução.
void resetSimdState();

} // namespace flippad
