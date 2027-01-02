#pragma once
#include <QObject>
#include <QSettings>

namespace flippad::papercraft {

// As preferências que só existem na PaperCraft, no mesmo arquivo das outras preferências de interface (grupo
// "papercraft"): a abertura 3D (a maquete), a montagem do ateliê ao entrar no editor e o painel de camadas solto numa janela.
//
// A variável de ambiente FLIPPAD_SEM_MONTAGEM=1 pula as duas montagens nesta execução (autoteste, testes de interface e
// captura de telas, que medem posições logo depois de abrir); as preferências não mudam.
class PaperCraftPrefs : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool maquette READ maquette WRITE setMaquette NOTIFY changed) // a abertura é a maquete 3D (senão, as de folha)
    Q_PROPERTY(bool assembly READ assembly WRITE setAssembly NOTIFY changed)
    Q_PROPERTY(bool layersFloating READ layersFloating WRITE setLayersFloating NOTIFY changed)
    Q_PROPERTY(bool assembled READ assembled WRITE setAssembled NOTIFY assembledChanged) // já montou nesta execução
public:
    explicit PaperCraftPrefs(QSettings* settings, QObject* parent = nullptr);
    bool maquette() const { return maquette_; }
    void setMaquette(bool on);
    bool assembly() const { return assembly_; }
    void setAssembly(bool on);
    bool layersFloating() const { return layersFloating_; }
    void setLayersFloating(bool on);
    bool assembled() const { return assembled_; }
    void setAssembled(bool done);

signals:
    void changed();
    void assembledChanged();

private:
    QSettings* settings_; // do AppShell (pode ser nulo em testes isolados)
    bool maquette_ = true, assembly_ = true, layersFloating_ = false, assembled_ = false;
};

} // namespace flippad::papercraft
