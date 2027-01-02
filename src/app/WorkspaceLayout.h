#pragma once
#include <QColor>
#include <QHash>
#include <QObject>
#include <QRectF>
#include <QString>
#include <QVariantList>

class QSettings;

namespace flippad {

class StageController;

// A ORGANIZAÇÃO DO ATELIÊ (papercraft 3D, dez/2026): onde fica cada janela de papel, quais estão recolhidas em abas,
// quais bibliotecas ficam "fixadas" abertas, se as ferramentas e o pincel estão soltos em janelas e o MODO de trabalho.
//
// Modos: "completo" (tudo à mão), "desenho" (a timeline recolhe na aba e o Stage cresce), "animacao" (a timeline ganha
// espaço) e "limpa" (tela limpa: a tela cheia do Stage). Cada modo lembra a própria timeline (altura e se estava
// recolhida): trocar de modo e voltar não perde o que se estava fazendo (quadro, camada, ferramenta e vista ficam).
//
// A geometria das janelas é guardada em frações do espaço livre (uma janela encostada à direita continua à direita numa
// tela de outro tamanho) e o tamanho em px; tudo sempre cabe na área de trabalho. As contas ficam aqui (testáveis), o
// QML só chama. "Restaurar organização" volta tudo ao lugar de fábrica.
class WorkspaceLayout : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY modeChanged)
    Q_PROPERTY(QVariantList tray READ tray NOTIFY revisionChanged)          // janelas recolhidas: {id, title, icon, color}
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)           // muda a cada mudança de janela (o QML relê)
    Q_PROPERTY(int resetSerial READ resetSerial NOTIFY resetSerialChanged)  // "Restaurar organização"
    // ferramentas e pincel soltos em janelas (sinal próprio: as janelas reagem a `revision` ao subir na pilha)
    Q_PROPERTY(bool toolsFloating READ toolsFloating WRITE setToolsFloating NOTIFY floatingChanged)
    Q_PROPERTY(bool brushFloating READ brushFloating WRITE setBrushFloating NOTIFY floatingChanged)
public:
    // `settings` guarda a organização (o mesmo arquivo das outras preferências); `stage` pode ser nulo (testes)
    WorkspaceLayout(QSettings* settings, StageController* stage, QObject* parent = nullptr);

    static const QStringList& modes(); // completo, desenho, animacao, limpa
    QString mode() const;
    void setMode(const QString& mode);
    Q_INVOKABLE QString modeLabel(const QString& mode) const; // "Completo", "Desenho"...

    // --- geometria das janelas (px da área de trabalho; `top` = espaço reservado em cima para a aba da janela)
    Q_INVOKABLE QRectF place(const QString& id, const QRectF& home, qreal areaW, qreal areaH, qreal minW, qreal minH,
                             qreal top = 0) const;
    Q_INVOKABLE QRectF moved(const QRectF& start, qreal dx, qreal dy, qreal areaW, qreal areaH, qreal top = 0) const;
    Q_INVOKABLE QRectF resized(const QRectF& start, qreal dw, qreal dh, qreal areaW, qreal areaH, qreal minW, qreal minH,
                               qreal top = 0) const;
    Q_INVOKABLE void store(const QString& id, const QRectF& rect, qreal areaW, qreal areaH, qreal top = 0);
    Q_INVOKABLE bool hasStored(const QString& id) const;
    Q_INVOKABLE int raise(const QString& id); // posição na pilha: a última tocada fica na frente
    static constexpr int kStackLimit = 900;   // a pilha vai de 1 a 900 (z = base + posição/1000)
    Q_INVOKABLE int stackOf(const QString& id) const { return stack_.value(id, 0); }

    // --- recolher em abas, fixar
    Q_INVOKABLE bool isMinimized(const QString& id) const { return minimized_.contains(id); }
    Q_INVOKABLE void setMinimized(const QString& id, bool minimized, const QString& title = QString(),
                                  const QString& icon = QString(), const QColor& color = QColor());
    Q_INVOKABLE void retitle(const QString& id, const QString& title); // a janela recolhida mudou de nome (outro idioma)
    Q_INVOKABLE void restoreAll(); // todas as abas voltam a ser janelas
    Q_INVOKABLE bool isPinned(const QString& id) const { return pinned_.contains(id); }
    Q_INVOKABLE void setPinned(const QString& id, bool pinned);

    bool toolsFloating() const { return toolsFloating_; }
    void setToolsFloating(bool floating);
    bool brushFloating() const { return brushFloating_; }
    void setBrushFloating(bool floating);

    Q_INVOKABLE void resetLayout(); // "Restaurar organização": lugares, abas, fixadas, ferramentas e modo de fábrica

    QVariantList tray() const;
    int revision() const { return revision_; }
    int resetSerial() const { return resetSerial_; }

signals:
    void modeChanged();
    void revisionChanged();
    void resetSerialChanged();
    void floatingChanged();

private:
    struct TrayEntry {
        QString title, icon;
        QColor color;
    };
    void touch();
    void saveModeTimeline(const QString& mode);
    void applyModeTimeline(const QString& mode);
    QString key(const QString& id, const char* field) const;

    QSettings* settings_;
    StageController* stage_;
    QString mode_ = QStringLiteral("completo"); // o último modo que não é a tela limpa
    QStringList minimizedOrder_;                // a ordem das abas
    QHash<QString, TrayEntry> minimized_;
    QHash<QString, bool> pinned_;
    QHash<QString, int> stack_;
    int stackTop_ = 0;
    bool toolsFloating_ = false;
    bool brushFloating_ = false;
    int revision_ = 0;
    int resetSerial_ = 0;
};

} // namespace flippad
