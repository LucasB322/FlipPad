// V.3.1: áudio na camada do app.
//  - A escolha do backend do Qt Multimedia (função pura: o plugin preferido não carrega, nenhum carrega, pedido explícito).
//  - MP3 importado pelo decodificador próprio (em segundo plano), salvo, aberto de novo, desfeito e refeito.
//  - Registrado DUAS vezes no CTest. "tst_audio_sem_sistema" roda com QT_MEDIA_BACKEND=naoexiste: é o pacote em que o
//    plugin de áudio do Qt não carrega. Antes, o MP3 ficava "lendo" para sempre (Qt 6.5) ou o programa fechava (Qt 6.4).
#include <QSet>
#include <QTemporaryDir>
#include <QtTest>

#include "app/AudioBackend.h"
#include "app/AudioController.h"
#include "app/EditorController.h"
#include "app/MediaBackendChoice.h"

using namespace flippad;

namespace {

QString fx(const char* name)
{
    return QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/") + QLatin1String(name);
}

bool withoutQtAudio()
{
    return qEnvironmentVariable("QT_MEDIA_BACKEND") == QLatin1String("naoexiste");
}

} // namespace

class TstAudio : public QObject {
    Q_OBJECT

private slots:
    void theBackendThatLoadsIsChosen()
    {
        const QList<MediaPlugin> plugins{{QStringLiteral("ffmpeg"), QStringLiteral("/p/ffmpeg")},
                                         {QStringLiteral("windows"), QStringLiteral("/p/windows")}};
        QStringList tried;
        const auto loader = [&tried](const QSet<QString>& good) {
            return [&tried, good](const MediaPlugin& p, QString* error) {
                tried << p.key;
                if (good.contains(p.key))
                    return true;
                *error = QStringLiteral("falta avcodec-60.dll");
                return false;
            };
        };
        // o preferido do Qt 6.5 carrega: nada muda, e só ele é conferido
        MediaBackendChoice c = chooseMediaBackend(plugins, QString(), true, loader({"ffmpeg", "windows"}));
        QVERIFY(c.usable);
        QVERIFY(c.request.isEmpty());
        QCOMPARE(tried, QStringList{"ffmpeg"});
        // o caso do pacote do Windows: o plugin ffmpeg não acha as DLLs dele, o nativo carrega
        tried.clear();
        c = chooseMediaBackend(plugins, QString(), true, loader({"windows"}));
        QVERIFY(c.usable);
        QCOMPARE(c.request, QStringLiteral("windows"));
        QVERIFY(c.note.contains(QStringLiteral("avcodec-60.dll")));
        QCOMPARE(tried, (QStringList{"ffmpeg", "windows"}));
        // nenhum carrega: o Qt Multimedia fica de fora (sem travar nem fechar)
        c = chooseMediaBackend(plugins, QString(), true, loader({}));
        QVERIFY(!c.usable);
        QVERIFY(c.request.isEmpty());
        // Qt anterior ao 6.5: o nativo vem primeiro
        tried.clear();
        const QList<MediaPlugin> linux{{QStringLiteral("ffmpeg"), QStringLiteral("a")}, {QStringLiteral("gstreamer"), QStringLiteral("b")}};
        c = chooseMediaBackend(linux, QString(), false, loader({"gstreamer"}));
        QVERIFY(c.usable);
        QVERIFY(c.request.isEmpty());
        QCOMPARE(tried, QStringList{"gstreamer"});
        c = chooseMediaBackend(linux, QString(), false, loader({"ffmpeg"}));
        QCOMPARE(c.request, QStringLiteral("ffmpeg"));
        // pedido explícito no ambiente: respeitado se carrega; se não, o Qt Multimedia fica de fora
        c = chooseMediaBackend(plugins, QStringLiteral("windows"), true, loader({"windows"}));
        QVERIFY(c.usable);
        QVERIFY(c.request.isEmpty());
        c = chooseMediaBackend(plugins, QStringLiteral("naoexiste"), true, loader({"ffmpeg", "windows"}));
        QVERIFY(!c.usable);
        QVERIFY(c.note.contains(QStringLiteral("naoexiste")));
        // nada em disco (plugins embutidos, como no iOS): o Qt decide
        c = chooseMediaBackend({}, QString(), true, loader({}));
        QVERIFY(c.usable);
        QVERIFY(c.request.isEmpty());
    }

    void anMp3IsImportedSavedAndReopened()
    {
        QTemporaryDir dir;
        EditorController editor{AnimationSettings{}, 3};
        AudioController audio{&editor};
        QVERIFY(audio.importAudio(fx("tom-pausa-tom.mp3"))); // decodifica em segundo plano
        QTRY_VERIFY_WITH_TIMEOUT(audio.hasAudio() && audio.decoded(), 10000);
        QVERIFY(!audio.decoding());
        QCOMPARE(audio.duration(), 1.5); // a duração real (sem o enchimento do codificador)
        QVERIFY2(audio.status().contains(QStringLiteral("importado")), qPrintable(audio.status()));
        const QByteArray peaks = audio.peaks();
        QVERIFY(peaks.size() > 100);

        // salvo e aberto de novo: o MP3 vai dentro do projeto e é decodificado outra vez ao abrir
        const QString path = dir.filePath(QStringLiteral("com-audio.flipad"));
        QVERIFY(editor.saveProject(path));
        EditorController reopened{AnimationSettings{}, 1};
        AudioController audio2{&reopened};
        QVERIFY(reopened.openProject(path));
        QTRY_VERIFY_WITH_TIMEOUT(audio2.hasAudio() && audio2.decoded(), 10000);
        QCOMPARE(audio2.duration(), 1.5);
        QCOMPARE(audio2.peaks(), peaks);

        // desfazer tira a faixa; refazer a devolve, pronta para tocar
        editor.undo();
        QTRY_VERIFY(!audio.hasAudio());
        editor.redo();
        QTRY_VERIFY_WITH_TIMEOUT(audio.hasAudio() && audio.decoded(), 10000);
        QCOMPARE(audio.peaks(), peaks);
    }

    // Mega Update: no computador, AC3 e CAF comprimido (ALAC) pelo FFmpeg do FlipPad, com ou sem o som do Qt
    void desktopDecodesAc3AndCompressedCaf()
    {
#ifndef FLIPPAD_HAS_FFMPEG
        QSKIP("compilado sem FFmpeg: AC3 e CAF comprimido dependem do decodificador do sistema");
#else
        for (const char* file : {"tone.ac3", "tone-alac.caf"}) {
            EditorController editor{AnimationSettings{}, 3};
            AudioController audio{&editor};
            QVERIFY2(audio.importAudio(fx(file)), qPrintable(audio.status()));
            QTRY_VERIFY_WITH_TIMEOUT(!audio.decoding(), 10000);
            QVERIFY2(audio.hasAudio() && audio.decoded(), qPrintable(QString::fromLatin1(file) + ": " + audio.status()));
            QVERIFY2(std::abs(audio.duration() - 0.256) < 0.03, qPrintable(QString::number(audio.duration())));
            int loud = 0;
            for (char p : audio.peaks())
                loud += uchar(p) > 20;
            QVERIFY(loud > 10);
        }
#endif
    }

    void withoutQtAudioNothingHangsAndMp3StillWorks()
    {
        EditorController editor{AnimationSettings{}, 3};
        AudioController audio{&editor};
        if (!withoutQtAudio()) {
            // com o sistema de som: o FLAC vai para o decodificador da plataforma e TERMINA (dando certo ou com aviso);
            // nunca fica "lendo" para sempre
            const bool started = audio.importAudio(fx("tone.flac"));
            QVERIFY(started || !audio.status().isEmpty());
            QTRY_VERIFY_WITH_TIMEOUT(!audio.decoding(), 30000);
            QVERIFY2(!audio.status().startsWith(QStringLiteral("Lendo")), qPrintable(audio.status()));
            return;
        }
        QVERIFY(!audio.canPlay());
        QCOMPARE(audio.playbackNote(), QStringLiteral("o sistema de som do Qt não carregou neste aparelho"));
#ifdef FLIPPAD_HAS_FFMPEG
        // no computador, o FFmpeg do FlipPad decodifica FLAC/AAC/M4A/AC3 com ou sem o som do Qt
        QCOMPARE(audio.formatsLabel(), QStringLiteral("MP3, MP2, WAV, AIFF, CAF, FLAC, AAC, M4A, AC3"));
        QVERIFY(audio.importAudio(fx("tone.flac")));
        QTRY_VERIFY_WITH_TIMEOUT(!audio.decoding(), 10000);
        QVERIFY2(audio.hasAudio() && audio.formatLabel() == QLatin1String("FLAC"), qPrintable(audio.status()));
#else
        QCOMPARE(audio.formatsLabel(), QStringLiteral("MP3, MP2, WAV, AIFF, CAF"));
        QVERIFY(!audio.importAudio(fx("tone.flac"))); // recusado na hora, com o motivo (antes: "lendo" para sempre)
        QVERIFY2(audio.status().contains(QStringLiteral("não pode ser decodificado neste aparelho")), qPrintable(audio.status()));
        QVERIFY(!audio.decoding());
#endif
        QVERIFY(audio.importAudio(fx("tom-pausa-tom.mp3"))); // e o MP3 entra
        QTRY_VERIFY_WITH_TIMEOUT(!audio.decoding() && audio.formatLabel() == QLatin1String("MP3") && audio.decoded(), 10000);
        QCOMPARE(audio.duration(), 1.5);
        QVERIFY(audio.importAudio(fx("tone24.wav"))); // WAV também (outro clipe)
        QVERIFY(audio.decoded());
        QVERIFY2(audioBackendNote().contains(QStringLiteral("naoexiste")), qPrintable(audioBackendNote())); // e diz o porquê
    }
};

QTEST_MAIN(TstAudio)
#include "tst_audio.moc"
