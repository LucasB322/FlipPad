#pragma once
#include <QColor>
#include <QObject>
#include <QPointer>
#include <QString>

namespace flippad {
class BrushController;
class EditorController;
class StageController;
class TimelineController;
} // namespace flippad

namespace flippad::papercraft {

// O DESENHO E A TIMELINE EM PALAVRAS: a consulta de quem não vê (ou não vê bem) a tela. As frases são montadas na hora, do
// projeto aberto; quem as fala é o leitor de tela (Announcer) ou a voz do aplicativo. Também aparecem escritas na barra de apoio.
//   quadro    "Quadro 3 de 12. Personagem: 5 traços, no centro, 40% da largura e 55% da altura; azul e laranja. Cenário: vazia."
//   timeline  "12 quadros, 12 por segundo: 1 segundo. Este quadro dura 1 tempo. Vazios nesta camada: 4, 7."
//   pincel    "Pincel: Lápis HB, 6 px, opacidade 100%. Cor: azul-escuro."
class SceneReader : public QObject {
    Q_OBJECT
public:
    SceneReader(EditorController* editor, StageController* stage, TimelineController* timeline, BrushController* brushes, QObject* parent = nullptr);

    Q_INVOKABLE QString frame() const;       // o quadro atual, camada por camada, de cima para baixo
    Q_INVOKABLE QString place() const;       // só onde estou: quadro, camada e se há desenho nela
    Q_INVOKABLE QString layer() const;       // a camada atual e o estado dela
    Q_INVOKABLE QString timeline() const;    // a animação inteira
    Q_INVOKABLE QString tool() const;        // a ferramenta, o pincel e a cor
    Q_INVOKABLE QString toolName() const;
    Q_INVOKABLE static QString colorName(const QColor& color);
    Q_INVOKABLE void stepLayer(int step); // Alt + setas: a camada de cima (+1) ou a de baixo (-1)
    // contas que as lições do tutorial acompanham (projetos pequenos, de demonstração)
    Q_INVOKABLE int strokes() const;      // traços no projeto inteiro
    Q_INVOKABLE int hiddenLayers() const;
    Q_INVOKABLE int layerEffects() const; // efeitos ligados às camadas

private:
    QString content(int layerIndex) const; // o que há nesta camada, no quadro atual
    QPointer<EditorController> editor_;
    QPointer<StageController> stage_;
    QPointer<TimelineController> timeline_;
    QPointer<BrushController> brushes_;
};

} // namespace flippad::papercraft
