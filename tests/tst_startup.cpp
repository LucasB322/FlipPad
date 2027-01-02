// A ABERTURA de verdade (correção do "Montando o ateliê…" sem fim no Android, dez/2026).
//
// 1) O executável do FlipPad, como o usuário abre: `flippad --startup-check` sai com 0 quando a abertura termina no
//    Teatro (3 se a interface não montar, 4 se o tempo acabar) e imprime o registro da abertura. Roda com o laço de
//    desenho básico e com o laço com linha de desenho separada (o do Android).
// 2) O IncubationDriver: monta componentes assíncronos em fatias de tempo, sem depender de quadros desenhados, e para de
//    trabalhar quando não há nada para montar.
#include <QElapsedTimer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlIncubator>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

#include "app/AudioLibrary.h"
#include "app/IncubationDriver.h"
#include "app/StartupLog.h"
#include "media/SoundSynth.h"

#include <QThread>

using namespace flippad;

class TstStartup : public QObject {
    Q_OBJECT
private slots:
    void theRealStartupReachesTheTheater_data()
    {
        QTest::addColumn<QString>("loop");
        QTest::newRow("laço básico") << QStringLiteral("basic");
        QTest::newRow("laço com linha de desenho (o do Android)") << QStringLiteral("threaded");
    }

    void theRealStartupReachesTheTheater()
    {
        QFETCH(QString, loop);
        QTemporaryDir home;
        QVERIFY(home.isValid());
        QDir().mkpath(home.filePath(QStringLiteral("xdg")));
        QFile::setPermissions(home.filePath(QStringLiteral("xdg")), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        // primeira abertura num usuário novo: pasta de dados vazia (os sons iniciais são sintetizados, nada de projetos)
        env.insert(QStringLiteral("HOME"), home.path());
        env.insert(QStringLiteral("USERPROFILE"), home.path());
        env.insert(QStringLiteral("APPDATA"), home.filePath(QStringLiteral("appdata")));
        env.insert(QStringLiteral("LOCALAPPDATA"), home.filePath(QStringLiteral("localappdata")));
        env.insert(QStringLiteral("XDG_CONFIG_HOME"), home.filePath(QStringLiteral("config")));
        env.insert(QStringLiteral("XDG_DATA_HOME"), home.filePath(QStringLiteral("data")));
        env.insert(QStringLiteral("XDG_CACHE_HOME"), home.filePath(QStringLiteral("cache")));
        env.insert(QStringLiteral("XDG_RUNTIME_DIR"), home.filePath(QStringLiteral("xdg")));
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        env.insert(QStringLiteral("QT_QUICK_BACKEND"), QStringLiteral("software"));
        env.insert(QStringLiteral("QSG_RENDER_LOOP"), loop);
        // No workflow Sanitizers: o filho sai logo depois de chegar ao Teatro, com prévias de pincel ainda sendo lidas
        // pelo leitor de imagens assíncrono do Qt, que não é esperado ao encerrar (a memória volta ao sistema com o
        // processo). Este teste é sobre a abertura; os vazamentos são vigiados pelos demais testes, no próprio processo.
        const QString asan = env.value(QStringLiteral("ASAN_OPTIONS"));
        env.insert(QStringLiteral("ASAN_OPTIONS"), asan.isEmpty() ? QStringLiteral("detect_leaks=0") : asan + QStringLiteral(":detect_leaks=0"));
        QProcess app;
        app.setProcessEnvironment(env);
        QElapsedTimer clock;
        clock.start();
        app.start(QStringLiteral(FLIPPAD_APP_PATH), {QStringLiteral("--startup-check=120")});
        QVERIFY2(app.waitForStarted(20000), qPrintable(app.errorString()));
        QVERIFY(app.waitForFinished(150000));
        const QString out = QString::fromUtf8(app.readAllStandardOutput());
        const QString err = QString::fromUtf8(app.readAllStandardError());
        qInfo().noquote() << "abertura (" << loop << ") em" << clock.elapsed() << "ms de relógio:\n" << out;
        QVERIFY2(app.exitStatus() == QProcess::NormalExit && app.exitCode() == 0,
                 qPrintable(QStringLiteral("código %1\n%2\n%3").arg(app.exitCode()).arg(out, err.right(4000))));
        // as etapas, na ordem
        const QStringList steps = {QStringLiteral("iniciando"), QStringLiteral("controladores e bibliotecas prontos"),
                                   QStringLiteral("abertura na tela"), QStringLiteral("Main.qml carregado"),
                                   QStringLiteral("interface montada"), QStringLiteral("abertura concluída: Teatro na tela"),
                                   QStringLiteral("verificação da abertura: OK")};
        qsizetype at = 0;
        for (const QString& step : steps) {
            const qsizetype found = out.indexOf(step, at);
            QVERIFY2(found >= 0, qPrintable(QStringLiteral("etapa fora de ordem ou ausente: ") + step));
            at = found;
        }
        // quem montou a interface foi o IncubationDriver (fatias de tempo), não o ritmo dos quadros
        const QRegularExpression made(QStringLiteral("montagem: (\\d+) ms em (\\d+) fatias"));
        const QRegularExpressionMatch m = made.match(out);
        QVERIFY2(m.hasMatch(), qPrintable(out));
        QVERIFY(m.captured(2).toInt() >= 1);
        QVERIFY(!out.contains(QStringLiteral("ERRO")));
    }

    void theDriverBuildsWithoutAnyFrameInTimeSlicesAndThenRests()
    {
        IncubationDriver driver(5); // vive mais que o motor
        QQmlEngine engine;
        engine.setIncubationController(&driver);
        QTemporaryDir dir;
        // um componente pesado: 3000 objetos com ligações (sem janela: nenhum quadro é desenhado)
        QQmlComponent component(&engine);
        component.setData("import QtQuick\n"
                          "Item { Repeater { model: 3000; Item { property real k: index * 2; width: k + 1; height: width / 2 } } }",
                          QUrl::fromLocalFile(dir.filePath(QStringLiteral("pesado.qml"))));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        QQmlIncubator incubator(QQmlIncubator::Asynchronous);
        component.create(incubator);
        QVERIFY(incubator.isLoading()); // nada foi montado na hora: tudo fica para as fatias
        QTRY_VERIFY_WITH_TIMEOUT(incubator.isReady(), 20000);
        QVERIFY(driver.slices() >= 2); // em várias fatias (a linha principal respira entre elas)
        QVERIFY(driver.busyMs() >= 1);
        std::unique_ptr<QObject> made(incubator.object());
        QVERIFY(made);
        // sem nada para montar, não fica rodando à toa
        const int slices = driver.slices();
        QTest::qWait(200);
        QCOMPARE(driver.slices(), slices);
    }

    void theStartupLogKeepsStepsQmlErrorsAndThePreviousRun()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("diagnostico/abertura.txt"));
        {
            StartupLog log(path);
            log.mark(QStringLiteral("primeira etapa"));
            QQmlEngine engine;
            log.watch(&engine);
            QQmlComponent broken(&engine);
            broken.setData("import QtQuick\nItem { naoExiste: 1 }", QUrl::fromLocalFile(dir.filePath(QStringLiteral("defeito.qml"))));
            QVERIFY(broken.isError());
            std::unique_ptr<QObject> none(broken.create()); // o erro de criação vai para os avisos do motor
            QVERIFY(!none);
        }
        QFile first(path);
        QVERIFY(first.open(QIODevice::ReadOnly));
        QVERIFY(QString::fromUtf8(first.readAll()).contains(QStringLiteral("primeira etapa")));
        first.close();
        StartupLog again(path); // a abertura seguinte guarda a anterior (útil quando a última travou)
        again.mark(QStringLiteral("segunda abertura"));
        QFile previous(dir.filePath(QStringLiteral("diagnostico/abertura-anterior.txt")));
        QVERIFY(previous.open(QIODevice::ReadOnly));
        QVERIFY(QString::fromUtf8(previous.readAll()).contains(QStringLiteral("primeira etapa")));
        QVERIFY(again.text().contains(QStringLiteral("segunda abertura")));
        QVERIFY(!again.text().contains(QStringLiteral("primeira etapa")));
    }

    // um travamento da linha principal durante a abertura fica anotado (pela linha de vigia) e a volta também
    void theStallWatchNotesAFrozenMainLoop()
    {
        QTemporaryDir dir;
        StartupLog log(dir.filePath(QStringLiteral("abertura.txt")));
        log.startStallWatch(300);
        QTest::qWait(250); // respondendo: nada a anotar
        QVERIFY(!log.text().contains(QStringLiteral("sem responder")));
        log.mark(QStringLiteral("antes de travar"));
        QThread::msleep(1100); // a linha principal "trava"
        QTRY_VERIFY_WITH_TIMEOUT(log.text().contains(QStringLiteral("voltou a responder")), 3000);
        const QString text = log.text();
        QVERIFY2(text.contains(QStringLiteral("AVISO: a linha principal está sem responder")), qPrintable(text));
        QVERIFY(text.contains(QStringLiteral("antes de travar"))); // a última anotação antes do travamento
        log.stopStallWatch();
    }

    // primeira abertura: os sons iniciais da biblioteca são sintetizados numa linha separada (antes seguravam a janela)
    void theLibraryPreparesItsStarterSoundsInTheBackground()
    {
        QTemporaryDir dir;
        const int expected = int(media::builtinSoundKeys().size());
        {
            AudioLibrary lib(dir.filePath(QStringLiteral("Sons")), nullptr, AudioLibrary::Seeding::InBackground);
            QVERIFY(lib.preparingBuiltins());
            QVERIFY(lib.total() < expected); // o construtor voltou antes da síntese
            QVERIFY(lib.waitBuiltins());
            QVERIFY(!lib.preparingBuiltins());
            QCOMPARE(lib.total(), expected);
        }
        { // na segunda abertura já está tudo no disco: nada a sintetizar
            AudioLibrary again(dir.filePath(QStringLiteral("Sons")), nullptr, AudioLibrary::Seeding::InBackground);
            QVERIFY(!again.preparingBuiltins());
            QCOMPARE(again.total(), expected);
        }
        // fechar no meio da síntese: para entre um som e outro, sem travar nem estragar o índice
        QTemporaryDir other;
        { AudioLibrary closing(other.filePath(QStringLiteral("Sons")), nullptr, AudioLibrary::Seeding::InBackground); }
        AudioLibrary after(other.filePath(QStringLiteral("Sons")), nullptr, AudioLibrary::Seeding::InBackground);
        QVERIFY(after.waitBuiltins());
        QCOMPARE(after.total(), expected);
    }
};

QTEST_MAIN(TstStartup)
#include "tst_startup.moc"
