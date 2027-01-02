#pragma once
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariantList>

class QFont;
class QQmlEngine;
class QQuickItem;
class QSettings;

namespace flippad::papercraft {

// O IDIOMA do aplicativo (Configurações > Idioma). Usa o mecanismo do Qt: os textos estão em português no código, um arquivo
// por idioma fica em PaperCraft/i18n (.ts para editar, .qm no pacote), e a troca vale na hora, sem reiniciar:
//   1. o tradutor novo é ligado; 2. os números e as datas passam para o formato dele (appLocale) e os controladores avisam que
//   os textos mudaram; 3. a QML refaz as ligações com qsTr; 4. as letras do alfabeto dele entram na fonte das telas.
// O português do Brasil é o idioma de fábrica; o aplicativo nunca troca sozinho pelo idioma do aparelho, só o oferece.
class LanguageService : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString current READ current WRITE setCurrent NOTIFY changed) // "pt_BR", "en", "ja"...
    Q_PROPERTY(QVariantList languages READ languages CONSTANT)               // [{code, name, greeting}], cada um no próprio idioma
    Q_PROPERTY(QString deviceLanguage READ deviceLanguage CONSTANT)          // o do aparelho, se for um dos dez ("" = não é)
    Q_PROPERTY(QString fontFamily READ fontFamily NOTIFY changed)            // a família das telas
public:
    struct Language {
        const char* code;
        const char* name;     // no próprio idioma
        const char* greeting; // um exemplo curto, para a ficha do idioma
    };
    static const QList<Language>& all();
    static bool isKnown(const QString& code);

    explicit LanguageService(QSettings* settings, QQmlEngine* engine = nullptr, QObject* parent = nullptr);

    QString current() const;
    void setCurrent(const QString& code);
    QVariantList languages() const;
    QString deviceLanguage() const;
    QString fontFamily() const;

    // Liga o idioma gravado antes de os controladores nascerem (o projeto novo já ganha as camadas com o nome certo).
    static void applySaved(const QString& settingsPath);
    // Liga um idioma neste processo, sem gravar. Falso = o arquivo dele não está no pacote (fica como estava).
    static bool apply(const QString& code);
    static QString inUse(); // o idioma ligado agora neste processo
    // O texto aparece inteiro com as fontes deste aparelho? (nenhuma letra vira um quadradinho)
    Q_INVOKABLE static bool canShow(const QString& text);

signals:
    void changed();

private:
    void refreshFonts();
    QSettings* settings_;
    QPointer<QQmlEngine> engine_;
};

} // namespace flippad::papercraft
