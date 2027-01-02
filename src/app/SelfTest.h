#pragma once
#include <QString>

class QQuickWindow;

namespace flippad {

class EditorController;

// Teste de aceitação embutido (`flippad --self-test captura.png`): usa a interface de verdade, desenha um
// traço, cria camada e quadro, desfaz/refaz, salva e reabre um projeto, captura a janela e confere os
// pixels. Imprime uma linha por verificação e devolve 0 se tudo passou. Serve para comprovar que o
// pacote entregue (AppImage, .exe, APK) abre e funciona num ambiente limpo, sem nada instalado.
int runSelfTest(QQuickWindow* window, EditorController& editor, const QString& outputPng);

} // namespace flippad
