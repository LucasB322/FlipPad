#include "LanguageService.h"

#include <QCoreApplication>
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QFontInfo>
#include <QGlyphRun>
#include <QGuiApplication>
#include <QLocale>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRawFont>
#include <QSettings>
#include <QTextLayout>
#include <QTranslator>

#include <algorithm>
#include <functional>
#include <memory>

#include "domain/Language.h"

namespace flippad::papercraft {

namespace {

const QString kKey = QStringLiteral("idioma/codigo");

// Uma tradução por texto: os arquivos têm um contexto só ("FlipPad") e, para a mesma palavra com outro sentido, uma exceção
// com o nome do arquivo ou da classe. Aqui se procura primeiro a exceção e depois o geral.
class Catalog : public QTranslator {
public:
    QString translate(const char* context, const char* source, const char* comment = nullptr, int n = -1) const override
    {
        const QString own = QTranslator::translate(context, source, comment, n);
        return own.isNull() ? QTranslator::translate("FlipPad", source, nullptr, n) : own;
    }
    bool isEmpty() const override { return false; }
};

struct Applied {
    QString code = QStringLiteral("pt_BR");
    std::unique_ptr<Catalog> catalog;
    QFont systemFont;
    bool fontKnown = false;
};

Applied& applied()
{
    static Applied state;
    return state;
}

// As fontes que desenham bem cada escrita, na ordem de preferência, nas quatro plataformas. A do sistema continua sendo a
// primeira de todas; estas só entram onde faltam letras (sem elas o Qt poderia misturar formas chinesas num texto japonês).
QStringList scriptFamilies(const QString& code)
{
    const QStringList ja{QStringLiteral("Yu Gothic UI"), QStringLiteral("Meiryo UI"), QStringLiteral("Hiragino Sans"), QStringLiteral("Hiragino Kaku Gothic ProN"),
                         QStringLiteral("Noto Sans CJK JP"), QStringLiteral("Noto Sans JP"), QStringLiteral("IPAexGothic")};
    const QStringList ko{QStringLiteral("Malgun Gothic"), QStringLiteral("Apple SD Gothic Neo"), QStringLiteral("Noto Sans CJK KR"), QStringLiteral("Noto Sans KR"),
                         QStringLiteral("NanumGothic")};
    const QStringList zh{QStringLiteral("Microsoft YaHei UI"), QStringLiteral("PingFang SC"), QStringLiteral("Noto Sans CJK SC"), QStringLiteral("Noto Sans SC"),
                         QStringLiteral("WenQuanYi Micro Hei")};
    if (code == QLatin1String("ko"))
        return ko + ja + zh;
    if (code == QLatin1String("zh_CN"))
        return zh + ja + ko;
    return ja + ko + zh; // nos outros idiomas elas servem só para a lista de idiomas e nomes de projetos
}

QFont fontFor(const QString& code)
{
    Applied& a = applied();
    if (!a.fontKnown) {
        a.systemFont = QGuiApplication::font();
        a.fontKnown = true;
        // as letras usadas nas telas, recortadas de fontes livres, para aparelhos sem fonte para estas escritas
        for (const char* file : {":/fontes/FlipPadJapones.otf", ":/fontes/FlipPadCoreano.otf", ":/fontes/FlipPadChines.otf"})
            if (QFile::exists(QLatin1String(file)))
                QFontDatabase::addApplicationFont(QLatin1String(file));
    }
    const QStringList present = QFontDatabase::families();
#ifdef Q_OS_DARWIN
    QStringList families{a.systemFont.family()}; // (a do sistema tem um nome reservado, que se pede como está)
#else
    // O nome da fonte do sistema pode ser um apelido (no Linux, "Sans Serif"). Numa lista de famílias o Qt passa por cima dele e
    // usa a próxima: sem trocar o apelido pela fonte de verdade, a interface inteira sairia com as letras latinas da japonesa.
    QStringList families{QFontInfo(a.systemFont).family()};
#endif
    for (const QString& f : scriptFamilies(code))
        if (present.contains(f) && !families.contains(f))
            families << f;
    QStringList own{QStringLiteral("FlipPad Japones"), QStringLiteral("FlipPad Coreano"), QStringLiteral("FlipPad Chines")};
    if (code == QLatin1String("ko"))
        own.move(1, 0);
    else if (code == QLatin1String("zh_CN"))
        own.move(2, 0);
    for (const QString& f : std::as_const(own))
        if (present.contains(f))
            families << f;
    QFont font = a.systemFont;
    font.setFamilies(families);
    return font;
}

QLocale localeOf(const QString& code) { return QLocale(code); }

} // namespace

const QList<LanguageService::Language>& LanguageService::all()
{
    static const QList<Language> list = {
        {"pt_BR", "Português (Brasil)", "Vamos animar!"},
        {"en", "English", "Let’s animate!"},
        {"es", "Español", "¡Vamos a animar!"},
        {"fr", "Français", "On anime ?"},
        {"de", "Deutsch", "Los, animieren wir!"},
        {"it", "Italiano", "Animiamo!"},
        {"ja", "日本語", "動かしてみよう！"},
        {"ko", "한국어", "함께 움직여 봐요!"},
        {"zh_CN", "简体中文", "一起来做动画吧！"},
        {"ru", "Русский", "Давайте оживлять!"},
    };
    return list;
}

bool LanguageService::isKnown(const QString& code)
{
    return std::any_of(all().cbegin(), all().cend(), [&](const Language& l) { return code == QLatin1String(l.code); });
}

LanguageService::LanguageService(QSettings* settings, QQmlEngine* engine, QObject* parent) : QObject(parent), settings_(settings), engine_(engine)
{
    const QString saved = settings_ ? settings_->value(kKey, QStringLiteral("pt_BR")).toString() : QStringLiteral("pt_BR");
    if (saved != current() && isKnown(saved))
        apply(saved);
    refreshFonts();
}

QString LanguageService::current() const { return applied().code; }
QString LanguageService::inUse() { return applied().code; }

bool LanguageService::apply(const QString& code)
{
    if (!isKnown(code))
        return false;
    std::unique_ptr<Catalog> next;
    if (code != QLatin1String("pt_BR")) { // (o português é o texto do código: não precisa de arquivo)
        next = std::make_unique<Catalog>();
        // FLIPPAD_IDIOMAS aponta uma pasta com .qm: quem traduz vê o resultado sem compilar o aplicativo
        const QString folder = qEnvironmentVariable("FLIPPAD_IDIOMAS", QStringLiteral(":/i18n"));
        if (!next->load(QStringLiteral("%1/flippad_%2.qm").arg(folder, code)))
            return false;
    }
    Applied& a = applied();
    if (a.catalog)
        QCoreApplication::removeTranslator(a.catalog.get());
    if (next)
        QCoreApplication::installTranslator(next.get());
    a.catalog = std::move(next); // o antigo só é solto depois de sair da lista do Qt
    a.code = code;
    if (qobject_cast<QGuiApplication*>(QCoreApplication::instance()))
        QGuiApplication::setFont(fontFor(code));
    setAppLocale(localeOf(code)); // por último: quem ouve já pede os textos no idioma novo
    return true;
}

void LanguageService::applySaved(const QString& settingsPath)
{
    const QString code = QSettings(settingsPath, QSettings::IniFormat).value(kKey).toString();
    if (isKnown(code))
        apply(code);
}

void LanguageService::setCurrent(const QString& code)
{
    if (code == current() || !apply(code))
        return;
    if (engine_)
        engine_->retranslate();
    refreshFonts();
    if (settings_)
        settings_->setValue(kKey, code);
    emit changed();
}

QVariantList LanguageService::languages() const
{
    QVariantList out;
    for (const Language& l : all())
        out << QVariantMap{{QStringLiteral("code"), QString::fromLatin1(l.code)}, {QStringLiteral("name"), QString::fromUtf8(l.name)},
                           {QStringLiteral("greeting"), QString::fromUtf8(l.greeting)}};
    return out;
}

QString LanguageService::deviceLanguage() const
{
    const QStringList wanted = QLocale::system().uiLanguages();
    for (const QString& w : wanted) {
        const QLocale device(w);
        for (const Language& l : all())
            if (QLocale(QString::fromLatin1(l.code)).language() == device.language())
                return QString::fromLatin1(l.code);
        break; // só o primeiro: é o que a pessoa escolheu
    }
    return {};
}

QString LanguageService::fontFamily() const { return QGuiApplication::font().family(); }

bool LanguageService::canShow(const QString& text)
{
    QTextLayout layout(text, QGuiApplication::font());
    layout.beginLayout();
    const QTextLine line = layout.createLine();
    layout.endLayout();
    if (!line.isValid())
        return text.isEmpty();
    const QList<QGlyphRun> runs = layout.glyphRuns();
    return !runs.isEmpty() && std::all_of(runs.cbegin(), runs.cend(), [](const QGlyphRun& run) { return !run.glyphIndexes().contains(0u); });
}

// Os textos que já estão na tela guardam a fonte com que nasceram: recebem as famílias novas (só as famílias: tamanho e peso
// continuam sendo de cada um). Os que nascerem depois já usam a fonte do aplicativo.
void LanguageService::refreshFonts()
{
    const QFont font = QGuiApplication::font();
    const QStringList families = font.families();
    const std::function<void(QQuickItem*)> visit = [&](QQuickItem* item) {
        const QVariant v = item->property("font");
        if (v.isValid() && v.metaType() == QMetaType::fromType<QFont>()) {
            QFont f = v.value<QFont>();
            if (f.families() != families && f.families().value(0) == families.value(0)) { // (o relógio de largura fixa tem a dele)
                f.setFamilies(families);
                item->setProperty("font", f);
            }
        }
        for (QQuickItem* child : item->childItems())
            visit(child);
    };
    for (QWindow* w : QGuiApplication::allWindows())
        if (auto* quick = qobject_cast<QQuickWindow*>(w))
            visit(quick->contentItem());
}

} // namespace flippad::papercraft
