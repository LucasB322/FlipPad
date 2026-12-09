#pragma once
#include <QObject>
#include <QString>
#include <QTimer>

namespace flippad {

class EditorController;

// Salvamento automático (V.3 fase 9): nenhum trabalho se perde por esquecer de salvar.
//  - com alterações, o projeto é gravado sozinho ~45 s depois da primeira mudança (nunca no meio de um traço, de uma
//    reprodução ou de outra gravação: espera e tenta de novo);
//  - ao ir para segundo plano (Android/iOS podem encerrar o app depois), ao fechar a janela e ao sair;
//  - ANTES de trocar de projeto (Novo/Abrir): se a gravação falhar, a troca é cancelada e o motivo aparece.
// A gravação é a mesma do botão Salvar (arquivo temporário + troca atômica + cópia de segurança da versão anterior).
class AutosaveController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString lastSaved READ lastSaved NOTIFY saved)
public:
    explicit AutosaveController(EditorController* editor, QObject* parent = nullptr);

    // Grava agora se houver alterações. true = nada a gravar ou gravado; false = falhou (motivo em lastError do editor).
    Q_INVOKABLE bool saveIfModified();
    QString lastSaved() const { return lastSaved_; }
    void setDelayMs(int ms) { delayMs_ = ms; } // testes

signals:
    void saved(const QString& path);

private:
    void scheduleIfModified();
    void onTimer();

    EditorController* editor_;
    QTimer timer_;
    int delayMs_ = 45000;
    QString lastSaved_;
};

} // namespace flippad
