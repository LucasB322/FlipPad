#pragma once

namespace flippad::papercraft {

// Registra os itens visuais desta versão no QML, no módulo "PaperCraft 1.0" (o módulo "FlipPad 1.0", do projeto atual,
// não muda). É chamado sozinho quando o aplicativo nasce (ver o .cpp), também nos testes de interface do projeto atual,
// que têm outro main; chamar de novo não faz nada.
void registerTypes();

} // namespace flippad::papercraft
