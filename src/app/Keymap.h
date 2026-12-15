#pragma once
#include <memory>

#include <QHash>
#include <QKeySequence>
#include <QObject>
#include <QSettings>
#include <QVariantList>
#include <QVariantMap>

namespace flippad {

// Atalhos de teclado configuráveis (V.3 fase 6), expostos ao QML como `keymap`.
//   - Cada ação tem um atalho padrão (desfazer/refazer seguem o padrão do sistema: Ctrl+Z / Cmd+Z, Ctrl+Y no Windows);
//   - o usuário troca gravando uma tecla (startRecording + recordKey), limpa ou volta ao padrão;
//   - conflitos são recusados com o nome de quem já usa a tecla (outra ação configurável ou um atalho fixo do app);
//   - só as mudanças são gravadas (.ini da interface, grupo "atalhos"); valor inválido no arquivo = padrão.
// O QML liga cada Shortcut a `keymap.sequences.<ação>` (texto portável: "Ctrl+Z", "Space"; no macOS o Qt troca Ctrl por
// Cmd sozinho) e mostra `keymap.actions` (com o texto nativo do sistema).
class Keymap : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap sequences READ sequences NOTIFY changed)
    // id -> lista: o atalho + as variações do sistema enquanto ele for o padrão (ex.: refazer = Ctrl+Y e Ctrl+Shift+Z)
    Q_PROPERTY(QVariantMap allSequences READ allSequences NOTIFY changed)
    Q_PROPERTY(QVariantList actions READ actions NOTIFY changed)
    Q_PROPERTY(QString recording READ recording NOTIFY recordingChanged) // ação esperando a tecla ("" = nenhuma)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
public:
    explicit Keymap(const QString& iniPath = QString(), QObject* parent = nullptr);
    ~Keymap() override;

    static QStringList actionIds();
    static QString labelFor(const QString& id);
    static QString defaultFor(const QString& id);
    // Atalhos fixos do app (não configuráveis): texto portável -> o que fazem. Usados para recusar conflitos.
    static const QHash<QString, QString>& reserved();

    QVariantMap sequences() const;
    QVariantMap allSequences() const;
    QStringList bindingsOf(const QString& id) const; // atalho atual + variações do sistema (se for o padrão)
    static QStringList standardAlternates(const QString& id); // variações do sistema além do padrão
    QVariantList actions() const;
    QString sequence(const QString& id) const { return current_.value(id); }
    QString recording() const { return recording_; }
    QString status() const { return status_; }

    // Normaliza um texto de atalho (portável); "" se inválido ou com mais de uma combinação.
    static QString normalized(const QString& text);
    // Atalho de uma tecla (do QML: event.key, event.modifiers). "" para teclas só de modificador.
    Q_INVOKABLE static QString fromKey(int key, int modifiers);
    Q_INVOKABLE static QString nativeText(const QString& portable);
    // Quem já usa este atalho (rótulo), sem contar a própria ação; "" = livre.
    Q_INVOKABLE QString conflict(const QString& id, const QString& sequence) const;
    Q_INVOKABLE bool assign(const QString& id, const QString& sequence); // false + status em conflito/inválido
    Q_INVOKABLE void clear(const QString& id);                           // ação sem atalho
    Q_INVOKABLE void reset(const QString& id);
    Q_INVOKABLE void resetAll();
    Q_INVOKABLE void startRecording(const QString& id);
    Q_INVOKABLE void cancelRecording();
    // Durante a gravação: Esc cancela, modificador sozinho espera, outra tecla tenta atribuir. true = tecla consumida.
    Q_INVOKABLE bool recordKey(int key, int modifiers);

signals:
    void changed();
    void recordingChanged();
    void statusChanged();

private:
    void setStatus(const QString& s);
    void save();

    std::unique_ptr<QSettings> settings_;
    QHash<QString, QString> current_; // id -> texto portável ("" = sem atalho)
    QString recording_;
    QString status_;
};

} // namespace flippad
