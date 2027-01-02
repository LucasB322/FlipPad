#pragma once
#include <QElapsedTimer>
#include <QObject>
#include <QStringList>

#include <atomic>
#include <memory>

class QQmlEngine;

namespace flippad {

// Registro da ABERTURA (correção do carregamento infinito no Android, dez/2026). Anota cada etapa da inicialização com
// o tempo desde o início do processo, os erros e avisos do QML e, se a interface não montar, o motivo. Vai para o console
// (no Android, o logcat) com o marcador "[abertura]" e para um arquivo na pasta de dados do aplicativo
// (diagnostico/abertura.txt; o da abertura anterior fica em abertura-anterior.txt). Ajustes > Sobre copia o registro.
//
// Também vigia a linha principal durante a abertura: se ela passar alguns segundos sem responder (algo travou a
// interface), uma linha separada anota isso no registro, com a última etapa alcançada. Assim um travamento num aparelho
// deixa rastro, em vez de só uma tela parada.
class StartupLog : public QObject {
    Q_OBJECT
public:
    explicit StartupLog(const QString& filePath = defaultPath(), QObject* parent = nullptr);
    ~StartupLog() override;

    void mark(const QString& step);  // uma etapa: "motor QML pronto", "interface montada"...
    void note(const QString& text);  // um detalhe (medida, aviso)
    void watch(QQmlEngine* engine);  // os erros e avisos do QML passam a entrar no registro
    void startStallWatch(int stallMs = 3000); // vigia a linha principal (até stopStallWatch)
    void stopStallWatch();

    QStringList qmlErrors() const { return qmlErrors_; } // erros do QML desta abertura, o mais recente por último
    QString text() const;
    QString filePath() const { return path_; }
    qint64 elapsedMs() const { return clock_.elapsed(); }
    static QString defaultPath(); // <dados do aplicativo>/diagnostico/abertura.txt

signals:
    void changed();

private:
    void append(const QString& text, bool warning, bool echo = true);

    QElapsedTimer clock_;
    QString path_;
    QStringList lines_;
    QStringList qmlErrors_;
    struct Watch;
    std::unique_ptr<Watch> watch_;
};

} // namespace flippad
