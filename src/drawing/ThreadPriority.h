#pragma once

namespace flippad {

// Baixa a prioridade da thread ATUAL (trabalho de fundo que nunca deve atrapalhar a interface). Linux/Android: nice 10
// só desta thread; Windows: abaixo do normal; macOS/iOS: classe de QoS "utility". Em outros sistemas não faz nada.
void lowerCurrentThreadPriority();

} // namespace flippad
