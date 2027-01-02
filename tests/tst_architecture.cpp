// FITNESS FUNCTIONS da arquitetura: a cada execução dos testes, impõem as regras de dependência entre módulos e a
// separação motor × interface descritas em docs/v3/02-arquitetura.md. Se um teste falhar, a mudança que o quebrou precisa
// de uma DECISÃO de arquitetura (atualizar a regra aqui e no documento), não de um remendo.
#include <functional>

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QtTest>

namespace {

const QString kSrc = QStringLiteral(FLIPPAD_SOURCE_DIR "/src");
const QString kQml = QStringLiteral(FLIPPAD_SOURCE_DIR "/qml");

// Quem pode incluir quem. Fase 1: linha de base medida. Fase 2 (DECISÃO): entram "stage" (vista, limites da área de
// trabalho, timecode; só depende do domínio) e "export" (renderização fora da tela; não conhece Qt Quick).
// Fase 3 (DECISÃO): entra "brushes" (biblioteca de pincéis e cores; só depende do domínio).
// Fase 5 (DECISÃO): entra "editing" (seleção, transformação, filtro na seleção; depende de domínio e desenho).
// Fase 7 (DECISÃO): entra "media" (validar/decodificar imagens, GIF, áudio e fontes; só depende do domínio e não conhece
// Qt Quick nem Qt Multimedia, que fica na camada app).
// V.3 redesign (DECISÃO): entra "brand" (logo e ilustrações lidas dos SVGs de branding/, texturas do ateliê e as telas
// de abertura; só depende do domínio). "rendering" passa a poder usar "brand" (textura da mesa e moldura do Stage) e
// entra "library" (o Teatro: biblioteca de projetos, miniaturas e Criar Novo; depende de domínio, persistência, desenho e
// exportação, que renderiza as miniaturas fora da tela).
// "domain" é a base de tudo; "app" é a única camada que enxerga todas as outras (é a fachada para o QML).
const QMap<QString, QSet<QString>>& allowedDependencies()
{
    static const QMap<QString, QSet<QString>> rules = {
        {"domain", {}},
        {"brand", {"domain"}},
        {"library", {"domain", "persistence", "drawing", "export", "media"}},
        {"stage", {"domain"}},
        {"materials", {"domain"}}, // as superfícies de papel dos pincéis Papercraft (dez/2026): quem desenha é "drawing"
        {"brushes", {"domain", "materials"}},
        {"drawing", {"domain", "materials"}},
        {"history", {"domain"}},
        {"animation", {"domain"}},
        {"timeline", {"domain"}},
        {"persistence", {"domain"}},
        {"rendering", {"domain", "drawing", "stage", "brand"}},
        {"export", {"domain", "drawing", "media"}},
        {"ffmpeg", {"domain", "drawing", "export", "media"}},
        {"editing", {"domain", "drawing"}},
        {"media", {"domain"}},
        {"app", {"domain", "materials", "stage", "brushes", "drawing", "editing", "history", "animation", "timeline", "persistence", "rendering", "export", "media", "ffmpeg", "brand", "library"}},
    };
    return rules;
}

// Módulos de MOTOR: nunca incluem Qt Quick/QML. Só "rendering" (itens do canvas e miniaturas) e "app" (fachada) o fazem.
const QSet<QString> kEngineModules = {"domain", "materials", "brand", "library", "stage", "brushes", "editing", "drawing", "history", "animation", "timeline", "persistence", "export", "media", "ffmpeg"};

QStringList sourceFiles(const QString& module)
{
    QStringList files;
    QDirIterator it(kSrc + '/' + module, {"*.h", "*.cpp"}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext())
        files << it.next();
    files.sort();
    return files;
}

QStringList includesOf(const QString& file, const QRegularExpression& pattern)
{
    QStringList found;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return found;
    const QStringList lines = QString::fromUtf8(f.readAll()).split('\n');
    for (const QString& line : lines) {
        const QRegularExpressionMatch m = pattern.match(line);
        if (m.hasMatch())
            found << m.captured(1);
    }
    return found;
}

int lineCount(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll().count('\n') + 1 : -1;
}

} // namespace

class TstArchitecture : public QObject {
    Q_OBJECT
private slots:
    void everyModuleUnderSrcHasADeclaredRule()
    {
        const QStringList dirs = QDir(kSrc).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        QVERIFY(!dirs.isEmpty());
        for (const QString& d : dirs)
            QVERIFY2(allowedDependencies().contains(d), qPrintable(QStringLiteral("o módulo novo \"%1\" precisa de uma regra de dependência (decisão de arquitetura)").arg(d)));
        for (auto it = allowedDependencies().begin(); it != allowedDependencies().end(); ++it)
            QVERIFY2(dirs.contains(it.key()), qPrintable(QStringLiteral("a regra \"%1\" não tem pasta em src/").arg(it.key())));
    }

    void modulesOnlyIncludeTheModulesTheyMayDependOn()
    {
        const QRegularExpression project(QStringLiteral("^\\s*#\\s*include\\s+\"([A-Za-z0-9_]+)/"));
        QStringList violations;
        for (auto it = allowedDependencies().begin(); it != allowedDependencies().end(); ++it) {
            const QString module = it.key();
            for (const QString& file : sourceFiles(module)) {
                for (const QString& target : includesOf(file, project)) {
                    if (target == module || !allowedDependencies().contains(target))
                        continue; // próprio módulo ou diretório que não é módulo (ex.: ".")
                    if (!it.value().contains(target))
                        violations << QStringLiteral("%1 inclui \"%2/\" (não permitido para \"%3\")").arg(QDir(kSrc).relativeFilePath(file), target, module);
                }
            }
        }
        QVERIFY2(violations.isEmpty(), qPrintable(violations.join('\n')));
    }

    void theDeclaredDependencyGraphIsAcyclic()
    {
        const auto& rules = allowedDependencies();
        QSet<QString> done, active;
        QString cycle;
        std::function<bool(const QString&)> visit = [&](const QString& m) {
            if (done.contains(m))
                return true;
            if (active.contains(m)) {
                cycle = m;
                return false;
            }
            active.insert(m);
            for (const QString& d : rules.value(m))
                if (!visit(d))
                    return false;
            active.remove(m);
            done.insert(m);
            return true;
        };
        for (auto it = rules.begin(); it != rules.end(); ++it)
            QVERIFY2(visit(it.key()), qPrintable(QStringLiteral("ciclo de dependência envolvendo \"%1\"").arg(cycle)));
    }

    void engineModulesNeverTouchQtQuickOrQml()
    {
        const QRegularExpression quick(QStringLiteral("^\\s*#\\s*include\\s+[<\"](QQuick[A-Za-z]*|QQml[A-Za-z]*|QtQuick[A-Za-z/]*|QtQml[A-Za-z/]*)[>\"]"));
        QStringList violations;
        for (const QString& module : kEngineModules)
            for (const QString& file : sourceFiles(module))
                for (const QString& header : includesOf(file, quick))
                    violations << QStringLiteral("%1 inclui <%2>: motor não pode depender de Qt Quick/QML").arg(QDir(kSrc).relativeFilePath(file), header);
        QVERIFY2(violations.isEmpty(), qPrintable(violations.join('\n')));
    }

    void noUnportableMathConstants()
    {
        // M_PI e afins não existem no MSVC (Windows) sem _USE_MATH_DEFINES, e o GCC do Linux nunca acusa:
        // e <numbers>/std::numbers não existem na libc++ do NDK 25 (Android). Use flippad::kPi (domain/MathConstants.h).
        // Achados nos workflows "Windows (testes)" e "Pacotes" (Android).
        const QRegularExpression posix(QStringLiteral("\\bM_(PI|PI_2|PI_4|1_PI|2_PI|E|SQRT2|SQRT1_2|LN2|LN10|LOG2E|LOG10E)\\b|<numbers>|std::numbers"));
        QStringList violations;
        for (const QString& root : {QStringLiteral(FLIPPAD_SOURCE_DIR "/src"), QStringLiteral(FLIPPAD_SOURCE_DIR "/tests"),
                                    QStringLiteral(FLIPPAD_SOURCE_DIR "/tools")}) {
            QDirIterator it(root, {QStringLiteral("*.cpp"), QStringLiteral("*.h")}, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString file = it.next();
                if (file.endsWith(QLatin1String("/tst_architecture.cpp"))) // este arquivo cita os nomes proibidos
                    continue;
                QFile f(file);
                if (!f.open(QIODevice::ReadOnly))
                    continue;
                int line = 0;
                while (!f.atEnd()) {
                    ++line;
                    const QString text = QString::fromUtf8(f.readLine());
                    if (!text.trimmed().startsWith(QLatin1String("//")) && posix.match(text).hasMatch())
                        violations << QStringLiteral("%1:%2").arg(QDir(QStringLiteral(FLIPPAD_SOURCE_DIR)).relativeFilePath(file)).arg(line);
                }
            }
        }
        QVERIFY2(violations.isEmpty(), qPrintable(QStringLiteral("constantes só do POSIX (use flippad::kPi): ") + violations.join(", ")));
    }

    void onlyTheFfmpegAdapterIncludesFfmpegHeaders()
    {
        // V.3 fase 8 (DECISÃO): o FFmpeg fica atrás da porta MediaBackend; nenhum outro módulo vê a libav*.
        const QRegularExpression libav(QStringLiteral("^\\s*#\\s*include\\s+[<\"](libav[a-z]*/|libsw[a-z]*/)[^>\"]*[>\"]"));
        QStringList violations;
        int adapterIncludes = 0;
        for (auto it = allowedDependencies().begin(); it != allowedDependencies().end(); ++it)
            for (const QString& file : sourceFiles(it.key())) {
                const QStringList found = includesOf(file, libav);
                if (it.key() == QLatin1String("ffmpeg"))
                    adapterIncludes += int(found.size());
                else
                    for (const QString& h : found)
                        violations << QStringLiteral("%1 inclui <%2>: só o módulo ffmpeg pode").arg(QDir(kSrc).relativeFilePath(file), h);
            }
        QVERIFY2(violations.isEmpty(), qPrintable(violations.join('\n')));
        if (QDir(kSrc).exists(QStringLiteral("ffmpeg")))
            QVERIFY(adapterIncludes > 0);
    }

    void theDomainStaysFreeOfPaintingAndWindowTypes()
    {
        // O domínio só conhece valores simples (QColor, QRect...). Pintura, janelas e Quick ficam fora dele.
        const QRegularExpression forbidden(QStringLiteral("^\\s*#\\s*include\\s+<(QImage|QPixmap|QPainter|QGuiApplication|QWindow|QOpenGL[A-Za-z]*|QQuick[A-Za-z]*|QQml[A-Za-z]*)>"));
        QStringList violations;
        for (const QString& file : sourceFiles(QStringLiteral("domain")))
            for (const QString& header : includesOf(file, forbidden))
                violations << QStringLiteral("%1 inclui <%2>").arg(QDir(kSrc).relativeFilePath(file), header);
        QVERIFY2(violations.isEmpty(), qPrintable(violations.join('\n')));
    }

    void qmlStaysPresentationOnly()
    {
        // Nada de E/S, rede, código dinâmico nem armazenamento no QML: a lógica mora nos motores e controladores em C++.
        const QRegularExpression forbidden(QStringLiteral("XMLHttpRequest|Qt\\.createQmlObject|Qt\\.include|LocalStorage|WorkerScript|Qt\\.labs\\.settings"));
        int functions = 0;
        QStringList violations;
        QDirIterator it(kQml, {"*.qml"}, QDir::Files);
        while (it.hasNext()) {
            const QString file = it.next();
            QFile f(file);
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QString text = QString::fromUtf8(f.readAll());
            if (forbidden.match(text).hasMatch())
                violations << QStringLiteral("%1 usa recurso proibido no QML (E/S, rede ou código dinâmico)").arg(QFileInfo(file).fileName());
            functions += text.count(QStringLiteral("function "));
        }
        QVERIFY2(violations.isEmpty(), qPrintable(violations.join('\n')));
        // Catraca: hoje são 7 funções (fase 4: a timeline nova não usa nenhuma), todas de apresentação (rolar a lista, atualizar o slider). Para criar lógica nova,
        // ela entra num controlador C++ (testável), não aqui. Se o número precisar subir, é uma decisão, não um remendo.
        QVERIFY2(functions <= 7, qPrintable(QStringLiteral("o QML passou de 7 funções (%1): a lógica nova deve ir para um controlador C++").arg(functions)));
    }

    void theEditorControllerDoesNotGrowAndNewFeaturesGoToFocusedControllers()
    {
        // O EditorController já reúne edição, camadas, reprodução, projetos e ferramentas (33 métodos e 35 propriedades para
        // o QML). Os recursos da V.3 entram em controladores novos e pequenos (docs/v3/02-arquitetura.md), e este tamanho
        // só pode diminuir.
        const int cpp = lineCount(kSrc + "/app/EditorController.cpp");
        const int h = lineCount(kSrc + "/app/EditorController.h");
        QVERIFY(cpp > 0 && h > 0);
        QVERIFY2(cpp <= 700, qPrintable(QStringLiteral("EditorController.cpp passou de 700 linhas (%1)").arg(cpp)));
        QVERIFY2(h <= 240, qPrintable(QStringLiteral("EditorController.h passou de 240 linhas (%1)").arg(h)));
    }
};

QTEST_MAIN(TstArchitecture)
#include "tst_architecture.moc"
