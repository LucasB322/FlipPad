// Os idiomas: todos os textos têm tradução, a troca vale na hora em todas as telas, os plurais, os números e as datas seguem o
// idioma, as letras existem e a escolha continua valendo na próxima vez que o aplicativo abre.
#include "Rig.h"

#include <QAccessible>
#include <QDataStream>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QFontInfo>
#include <QFont>
#include <QQmlExpression>
#include <QRawFont>
#include <QSettings>
#include <QTranslator>
#include <QXmlStreamReader>
#include <QtQml>

#include <functional>

#include "LanguageService.h"
#include "app/QmlTypes.h"
#include "domain/Language.h"

using namespace flippad;
using namespace flippad::papercraft;
using namespace flippad::papercraft::testing;

namespace {

struct Message {
    QString context, source;
    QStringList forms;
    bool plural = false, finished = true;
};

// um .ts de PaperCraft/i18n
QList<Message> tableOf(const QString& code)
{
    QList<Message> out;
    QFile file(QStringLiteral(FLIPPAD_SOURCE_DIR "/PaperCraft/i18n/flippad_%1.ts").arg(code));
    if (!file.open(QIODevice::ReadOnly))
        return out;
    QXmlStreamReader xml(&file);
    QString context;
    Message m;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            const QStringView name = xml.name();
            if (name == u"name") {
                context = xml.readElementText();
            } else if (name == u"message") {
                m = Message{context, QString(), QStringList(), xml.attributes().value(QLatin1String("numerus")) == QLatin1String("yes"), true};
            } else if (name == u"source") {
                m.source = xml.readElementText();
            } else if (name == u"translation") {
                m.finished = xml.attributes().value(QLatin1String("type")).isEmpty();
                if (!m.plural)
                    m.forms << xml.readElementText();
            } else if (name == u"numerusform") {
                m.forms << xml.readElementText();
            }
        } else if (xml.isEndElement() && xml.name() == u"message") {
            out << m;
        }
    }
    return out;
}

QStringList placesOf(const QString& text) // %1, %2, %n
{
    QStringList out;
    static const QRegularExpression place(QStringLiteral("%(?:\\d|n)"));
    for (auto it = place.globalMatch(text); it.hasNext();)
        out << it.next().captured();
    out.sort();
    return out;
}

// Um "idioma" que só põe todo texto traduzível entre ⟦ ⟧: o que aparecer sem as marcas não passou pela tradução.
class Marker : public QTranslator {
public:
    QString translate(const char*, const char* source, const char*, int) const override { return u'⟦' + QString::fromUtf8(source) + u'⟧'; }
    bool isEmpty() const override { return false; }
};

QVariant js(Rig& rig, const QString& code)
{
    QQmlExpression e(qmlContext(rig.window), rig.window, code);
    const QVariant v = e.evaluate();
    if (e.hasError())
        qWarning().noquote() << e.error().toString();
    return v;
}

struct Screen {
    const char* name;
    QString open, close; // expressões na Main.qml; `open` começando por "toque " aperta um botão
};
void openScreen(Rig& rig, const Screen& s)
{
    if (s.open.startsWith(QLatin1String("toque ")))
        rig.click(s.open.mid(6).toUtf8().constData());
    else if (!s.open.isEmpty())
        js(rig, s.open);
}

QString settingsPage(const char* page, const char* part = "")
{
    return QStringLiteral("settingsSheet.show('%1'); settingsSheet.show('%1', '%2')").arg(QLatin1String(page), QLatin1String(part));
}

// Tudo o que se abre a partir do Teatro e do editor. `full`: também cada capítulo do Tutorial e cada parte das Configurações.
QList<Screen> screensOf(bool theater, bool full)
{
    QList<Screen> out;
    if (theater) {
        out << Screen{"Teatro", {}, {}} << Screen{"Criar Novo", QStringLiteral("screens.item.theater.newOpen = true"), {}}
            << Screen{"Criar Novo, passo 2", QStringLiteral("toque format_social"), QStringLiteral("screens.item.theater.newOpen = false")};
        for (const char* d : {"menu", "renomear", "mover", "excluir", "pasta"})
            out << Screen{d, QStringLiteral("screens.item.theater.menuPath = library.lastPath || 'x'; screens.item.theater.menuName = 'Barco'; screens.item.theater.dialog = '%1'").arg(QLatin1String(d)),
                          QStringLiteral("screens.item.theater.dialog = ''")};
        out << Screen{"Idioma", settingsPage("idioma"), {}} << Screen{"Áudio", settingsPage("audio"), {}} << Screen{"Acessibilidade", settingsPage("acesso", "visao"), {}}
            << Screen{"Preferências gerais", settingsPage("geral", "editor"), {}} << Screen{"Tutorial", settingsPage("tutorial"), {}};
        if (full) {
            for (const char* p : {"leitores", "mobilidade", "movimento", "apoio"})
                out << Screen{p, settingsPage("acesso", p), {}};
            for (const char* p : {"abertura", "sobre"})
                out << Screen{p, settingsPage("geral", p), {}};
            for (const char* p : {"passos", "editor", "desenho", "animacao", "midia", "avancado", "licoes"})
                out << Screen{p, settingsPage("tutorial", p), {}};
            for (const char* p : {"conhecendo", "criar", "formatos", "organizar", "stage", "backstage", "desenhar", "paineis", "ocultar", "brush", "tamanho", "cores", "camadas",
                                  "papercraft", "materiais", "quadros", "duplicar", "velocidade", "timeline", "onion", "movimentos", "tocar", "importarsom", "biblioteca", "musicas",
                                  "referencia", "organizarmidia", "vfx", "transformar", "chaves", "exportar", "espaco"})
                out << Screen{p, settingsPage("tutorial", p), {}};
        }
        return out;
    }
    out << Screen{"editor", {}, {}};
    for (const char* p : {"brushLibraryOpen", "colorPanelOpen", "filtersOpen", "exportOpen", "audioOpen", "inputOpen", "addOpen", "modeMenuOpen", "settingsOpen"})
        out << Screen{p, QStringLiteral("screens.item.editorScreen.%1 = true").arg(QLatin1String(p)), QStringLiteral("screens.item.editorScreen.%1 = false").arg(QLatin1String(p))};
    out << Screen{"tela cheia", QStringLiteral("stage.setFullscreen(true)"), QStringLiteral("stage.setFullscreen(false)")};
    for (const char* t : {"hand", "eraser", "bucket", "eyedropper", "lasso", "wand", "blend", "text", "pencil"})
        out << Screen{t, QStringLiteral("stage.selectTool('%1')").arg(QLatin1String(t)), {}};
    out << Screen{"modo flipbook", QStringLiteral("timeline.flipbook = true"), QStringLiteral("timeline.flipbook = false")}
        << Screen{"barra de apoio", QStringLiteral("Access.assistBar = true; Access.stepButtons = true; Access.iconLabels = true"), QStringLiteral("Access.assistBar = false; Access.stepButtons = false; Access.iconLabels = false")};
    if (full) {
        for (const char* t : {"stage", "timeline", "brushes", "layers", "onion", "audio", "effects"})
            out << Screen{t, QStringLiteral("Tutorial.showHelp('%1', null)").arg(QLatin1String(t)), QStringLiteral("Tutorial.closeHelp()")};
        for (int step = 0; step < 7; ++step)
            out << Screen{"lição", step == 0 ? QStringLiteral("Tutorial.startLesson('primeira', 'vazio', 0)") : QStringLiteral("Tutorial.step = %1").arg(step),
                          step == 6 ? QStringLiteral("Tutorial.leaveLesson(false)") : QString()};
    }
    return out;
}

} // namespace

class TstIdiomas : public QObject {
    Q_OBJECT

    static LanguageService* service(Rig& rig) { return rig.engine.singletonInstance<LanguageService*>(qmlTypeId("PaperCraft", 1, 0, "Language")); }

    // tudo o que alguém pode ler ou ouvir agora: os textos à vista e o que um leitor de tela diria deles
    static QMap<QString, QString> texts(Rig& rig, bool visibleOnly = true)
    {
        QMap<QString, QString> out;
        QList<QQuickItem*> all;
        rig.items(rig.window->contentItem(), &all);
        const auto where = [](QQuickItem* i) {
            QStringList path;
            for (QQuickItem* p = i; p && path.size() < 6; p = p->parentItem())
                if (!p->objectName().isEmpty())
                    path << p->objectName();
                else if (path.isEmpty())
                    path << QString::fromLatin1(p->metaObject()->className()).section(u'_', 0, 0);
            return path.join(u'<');
        };
        const auto add = [&out](const QString& text, const QString& place) {
            if (!text.trimmed().isEmpty() && !out.contains(text))
                out.insert(text, place);
        };
        for (QQuickItem* i : std::as_const(all)) {
            if (visibleOnly && !i->isVisible())
                continue;
            if (i->inherits("QQuickText") || i->inherits("QQuickTextInput"))
                add(i->property("text").toString(), where(i));
            if (QAccessibleInterface* a = QAccessible::queryAccessibleInterface(i)) {
                add(a->text(QAccessible::Name), QStringLiteral("(nome) ") + where(i));
                add(a->text(QAccessible::Description), QStringLiteral("(descrição) ") + where(i));
            }
        }
        return out;
    }
    static void addTestProject(Rig& rig)
    {
        rig.library.createProject({{QStringLiteral("nome"), QStringLiteral("Barco")}});
        rig.library.createFolder(QStringLiteral("Rio"));
    }

    QFont systemFont_;

private slots:
    void initTestCase()
    {
        systemFont_ = QGuiApplication::font(); // antes de qualquer idioma
        qInstallMessageHandler(collectMessages);
        registerQmlTypes();
    }
    void init() { g_messages.clear(); }
    void cleanup()
    {
        LanguageService::apply(QStringLiteral("pt_BR"));
        if (!QTest::currentTestFailed())
            QVERIFY2(g_messages.isEmpty(), qPrintable(g_messages.join(u'\n')));
    }

    // ================================================================== os arquivos
    void languages_data()
    {
        QTest::addColumn<QString>("code");
        for (const LanguageService::Language& l : LanguageService::all())
            QTest::newRow(l.code) << QString::fromLatin1(l.code);
    }

    void theTenLanguagesAreInThePackage()
    {
        QStringList codes;
        for (const LanguageService::Language& l : LanguageService::all()) {
            codes << QString::fromLatin1(l.code);
            QVERIFY2(LanguageService::apply(codes.last()), l.code);
            QCOMPARE(LanguageService::inUse(), codes.last());
        }
        QCOMPARE(codes, (QStringList{"pt_BR", "en", "es", "fr", "de", "it", "ja", "ko", "zh_CN", "ru"}));
        // um código desconhecido não muda nada
        QVERIFY(!LanguageService::apply(QStringLiteral("xx")));
        QCOMPARE(LanguageService::inUse(), QStringLiteral("ru"));
    }

    // Todo texto do código tem tradução nos nove arquivos, com os mesmos lugares (%1, %n), e o .qm do pacote é o do .ts
    void everyTextIsTranslated_data() { languages_data(); }
    void everyTextIsTranslated()
    {
        QFETCH(QString, code);
        if (code == QLatin1String("pt_BR"))
            QSKIP("o português é o texto do código");
        const QList<Message> table = tableOf(code), reference = tableOf(QStringLiteral("en"));
        QVERIFY2(table.size() > 2000, qPrintable(QString::number(table.size())));
        QCOMPARE(table.size(), reference.size());
        QVERIFY(LanguageService::apply(code));
        QStringList wrong;
        for (const Message& m : table) {
            const QString id = m.source.left(60);
            if (!m.finished || m.forms.isEmpty() || m.forms.contains(QString())) {
                wrong << QStringLiteral("sem tradução: ") + id;
                continue;
            }
            const QStringList places = placesOf(m.source);
            for (const QString& form : m.forms)
                if (placesOf(form) != places && !(m.plural && placesOf(form).size() == places.size() - 1))
                    wrong << QStringLiteral("lugares diferentes: ") + id;
            const QString shown = QCoreApplication::translate(m.context.toUtf8().constData(), m.source.toUtf8().constData(), nullptr, m.plural ? 5 : -1);
            QStringList expected = m.forms;
            if (m.plural)
                for (QString& e : expected)
                    e.replace(QLatin1String("%n"), QLatin1String("5"));
            if (!expected.contains(shown))
                wrong << QStringLiteral("o .qm não é o do .ts (rode scripts/traducoes.py --compilar): ") + id + QStringLiteral(" -> ") + shown.left(60);
        }
        QVERIFY2(wrong.isEmpty(), qPrintable(QString::number(wrong.size()) + u'\n' + wrong.mid(0, 12).join(u'\n')));
    }

    // Com "-compress", o lrelease grava no .qm uma lista de contextos que às vezes fica sem a marca de fim. Procurar nela um contexto
    // que não está lá (quase todos os textos ficam no geral) lê a memória depois do arquivo, e no Windows isso fecha o programa.
    // Os arquivos do pacote não podem ter essa lista: scripts/traducoes.py gera sem ela.
    void theFilesAreSafeToSearch_data() { languages_data(); }
    void theFilesAreSafeToSearch()
    {
        QFETCH(QString, code);
        if (code == QLatin1String("pt_BR"))
            QSKIP("o português é o texto do código");
        QFile file(QStringLiteral(":/i18n/flippad_%1.qm").arg(code));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QDataStream in(&file);
        QCOMPARE(in.skipRawData(16), 16); // a assinatura
        QList<int> parts;                 // cada parte do arquivo: um código, o tamanho e os dados
        while (!in.atEnd()) {
            quint8 part = 0;
            quint32 size = 0;
            in >> part >> size;
            QCOMPARE(in.skipRawData(int(size)), int(size));
            parts << part;
        }
        QVERIFY(parts.contains(0x69)); // os textos
        QVERIFY2(!parts.contains(0x2f), "o .qm tem a lista de contextos: gere de novo com scripts/traducoes.py --compilar");
    }

    // Nenhuma tradução ficou igual ao português por esquecimento (as poucas iguais são nomes, siglas ou palavras iguais mesmo)
    void nothingStaysInPortuguese_data() { languages_data(); }
    void nothingStaysInPortuguese()
    {
        QFETCH(QString, code);
        if (code == QLatin1String("pt_BR"))
            QSKIP("o português é o texto do código");
        // letras e palavras que só o português tem entre os dez idiomas (o espanhol e o italiano dividem muitas com ele)
        static const QRegularExpression portuguese(QStringLiteral("[ãõ]|\\b(?:você|não|também|são|está|uma|às|quadros?|camadas?|arquivos?|nenhum)\\b"),
                                                   QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
        QStringList wrong;
        for (const Message& m : tableOf(code))
            for (const QString& form : m.forms) {
                const QString found = portuguese.match(form).captured().toLower();
                if (found.isEmpty() || (code == QLatin1String("es") && (found == QStringLiteral("está") || found == QLatin1String("uma")))
                    || (code == QLatin1String("fr") && found == QLatin1String("uma")))
                    continue;
                if (form == m.source && m.source.contains(QLatin1String("Português")))
                    continue;
                wrong << m.source.left(50) + QStringLiteral(" -> ") + form.left(70);
            }
        QVERIFY2(wrong.isEmpty(), qPrintable(wrong.mid(0, 12).join(u'\n')));
    }

    // ================================================================== as letras
    // Cada letra das traduções existe na fonte das telas (a do sistema ou as que vão no pacote): nada de quadradinhos.
    void everyLetterCanBeDrawn_data() { languages_data(); }
    void everyLetterCanBeDrawn()
    {
        QFETCH(QString, code);
        QVERIFY(LanguageService::apply(code));
        const QFont font = QGuiApplication::font();
        QList<QRawFont> raws;
        for (const QString& family : font.families())
            for (const QFontDatabase::WritingSystem ws : {QFontDatabase::Any, QFontDatabase::Japanese, QFontDatabase::Korean, QFontDatabase::SimplifiedChinese, QFontDatabase::Cyrillic}) {
                const QRawFont r = QRawFont::fromFont(QFont(family), ws);
                if (r.isValid())
                    raws << r;
            }
        QSet<QChar> letters;
        const auto collect = [&letters](const QString& text) {
            for (const QChar c : text)
                if (c.isLetterOrNumber() || c.isPunct())
                    letters.insert(c);
        };
        for (const Message& m : tableOf(code == QLatin1String("pt_BR") ? QStringLiteral("en") : code)) {
            if (code == QLatin1String("pt_BR"))
                collect(m.source);
            else
                for (const QString& form : m.forms)
                    collect(form);
        }
        for (const LanguageService::Language& l : LanguageService::all()) { // a lista de idiomas aparece em todos
            collect(QString::fromUtf8(l.name));
            collect(QString::fromUtf8(l.greeting));
        }
        QString missing;
        for (const QChar c : std::as_const(letters))
            if (!std::any_of(raws.cbegin(), raws.cend(), [c](const QRawFont& r) { return r.supportsCharacter(c); }) && !LanguageService::canShow(QString(c)))
                missing += c;
        QVERIFY2(missing.isEmpty(), qPrintable(missing));
    }

    // As fontes para o japonês, o coreano e o chinês só entram onde faltam letras: o resto continua na fonte de sempre.
    void latinLettersStayInTheSystemFont_data() { languages_data(); }
    void latinLettersStayInTheSystemFont()
    {
        QFETCH(QString, code);
        QVERIFY(LanguageService::apply(code));
        const QString sample = QStringLiteral("FlipPad: Quadro 12, 0:34 (x2) Aa Gg Rr Qq");
        for (const bool bold : {false, true}) {
            QFont now = QGuiApplication::font(), before = systemFont_;
            now.setPixelSize(40);
            before.setPixelSize(40);
            now.setBold(bold);
            before.setBold(bold);
            QCOMPARE(QFontInfo(now).family(), QFontInfo(before).family());
            QCOMPARE(QFontMetricsF(now).horizontalAdvance(sample), QFontMetricsF(before).horizontalAdvance(sample));
        }
    }

    // As fontes do pacote sozinhas cobrem o japonês, o coreano e o chinês das telas, para aparelhos sem fonte para eles.
    void thePackageBringsTheEastAsianLetters()
    {
        const std::initializer_list<std::pair<const char*, const char*>> own = {{"ja", "FlipPadJapones"}, {"ko", "FlipPadCoreano"}, {"zh_CN", "FlipPadChines"}};
        for (const auto& [code, file] : own) {
            const QRawFont font(QStringLiteral(":/fontes/%1.otf").arg(QLatin1String(file)), 16);
            QVERIFY2(font.isValid(), file);
            QString missing;
            for (const Message& m : tableOf(QLatin1String(code)))
                for (const QString& form : m.forms)
                    for (const QChar c : form)
                        if (c.unicode() >= 0x3000 && !font.supportsCharacter(c) && !missing.contains(c))
                            missing += c;
            QVERIFY2(missing.isEmpty(), qPrintable(QStringLiteral("%1 (rode scripts/fontes_cjk.py): %2").arg(QLatin1String(code), missing)));
        }
    }

    // ================================================================== plurais, números e datas
    void pluralsNumbersAndDates_data()
    {
        QTest::addColumn<QString>("code");
        QTest::addColumn<QStringList>("projects"); // 1, 2, 5, 21
        QTest::addColumn<QString>("half");
        QTest::addColumn<QString>("date");
        const auto row = [](const char* code, const QStringList& p, const char* half, const char* date) { QTest::newRow(code) << QString::fromLatin1(code) << p << QString::fromUtf8(half) << QString::fromUtf8(date); };
        row("pt_BR", {"1 projeto", "2 projetos", "5 projetos", "21 projetos"}, "0,5", "7 de mar. de 2026");
        row("en", {"1 project", "2 projects", "5 projects", "21 projects"}, "0.5", "Mar 7, 2026");
        row("es", {"1 proyecto", "2 proyectos", "5 proyectos", "21 proyectos"}, "0,5", "7 de mar de 2026");
        row("fr", {"1 projet", "2 projets", "5 projets", "21 projets"}, "0,5", "7 mars 2026");
        row("de", {"1 Projekt", "2 Projekte", "5 Projekte", "21 Projekte"}, "0,5", "7. März 2026");
        row("it", {"1 progetto", "2 progetti", "5 progetti", "21 progetti"}, "0,5", "7 mar 2026");
        row("ja", {"プロジェクト1件", "プロジェクト2件", "プロジェクト5件", "プロジェクト21件"}, "0.5", "2026年3月7日");
        row("ko", {"프로젝트 1개", "프로젝트 2개", "프로젝트 5개", "프로젝트 21개"}, "0.5", "2026년 3월 7일");
        row("zh_CN", {"1个项目", "2个项目", "5个项目", "21个项目"}, "0.5", "2026年3月7日");
        row("ru", {"1 проект", "2 проекта", "5 проектов", "21 проект"}, "0,5", "7 мар. 2026");
    }
    void pluralsNumbersAndDates()
    {
        QFETCH(QString, code);
        QFETCH(QStringList, projects);
        QFETCH(QString, half);
        QFETCH(QString, date);
        QVERIFY(LanguageService::apply(code));
        // como as telas fazem: 1 tem o seu texto; o resto usa %n (o russo tem três formas, e 21 volta a ser "проект")
        const auto count = [](int n) { return n == 1 ? say("1 projeto") : say("%n projetos", n); };
        QCOMPARE((QStringList{count(1), count(2), count(5), count(21)}), projects);
        QCOMPARE(localNumber(0.5, 1), half);
        QCOMPARE(localNumber(1234.0, 0), QStringLiteral("1234")); // sem separador de milhar: são tamanhos em pixels
        QString shown = appLocale().toString(QDate(2026, 3, 7), say("d 'de' MMM 'de' yyyy"));
        // os meses abreviados mudam de ponto entre versões do Qt (CLDR)
        const auto flat = [](QString s) { return s.remove(u'.').simplified(); };
        QCOMPARE(flat(shown), flat(date));
    }

    // ================================================================== a troca na hora
    // Tudo o que aparece nas telas passa pela tradução (exceto nomes próprios, siglas, formatos e o que a pessoa escreveu).
    void everythingOnTheScreensCanBeTranslated_data()
    {
        QTest::addColumn<bool>("theater");
        QTest::newRow("Teatro, Configurações e Tutorial") << true;
        QTest::newRow("editor") << false;
    }
    void everythingOnTheScreensCanBeTranslated()
    {
        QFETCH(bool, theater);
        Marker marker;
        QCoreApplication::installTranslator(&marker); // antes de tudo, como o idioma gravado: as camadas do projeto novo também contam
        Rig rig(false, QSize(1180, 720), theater);
        QVERIFY(rig.window);
        addTestProject(rig);
        // nomes próprios, siglas, unidades e teclas, e os idiomas, cada um no seu próprio nome
        static const QRegularExpression allowed(QStringLiteral("^(?:FlipPad|PaperCraft|Papercraft|Floyd|Steinberg|lib[a-z0-9]+|h264|hevc|mf|nvenc|qsv|amf|vaapi|videotoolbox|Barco|Rio|HD|Full HD|4K|\\d*K|FPS|fps|px|Hz|kHz|ms|BPM|OK|RGB|HEX|HSB|Ctrl|Shift|Alt|Esc|Enter|Del|Tab|Home|End|"
                                                                "PNG|JPG|JPEG|BMP|TIFF|TGA|GIF|MP4|MOV|WAV|MP3|H\\.?26[45]|HEVC|libx26[45]|AAC|VP9|WebM|Qt|x|F\\d+|[0-9A-F]*\\d[0-9A-F]*)$"));
        QStringList unmarked;
        QSet<QString> seen;
        const QStringList ownNames = [] {
            QStringList out;
            for (const LanguageService::Language& l : LanguageService::all())
                out << QString::fromUtf8(l.name) << QString::fromUtf8(l.greeting);
            return out;
        }();
        for (const Screen& s : screensOf(theater, true)) {
            openScreen(rig, s);
            QTest::qWait(90);
            const QMap<QString, QString> all = texts(rig);
            for (auto it = all.cbegin(); it != all.cend(); ++it) {
                if (seen.contains(it.key()))
                    continue;
                seen.insert(it.key());
                if (it.key().contains(u'⟦') || ownNames.contains(it.key()))
                    continue;
                static const QRegularExpression word(QStringLiteral("\\p{L}[\\p{L}\\d.]+"), QRegularExpression::UseUnicodePropertiesOption);
                bool strange = false;
                for (auto m = word.globalMatch(it.key()); m.hasNext() && !strange;)
                    strange = !allowed.match(m.next().captured()).hasMatch();
                if (strange)
                    unmarked << QStringLiteral("[%1] %2  @%3").arg(QLatin1String(s.name), it.key().left(80).replace(u'\n', u'/'), it.value());
            }
            if (!s.close.isEmpty())
                js(rig, s.close);
        }
        QCoreApplication::removeTranslator(&marker);
        setAppLocale(QLocale(QStringLiteral("pt_BR")));
        QVERIFY2(seen.size() > 100, qPrintable(QString::number(seen.size())));
        QVERIFY2(unmarked.isEmpty(), qPrintable(QString::number(unmarked.size()) + u'\n' + unmarked.join(u'\n')));
    }

    // Com o aplicativo aberto em português, a troca muda tudo o que está na tela, sem reiniciar: nada fica no idioma de antes.
    void theSwitchIsImmediate_data() { languages_data(); }
    void theSwitchIsImmediate()
    {
        QFETCH(QString, code);
        if (code == QLatin1String("pt_BR"))
            QSKIP("é de onde se sai");
        QSet<QString> old; // o que não pode mais aparecer: os textos em português que têm outra forma neste idioma
        for (const Message& m : tableOf(code))
            if (!m.forms.contains(m.source) && m.source.size() > 3)
                old.insert(m.source);
        for (const Message& m : tableOf(code)) // (uma palavra pode ser a tradução de outra: "Capa", em espanhol, é a camada)
            for (const QString& form : m.forms)
                old.remove(form);
        for (const LanguageService::Language& l : LanguageService::all()) // cada idioma aparece com o seu próprio nome
            old.remove(QString::fromUtf8(l.name));
        static const QSet<QString> everywhere{QStringLiteral("en"), QStringLiteral("ja"), QStringLiteral("ru")}; // nestes, todas as telas; nos outros, as principais
        static const QSet<QByteArray> main{"Teatro", "Criar Novo", "Idioma", "Acessibilidade", "Tutorial", "editor", "brushLibraryOpen", "exportOpen"};
        for (const bool theater : {true, false}) {
            Rig rig(false, QSize(1180, 720), theater);
            QVERIFY(rig.window);
            addTestProject(rig);
            QStringList left;
            const QStringList layerNames = [&rig] { // os nomes das camadas são do projeto: ficam como nasceram
                QStringList out;
                for (int i = 0; i < rig.editor.layers()->rowCount(); ++i)
                    out << rig.editor.layers()->index(i, 0).data(rig.editor.layers()->roleNames().key("layerName")).toString();
                return out;
            }();
            for (const Screen& s : screensOf(theater, false)) {
                if (!everywhere.contains(code) && !main.contains(s.name))
                    continue;
                service(rig)->setCurrent(QStringLiteral("pt_BR"));
                openScreen(rig, s);
                QTest::qWait(30);
                service(rig)->setCurrent(code); // com a tela já aberta
                QTest::qWait(30);
                const QMap<QString, QString> all = texts(rig);
                for (auto it = all.cbegin(); it != all.cend(); ++it)
                    if (old.contains(it.key()) && !layerNames.contains(it.key()))
                        left << QStringLiteral("[%1] %2  @%3").arg(QLatin1String(s.name), it.key().left(80), it.value());
                if (!s.close.isEmpty())
                    js(rig, s.close);
            }
            left.removeDuplicates();
            QVERIFY2(left.isEmpty(), qPrintable(QString::number(left.size()) + u'\n' + left.mid(0, 30).join(u'\n')));
        }
    }

    // Trocar de idioma não mexe em mais nada: o projeto, a tela aberta, os tamanhos e o estilo dos textos continuam.
    void onlyTheWordsChange()
    {
        Rig rig;
        QVERIFY(rig.window);
        rig.editor.layers();
        js(rig, QStringLiteral("screens.item.editorScreen.settingsOpen = true"));
        QTRY_VERIFY(rig.item("settingsHeading"));
        QQuickItem* heading = rig.item("settingsHeading");
        const QFont before = heading->property("font").value<QFont>();
        const bool undoBefore = rig.editor.canUndo();
        const bool dirtyBefore = rig.editor.isModified();
        for (const char* code : {"ja", "de", "ko", "ru", "zh_CN", "pt_BR"}) {
            service(rig)->setCurrent(QString::fromLatin1(code));
            QTest::qWait(20);
            QCOMPARE(rig.item("settingsHeading"), heading); // a mesma tela, no mesmo lugar
            const QFont now = heading->property("font").value<QFont>();
            QCOMPARE(now.pixelSize(), before.pixelSize());
            QCOMPARE(now.weight(), before.weight());
            QCOMPARE(now.families(), QGuiApplication::font().families());
        }
        QCOMPARE(rig.editor.canUndo(), undoBefore);
        QCOMPARE(rig.editor.isModified(), dirtyBefore);
        // e o tamanho dos textos continua obedecendo às Configurações depois da troca
        js(rig, QStringLiteral("Access.textScale = 1.4"));
        QTRY_VERIFY(heading->property("font").value<QFont>().pixelSize() > before.pixelSize());
        js(rig, QStringLiteral("Access.textScale = 1.0"));
    }

    // Quem acabou de desenhar e troca de idioma vê o "Desfazer" no idioma novo.
    void theHistoryFollowsTheLanguage()
    {
        Rig rig;
        QVERIFY(rig.window);
        rig.timeline.addFrame();
        const QString portuguese = rig.editor.undoText();
        QVERIFY(!portuguese.isEmpty());
        service(rig)->setCurrent(QStringLiteral("en"));
        const QString english = rig.editor.undoText();
        QVERIFY2(english != portuguese, qPrintable(english));
        QCOMPARE(english, say(portuguese.toUtf8().constData()));
    }

    // O cartão de um projeto que o Teatro ainda está lendo também fala o idioma (num computador rápido isso passa sem ninguém ver).
    void theCardSpeaksWhileTheProjectIsRead()
    {
        QVERIFY(LanguageService::apply(QStringLiteral("en")));
        QTemporaryDir dir;
        ProjectLibrary library(dir.filePath(QStringLiteral("projetos")));
        const QString path = library.createProject({{QStringLiteral("nome"), QStringLiteral("Barco")}});
        QVERIFY(!path.isEmpty());
        QVERIFY(QFile::copy(path, QString(path).replace(QLatin1String("Barco"), QLatin1String("Rio")))); // chegou por fora: ninguém o leu
        library.refresh();
        const auto cards = [&library] {
            QStringList out;
            for (int i = 0; i < library.rowCount(); ++i)
                out << library.index(i, 0).data(library.roleNames().key("infoText")).toString();
            return out;
        };
        QCOMPARE(cards().size(), 2);
        QVERIFY2(cards().contains(QStringLiteral("Reading…")), qPrintable(cards().join(QLatin1String(" / "))));
        QTRY_VERIFY2(!cards().contains(QStringLiteral("Reading…")), qPrintable(cards().join(QLatin1String(" / ")))); // e depois, os dados dele
        QVERIFY2(cards().filter(QStringLiteral("frames")).size() == 2, qPrintable(cards().join(QLatin1String(" / "))));
    }

    // ================================================================== a escolha
    void theLanguageCardsSwitch()
    {
        Rig rig(false, QSize(1180, 720), true);
        QVERIFY(rig.window);
        QVERIFY(rig.click("theaterSettingsButton"));
        QTRY_VERIFY(rig.item("settingsBook"));
        QVERIFY(rig.click("settingsTab_idioma"));
        QTRY_VERIFY(rig.item("language_ja"));
        QList<LanguageService::Language> order = LanguageService::all();
        order.move(0, order.size() - 1); // o português por último: é onde se começa
        for (const LanguageService::Language& l : std::as_const(order)) {
            QVERIFY2(rig.click((QByteArray("language_") + l.code).constData()), l.code);
            QTRY_COMPARE(LanguageService::inUse(), QString::fromLatin1(l.code));
            QCOMPARE(rig.item("settingsHeading")->property("text").toString(), say("Idioma")); // na hora, na própria tela
            QCOMPARE(rig.shell.settings()->value(QStringLiteral("idioma/codigo")).toString(), QString::fromLatin1(l.code));
        }
    }

    void theChoiceIsKeptAndNeverGuessed()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("papercraft.ini"));
        {
            QSettings s(path, QSettings::IniFormat);
            LanguageService l(&s);
            QCOMPARE(l.current(), QStringLiteral("pt_BR")); // de fábrica, seja qual for o idioma do aparelho (que só é oferecido)
            l.setCurrent(QStringLiteral("fr"));
        }
        QVERIFY(LanguageService::apply(QStringLiteral("pt_BR")));
        LanguageService::applySaved(path); // como o main.cpp, antes de tudo
        QCOMPARE(LanguageService::inUse(), QStringLiteral("fr"));
        {
            QSettings s(path, QSettings::IniFormat);
            LanguageService l(&s);
            QCOMPARE(l.current(), QStringLiteral("fr"));
            s.setValue(QStringLiteral("idioma/codigo"), QStringLiteral("klingon")); // arquivo mexido à mão
        }
        QVERIFY(LanguageService::apply(QStringLiteral("pt_BR")));
        LanguageService::applySaved(path);
        QCOMPARE(LanguageService::inUse(), QStringLiteral("pt_BR"));
    }

    // Um projeto novo nasce no idioma da pessoa; o que já existe fica com os nomes que ela deu.
    void newProjectsSpeakTheLanguage()
    {
        QVERIFY(LanguageService::apply(QStringLiteral("en")));
        Rig rig(false, QSize(1180, 720), true);
        QVERIFY(rig.window);
        const QString name = rig.library.suggestedName();
        QVERIFY2(name.startsWith(QLatin1String("Project")), qPrintable(name));
        const QString path = rig.shell.createProject({{QStringLiteral("nome"), name}});
        QVERIFY(!path.isEmpty());
        QStringList layers;
        const int role = rig.editor.layers()->roleNames().key("layerName");
        for (int i = 0; i < rig.editor.layers()->rowCount(); ++i)
            layers << rig.editor.layers()->index(i, 0).data(role).toString();
        layers.sort();
        QCOMPARE(layers, (QStringList{"Background", "Character", "Effects", "Scenery"}));
        service(rig)->setCurrent(QStringLiteral("pt_BR"));
        QStringList after;
        for (int i = 0; i < rig.editor.layers()->rowCount(); ++i)
            after << rig.editor.layers()->index(i, 0).data(role).toString();
        after.sort();
        QCOMPARE(after, layers);
    }
};

QTEST_MAIN(TstIdiomas)
#include "tst_idiomas.moc"
