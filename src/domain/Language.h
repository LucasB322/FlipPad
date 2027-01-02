#pragma once
#include <QCoreApplication>
#include <QLocale>
#include <QObject>
#include <QString>

namespace flippad {

// O IDIOMA, visto pelo motor (dez/2026). Os textos ficam em português no código, que é o idioma de fábrica; a tradução é o
// mecanismo do Qt (tr, qsTr e um QTranslator ligado no aplicativo). Aqui ficam só as três coisas que as camadas sem QObject
// precisam: pedir um texto, escrever números e datas, e saber que o idioma mudou. Quem liga e troca o idioma é a interface
// (na versão PaperCraft, LanguageService). Sem ninguém ligar nada, tudo continua em português do Brasil.

// Um texto para a pessoa ler. A ferramenta de extração (scripts/traducoes.py) conhece este nome.
inline QString say(const char* text) { return QCoreApplication::translate("FlipPad", text); }
// Idem com quantidade (%n): `text` já no plural; o singular em português é outro texto.
inline QString say(const char* text, int n) { return QCoreApplication::translate("FlipPad", text, nullptr, n); }

// Um texto que se guarda para mostrar depois (o nome de um passo do histórico): fica o de fábrica, com as partes que o completam
// (%1, %2), e vira frase no idioma de quando alguém o lê, com sayKept. Assim, trocar de idioma vale também para o que já foi feito.
QString later(const char* text);
QString later(const char* text, const QString& part);
QString later(const char* text, qint64 part);
// Uma parte que é, ela mesma, um texto a traduzir: later("Efeito: %1", keptText("Sépia")).
QString keptText(const QString& source, const char* context = "FlipPad");
QString sayKept(const QString& kept);

// Marca um texto guardado numa tabela ou num controle, que é traduzido só na hora de mostrar (com say).
#define SAY_NOOP(text) text

QLocale appLocale();                        // português do Brasil até alguém trocar; sem separador de milhar
QString localNumber(double value, int decimals); // 0,5 / 0.5; decimals < 0 = só as casas que fizerem falta (até 3)

// Avisa quem guarda ou mostra textos de que é hora de pedi-los de novo.
class LanguageNotifier : public QObject {
    Q_OBJECT
public:
    static LanguageNotifier* instance();
    int revision() const { return revision_; } // muda a cada troca

signals:
    void changed();

private:
    friend void setAppLocale(const QLocale& locale);
    int revision_ = 0;
};

// Repete um sinal do objeto a cada troca de idioma (as telas pedem os textos outra vez).
template <class T, class Signal>
void onLanguageChange(T* object, Signal signal)
{
    QObject::connect(LanguageNotifier::instance(), &LanguageNotifier::changed, object, signal);
}

// Troca o idioma dos números e das datas e avisa (o tradutor já tem de estar ligado). Na thread da interface.
void setAppLocale(const QLocale& locale);

} // namespace flippad
