// Mega Update, Parte 1 — a Área de Áudio sem interface: faixas e clipes, onde um som novo entra, mover com encaixe no
// quadro, aparar, dividir, duplicar, copiar/colar (inclusive para outro projeto), apagar um trecho, grupos, ganho,
// fades, keyframes com curvas, volume/mudo/solo/bloqueio/visibilidade das faixas, um passo do histórico por edição, uma
// decodificação por arquivo e a mistura (conferida AMOSTRA A AMOSTRA no mixer, sem dessincronia progressiva).
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "AudioFixtures.h"
#include "FakeAudioBackend.h"
#include "app/AudioController.h"
#include "app/AudioLibrary.h"
#include "media/SoundSynth.h"
#include "app/EditorController.h"
#include "media/AudioCodec.h"
#include "media/AudioMixer.h"
#include "persistence/ProjectSerializer.h"

using namespace flippad;

namespace {

QString fx(const char* name)
{
    return QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/") + QString::fromLatin1(name);
}

AnimationSettings canvas(int fps = 10)
{
    AnimationSettings s;
    s.canvasWidth = 160;
    s.canvasHeight = 90;
    s.framesPerSecond = fps;
    return s;
}

// Nível constante: a saída do mixer é o próprio ganho (fácil de conferir).
media::PcmAudio level(int rate, double seconds, qint16 value = 10000)
{
    media::PcmAudio p;
    p.sampleRate = rate;
    p.channels = 1;
    p.samples.assign(size_t(std::llround(rate * seconds)), value);
    return p;
}

QByteArray readFile(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

struct Rig {
    QTemporaryDir dir;
    FakeAudio fake;
    EditorController editor;
    AudioController audio;
    explicit Rig(int frames = 20, int fps = 10)
        : editor(canvas(fps), frames)
        , audio(&editor, fakeBackend(&fake))
    {
        audio.mixer().setOutputFormat(8000, 1);
    }
    AnimationDocument* doc() { return editor.document(); }
    const AudioArrangement& arr() { return doc()->audio(); }
    QString wav(const QString& name, const media::PcmAudio& pcm) { return writeWav(dir, name, pcm); }
    qint64 importAt(const QString& path, int frame)
    {
        editor.selectFrame(frame);
        if (!audio.importAudio(path))
            return 0;
        return audio.currentClipId();
    }
    // amostras de saída (8 kHz mono) de `fromSec` por `seconds`
    std::vector<qint16> render(double fromSec, double seconds)
    {
        media::AudioMixer& m = audio.mixer();
        m.setOutputFormat(8000, 1);
        m.seek(qint64(std::llround(fromSec * 1e6)));
        std::vector<qint16> out(size_t(std::llround(seconds * 8000)));
        m.render(out.data(), qint64(out.size()));
        return out;
    }
    qint16 at(double seconds) { return render(seconds, 1.0 / 8000)[0]; }
    const AudioClip& clip(qint64 id) { return *audio.clipById(quint64(id)); }
    int laneRow(qint64 clipId) { return audio.laneIndex(clip(clipId).laneId); }
};

} // namespace

class TstAudioArea : public QObject {
    Q_OBJECT
private slots:
    // ----------------------------------------------------------------------------------- onde um som entra
    void newSoundsGoToTheFirstFreeLaneAtThePlayhead()
    {
        Rig r;
        const QString a = r.wav("a.wav", level(8000, 1.0));
        const qint64 first = r.importAt(a, 0); // quadros de 100 ms: ocupa 0..1 s
        QVERIFY(first);
        QCOMPARE(r.arr().lanes.size(), 1);
        QCOMPARE(r.arr().lanes[0].name, QStringLiteral("Áudio 1"));
        const qint64 second = r.importAt(r.wav("b.wav", level(8000, 0.5, 5000)), 5); // 0,5 s: a faixa 1 está ocupada
        QCOMPARE(r.laneRow(second), 1);
        QCOMPARE(r.audio.clipStartUs(r.clip(second)), qint64(500'000));
        // a faixa atual (a do último clipe) tem preferência quando está livre ali
        const qint64 third = r.importAt(r.wav("c.wav", level(8000, 0.3, 3000)), 12); // 1,2 s
        QCOMPARE(r.laneRow(third), 1);
        r.audio.setCurrentLane(qint64(r.arr().lanes[0].id));
        const qint64 fourth = r.importAt(r.wav("d.wav", level(8000, 0.2)), 15);
        QCOMPARE(r.laneRow(fourth), 0);
        // a atual ocupada: a primeira livre; nenhuma livre: uma faixa nova
        const qint64 fifth = r.importAt(r.wav("f.wav", level(8000, 0.1)), 7); // 0,7 s: as duas faixas ocupadas ali
        QCOMPARE(r.laneRow(fifth), 2);
        QCOMPARE(r.arr().lanes.size(), 3);
        // o mesmo arquivo de novo: mesmo ativo (nada duplicado), outro clipe
        const qint64 again = r.importAt(a, 18);
        QVERIFY(again != first);
        QCOMPARE(r.clip(again).assetId, r.clip(first).assetId);
        QCOMPARE(r.doc()->assets().size(), 5);
        // na posição exata (arrastar um arquivo para a faixa)
        QVERIFY(r.audio.importAudioAt(r.wav("e.wav", level(8000, 0.2)), qint64(r.arr().lanes[0].id), 1.537));
        QCOMPARE(r.audio.clipStartUs(r.clip(r.audio.currentClipId())), qint64(1'537'000));
        QCOMPARE(r.clip(r.audio.currentClipId()).startFrame, 15); // ancorado no quadro daquele instante
        QCOMPARE(r.clip(r.audio.currentClipId()).offsetUs, qint64(37'000));
    }

    // ----------------------------------------------------------------------------------- mover
    void movingSnapsToFramesCarriesTheGroupAndRespectsLocks()
    {
        Rig r;
        const qint64 a = r.importAt(r.wav("a.wav", level(8000, 0.4)), 0);
        const qint64 b = r.importAt(r.wav("b.wav", level(8000, 0.4)), 0); // faixa 2
        r.audio.selectClip(a);
        QVERIFY(r.audio.moveSelection(0.13, 0, true)); // encaixa no quadro mais perto (100 ms)
        QCOMPARE(r.audio.clipStartUs(r.clip(a)), qint64(100'000));
        QVERIFY(r.audio.moveSelection(0.017, 0, false)); // sem encaixe: o ajuste fino fica no clipe
        QCOMPARE(r.audio.clipStartUs(r.clip(a)), qint64(117'000));
        QCOMPARE(r.clip(a).startFrame, 1);
        QCOMPARE(r.clip(a).offsetUs, qint64(17'000));
        QVERIFY(r.audio.moveSelection(-5.0, 0, false)); // não começa antes da animação
        QCOMPARE(r.audio.clipStartUs(r.clip(a)), qint64(0));
        // o clipe ancorado no quadro acompanha a mudança de exposição (o som continua junto do desenho)
        QVERIFY(r.audio.moveSelection(0.3, 0, true));
        QCOMPARE(r.clip(a).startFrame, 3);
        r.doc()->setFrameHold(0, 3); // o primeiro quadro passa a durar 300 ms
        QCOMPARE(r.audio.clipStartUs(r.clip(a)), qint64(500'000));
        r.doc()->setFrameHold(0, 1);
        // grupo: um anda, os dois andam
        r.audio.selectClip(a);
        r.audio.selectClip(b, true);
        QCOMPARE(r.audio.selectedCount(), 2);
        QVERIFY(r.audio.groupSelection());
        r.audio.clearSelection();
        r.audio.selectClip(b); // selecionar um seleciona o grupo
        QCOMPARE(r.audio.selectedCount(), 2);
        const qint64 aBefore = r.audio.clipStartUs(r.clip(a)), bBefore = r.audio.clipStartUs(r.clip(b));
        QVERIFY(r.audio.moveSelection(0.2, 0, true));
        QCOMPARE(r.audio.clipStartUs(r.clip(a)) - aBefore, qint64(200'000));
        QCOMPARE(r.audio.clipStartUs(r.clip(b)) - bBefore, qint64(200'000));
        QVERIFY(r.audio.ungroupSelection());
        r.audio.selectClip(b);
        QCOMPARE(r.audio.selectedCount(), 1);
        // trocar de faixa; faixa bloqueada recusa
        QVERIFY(r.audio.moveSelection(0, -1, false));
        QCOMPARE(r.laneRow(b), 0);
        QVERIFY(r.audio.setLaneLocked(qint64(r.arr().lanes[1].id), true));
        QVERIFY(!r.audio.moveSelection(0, 1, false));
        QVERIFY(r.audio.status().contains(QStringLiteral("bloqueada")));
        QCOMPARE(r.laneRow(b), 0);
        // a faixa dos clipes bloqueada: nada neles muda
        QVERIFY(r.audio.setLaneLocked(qint64(r.arr().lanes[0].id), true));
        r.audio.selectClip(a);
        const AudioClip before = r.clip(a);
        QVERIFY(!r.audio.moveSelection(0.5, 0, false));
        QVERIFY(!r.audio.trimClip(a, false, 0.2));
        QVERIFY(!r.audio.setClipGain(a, 0.5));
        QVERIFY(!r.audio.deleteSelection());
        QVERIFY(!r.audio.removeLane(qint64(r.arr().lanes[0].id)));
        QCOMPARE(r.clip(a), before);
        QVERIFY(r.audio.setLaneLocked(qint64(r.arr().lanes[0].id), false)); // o bloqueio em si se desfaz
        QVERIFY(r.audio.setClipGain(a, 0.5));
    }

    // ----------------------------------------------------------------------------------- aparar e dividir
    void trimmingKeepsTheSoundInPlace()
    {
        Rig r;
        media::PcmAudio ramp; // cada amostra = o próprio índice (8 kHz): dá para saber de onde veio
        ramp.sampleRate = 8000;
        ramp.channels = 1;
        for (int i = 0; i < 8000; ++i)
            ramp.samples.push_back(qint16(i));
        const qint64 c = r.importAt(r.wav("r.wav", ramp), 2); // começa em 200 ms
        QCOMPARE(r.at(0.5), qint16(2400)); // 500 ms na animação = 300 ms no arquivo
        // borda esquerda +150 ms: o clipe começa em 350 ms e o som continua onde estava
        QVERIFY(r.audio.trimClip(c, true, 0.35));
        QCOMPARE(r.audio.clipStartUs(r.clip(c)), qint64(350'000));
        QCOMPARE(r.clip(c).trimStartUs, qint64(150'000));
        QCOMPARE(r.at(0.5), qint16(2400));
        QCOMPARE(r.at(0.3), qint16(0)); // aparado
        // borda direita em 900 ms (= 700 ms do arquivo)
        QVERIFY(r.audio.trimClip(c, false, 0.9));
        QCOMPARE(r.clip(c).trimEndUs, qint64(700'000));
        QCOMPARE(r.at(0.89), qint16(5520));
        QCOMPARE(r.at(0.91), qint16(0));
        // não passa do arquivo nem do trecho mínimo
        QVERIFY(r.audio.trimClip(c, false, 99.0));
        QCOMPARE(r.clip(c).trimEndUs, qint64(1'000'000));
        QVERIFY(r.audio.trimClip(c, true, 99.0));
        QCOMPARE(r.clip(c).lengthUs(), AudioClip::kMinLengthUs);
        QVERIFY(r.audio.trimClip(c, true, -9.0)); // volta até o começo do arquivo
        QCOMPARE(r.clip(c).trimStartUs, qint64(0));
        QCOMPARE(r.audio.clipStartUs(r.clip(c)), qint64(200'000));
    }

    void splittingDoesNotChangeWhatIsHeard()
    {
        Rig r;
        media::PcmAudio ramp;
        ramp.sampleRate = 8000;
        ramp.channels = 1;
        for (int i = 0; i < 12000; ++i)
            ramp.samples.push_back(qint16(i % 30000));
        const qint64 c = r.importAt(r.wav("r.wav", ramp), 1);
        QVERIFY(r.audio.addVolumeKey(c, 0.2, 0.5) >= 0);
        QVERIFY(r.audio.addVolumeKey(c, 1.2, 1.0) >= 0);
        QVERIFY(r.audio.setClipFades(c, 0.1, 0.2));
        const std::vector<qint16> before = r.render(0, 2.0);
        r.editor.selectFrame(8); // 800 ms: 700 ms dentro do clipe
        r.audio.clearSelection();
        QVERIFY(r.audio.splitAtPlayhead());
        QCOMPARE(r.arr().clips.size(), 2);
        QCOMPARE(r.editor.undoText(), QStringLiteral("Dividir clipe de áudio"));
        const AudioClip& left = r.arr().clips[0];
        const AudioClip& right = r.arr().clips[1];
        QCOMPARE(left.lengthUs() + right.lengthUs(), qint64(1'500'000));
        QCOMPARE(r.audio.clipStartUs(right), qint64(800'000));
        QCOMPARE(left.fadeOutUs, qint64(0)); // o fade de saída fica com a parte da direita
        QCOMPARE(right.fadeInUs, qint64(0));
        QCOMPARE(right.fadeOutUs, qint64(200'000));
        // o envelope continua o mesmo nos dois lados (keyframe na borda com o volume daquele ponto)
        const std::vector<qint16> after = r.render(0, 2.0);
        int worst = 0;
        for (size_t i = 0; i < before.size(); ++i)
            worst = std::max(worst, std::abs(int(before[i]) - int(after[i])));
        QVERIFY2(worst <= 1, qPrintable(QString::number(worst)));
        // perto demais da borda: recusado com o motivo
        r.editor.selectFrame(1);
        QVERIFY(!r.audio.splitClipAt(qint64(left.id), 0.12));
        QVERIFY(r.audio.status().contains(QStringLiteral("ms")));
        r.editor.undo();
        QCOMPARE(r.arr().clips.size(), 1);
    }

    // ----------------------------------------------------------------------------------- duplicar, copiar, colar, apagar
    void duplicateCopyPasteAndDeleteRange()
    {
        Rig r;
        const qint64 a = r.importAt(r.wav("a.wav", level(8000, 0.5, 8000)), 0);
        r.audio.selectClip(a);
        QVERIFY(r.audio.duplicateSelection());
        const qint64 dup = r.audio.currentClipId();
        QVERIFY(dup != a);
        QCOMPARE(r.audio.clipStartUs(r.clip(dup)), qint64(500'000)); // logo depois, na mesma faixa
        QCOMPARE(r.laneRow(dup), 0);
        QCOMPARE(r.at(0.75), qint16(8000));
        // copiar e colar na agulha, a partir da faixa atual
        r.audio.selectClip(a);
        QVERIFY(r.audio.copySelection());
        QVERIFY(r.audio.canPaste());
        r.editor.selectFrame(12);
        QVERIFY(r.audio.paste());
        const qint64 pasted = r.audio.currentClipId();
        QCOMPARE(r.audio.clipStartUs(r.clip(pasted)), qint64(1'200'000));
        QCOMPARE(r.doc()->assets().size(), 1); // o mesmo arquivo
        // apagar um trecho do meio de um clipe: sobram dois pedaços, o resto não anda
        r.audio.clearSelection();
        r.audio.setCurrentLane(qint64(r.clip(pasted).laneId));
        QVERIFY(r.audio.deleteRange(1.3, 1.4));
        QCOMPARE(r.at(1.25), qint16(8000));
        QCOMPARE(r.at(1.35), qint16(0));
        QCOMPARE(r.at(1.45), qint16(8000));
        QCOMPARE(r.at(0.25), qint16(8000)); // outros clipes intactos
        QCOMPARE(r.editor.undoText(), QStringLiteral("Apagar trecho do áudio"));
        // recortar e colar em OUTRO projeto: o arquivo vai junto
        r.audio.selectClip(a);
        QVERIFY(r.audio.cutSelection());
        QCOMPARE(r.at(0.25), qint16(0));
        QVERIFY(r.editor.newProject());
        QVERIFY(r.doc()->assets().isEmpty());
        QVERIFY(r.audio.paste());
        QCOMPARE(r.doc()->assets().size(), 1);
        QCOMPARE(r.arr().clips.size(), 1);
        QCOMPARE(r.at(0.25), qint16(8000));
    }

    // ----------------------------------------------------------------------------------- volume
    void gainFadesKeysAndLanesShapeTheMix()
    {
        Rig r;
        const qint64 c = r.importAt(r.wav("a.wav", level(8000, 2.0, 10000)), 0);
        QCOMPARE(r.at(1.0), qint16(10000));
        QVERIFY(r.audio.setClipGain(c, 0.5));
        QCOMPARE(r.at(1.0), qint16(5000));
        QVERIFY(r.audio.setClipGain(c, 1.0));
        // fades lineares
        QVERIFY(r.audio.setClipFades(c, 0.4, 0.4));
        QCOMPARE(r.at(0.0), qint16(0));
        QVERIFY(std::abs(r.at(0.2) - 5000) <= 15);
        QVERIFY(std::abs(r.at(1.8) - 5000) <= 15);
        QCOMPARE(r.at(1.0), qint16(10000));
        QVERIFY(r.audio.setClipFades(c, 1.5, 1.5)); // não cabem: o que mudou cede
        QCOMPARE(r.clip(c).fadeInUs + r.clip(c).fadeOutUs, qint64(2'000'000));
        QVERIFY(r.audio.setClipFades(c, 0, 0));
        // keyframes: linear 100% -> 0% entre 0,5 e 1,5 s; depois "degrau" e "suave"
        QCOMPARE(r.audio.addVolumeKey(c, 0.5, 1.0), 0);
        QCOMPARE(r.audio.addVolumeKey(c, 1.5, 0.0), 1);
        QVERIFY(std::abs(r.at(1.0) - 5000) <= 15);
        QCOMPARE(r.at(0.25), qint16(10000)); // antes do primeiro: o valor dele
        QCOMPARE(r.at(1.75), qint16(0));     // depois do último: o valor dele
        QVERIFY(r.audio.setVolumeKeyCurve(c, 0, QStringLiteral("hold")));
        QCOMPARE(r.at(1.4), qint16(10000)); // segura até o próximo
        QVERIFY(r.audio.setVolumeKeyCurve(c, 0, QStringLiteral("smooth")));
        const int smooth = r.at(0.75); // smoothstep(0,25) = 0,15625 -> 84,4%
        QVERIFY2(std::abs(smooth - 8438) <= 20, qPrintable(QString::number(smooth)));
        QVERIFY(!r.audio.setVolumeKeyCurve(c, 0, QStringLiteral("quântica")));
        // arrastar um keyframe passando do outro: a ordem se refaz
        QCOMPARE(r.audio.moveVolumeKey(c, 0, 1.8, 0.4), 1);
        QCOMPARE(r.clip(c).keys[1].timeUs, qint64(1'800'000));
        QVERIFY(r.audio.removeVolumeKey(c, 1));
        QVERIFY(r.audio.clearVolumeKeys(c));
        QCOMPARE(r.at(1.0), qint16(10000));
        // faixa: volume, mudo, solo
        const qint64 lane = qint64(r.clip(c).laneId);
        QVERIFY(r.audio.setLaneVolume(lane, 0.25));
        QCOMPARE(r.at(1.0), qint16(2500));
        QVERIFY(r.audio.setLaneVolume(lane, 1.0));
        QVERIFY(r.audio.setLaneMuted(lane, true));
        QCOMPARE(r.at(1.0), qint16(0));
        QVERIFY(r.audio.setLaneMuted(lane, false));
        const qint64 other = r.importAt(r.wav("b.wav", level(8000, 2.0, 1000)), 0); // outra faixa, soma
        QCOMPARE(r.at(1.0), qint16(11000));
        QVERIFY(r.audio.setLaneSolo(qint64(r.clip(other).laneId), true)); // só a faixa em solo
        QCOMPARE(r.at(1.0), qint16(1000));
        QVERIFY(r.audio.setLaneVisible(lane, false)); // oculta continua tocando (é só a timeline)
        QVERIFY(r.audio.setLaneSolo(qint64(r.clip(other).laneId), false));
        QCOMPARE(r.at(1.0), qint16(11000));
        // a soma satura em vez de dar a volta
        QVERIFY(r.audio.setClipGain(c, 2.0));
        QVERIFY(r.audio.setLaneVolume(lane, 2.0));
        QCOMPARE(r.at(1.0), qint16(32767));
    }

    // ----------------------------------------------------------------------------------- faixas
    void lanesAreRenamedReorderedGroupedDuplicatedAndRemoved()
    {
        Rig r;
        const qint64 c = r.importAt(r.wav("a.wav", level(8000, 0.5)), 0);
        const qint64 lane = qint64(r.clip(c).laneId);
        const qint64 extra = r.audio.addLane(QStringLiteral("Ambiente"));
        QVERIFY(extra);
        QCOMPARE(r.audio.lanesModel()->count(), 2);
        QVERIFY(r.audio.renameLane(lane, QStringLiteral("Falas")));
        QVERIFY(!r.audio.renameLane(lane, QStringLiteral("   "))); // nome vazio não
        QVERIFY(r.audio.moveLane(extra, 0));
        QCOMPARE(r.arr().lanes[0].name, QStringLiteral("Ambiente"));
        QVERIFY(r.audio.setLaneGroup(lane, QStringLiteral("Diálogo")));
        QCOMPARE(r.audio.laneInfo(lane).value("group").toString(), QStringLiteral("Diálogo"));
        const qint64 copy = r.audio.duplicateLane(lane);
        QVERIFY(copy);
        QCOMPARE(r.arr().lanes.size(), 3);
        QCOMPARE(r.audio.laneIndex(quint64(copy)), r.audio.laneIndex(quint64(lane)) + 1); // logo abaixo
        QCOMPARE(r.arr().clips.size(), 2); // com cópia dos clipes
        QCOMPARE(r.at(0.25), qint16(20000)); // tocam juntos
        QVERIFY(r.audio.removeLane(copy));
        QCOMPARE(r.arr().clips.size(), 1);
        QCOMPARE(r.at(0.25), qint16(10000));
        // limite de faixas
        while (r.arr().lanes.size() < AudioLane::kMaxLanes)
            QVERIFY(r.audio.addLane());
        QCOMPARE(r.audio.addLane(), qint64(0));
        QVERIFY(r.audio.status().contains(QString::number(AudioLane::kMaxLanes)));
    }

    // ----------------------------------------------------------------------------------- histórico
    void everyEditIsOneStepAndDragsMergeIntoOne()
    {
        Rig r;
        const qint64 c = r.importAt(r.wav("a.wav", level(8000, 1.0)), 0);
        const int base = r.editor.undoStack()->count();
        for (double g : {0.9, 0.7, 0.5, 0.3})
            QVERIFY(r.audio.setClipGain(c, g, true));
        r.audio.endDrag();
        QCOMPARE(r.editor.undoStack()->count(), base + 1);
        for (double s : {0.6, 0.7, 0.8})
            QVERIFY(r.audio.trimClip(c, false, s, true));
        r.audio.endDrag();
        QCOMPARE(r.editor.undoStack()->count(), base + 2);
        QCOMPARE(r.clip(c).trimEndUs, qint64(800'000));
        r.editor.undo();
        QCOMPARE(r.clip(c).trimEndUs, qint64(1'000'000)); // o arraste inteiro desfeito de uma vez
        r.editor.undo();
        QCOMPARE(r.clip(c).gain, 1.f);
        r.editor.redo();
        r.editor.redo();
        QCOMPARE(r.clip(c).trimEndUs, qint64(800'000));
        // editar algo que não muda nada não cria passo
        const int now = r.editor.undoStack()->count();
        QVERIFY(r.audio.setClipGain(c, 0.3));
        QCOMPARE(r.editor.undoStack()->count(), now);
    }

    // ----------------------------------------------------------------------------------- decodificação
    void eachFileIsDecodedOnceAndUndoDoesNotDecodeAgain()
    {
        Rig r;
        r.editor.selectFrame(0);
        QVERIFY(r.audio.importAudio(fx("tone.flac"))); // decodificador da plataforma (o falso conta)
        QVERIFY(r.audio.waitDecoded());
        QCOMPARE(r.fake.decodes, 1);
        r.editor.selectFrame(10);
        QVERIFY(r.audio.importAudio(fx("tone.flac"))); // o mesmo arquivo: entra na hora, sem decodificar
        QVERIFY(!r.audio.decoding());
        QCOMPARE(r.fake.decodes, 1);
        QCOMPARE(r.arr().clips.size(), 2);
        r.audio.selectAllClips();
        QVERIFY(r.audio.deleteSelection());
        r.editor.undo();
        QVERIFY(r.audio.decoded());
        QCOMPARE(r.fake.decodes, 1);
        // um projeto salvo e reaberto decodifica cada arquivo uma vez, mesmo usado em dois clipes
        const QString path = r.dir.filePath("dois.flipad");
        QVERIFY(r.editor.saveProject(path));
        Rig other;
        QVERIFY(other.editor.openProject(path));
        QVERIFY(other.audio.waitDecoded());
        QCOMPARE(other.fake.decodes, 1);
        QCOMPARE(other.arr().clips.size(), 2);
        QVERIFY(other.audio.decoded());
    }

    // ----------------------------------------------------------------------------------- biblioteca (Albums)
    void theLibraryStartsWithOwnSoundsAndOrganizesThem()
    {
        Rig r;
        const QString root = r.dir.filePath(QStringLiteral("Sons"));
        auto lib = std::make_unique<AudioLibrary>(root, &r.audio, std::move(fakeBackend(&r.fake).decoder));
        // sons iniciais sintetizados pelo próprio FlipPad, em todas as categorias menos Vozes
        QCOMPARE(lib->total(), int(media::builtinSoundKeys().size()));
        QSet<QString> cats;
        for (int i = 0; i < lib->rowCount(); ++i) {
            const QModelIndex ix = lib->index(i);
            cats.insert(ix.data(AudioLibrary::CategoryRole).toString());
            QVERIFY(ix.data(AudioLibrary::DurationRole).toDouble() > 0.04);
            QVERIFY(!ix.data(AudioLibrary::PeaksRole).toByteArray().isEmpty());
        }
        QCOMPARE(cats, (QSet<QString>{"sfx", "music", "ambience", "foley"}));
        // determinísticos: outra pasta gera os mesmos arquivos (mesmo SHA-1)
        AudioLibrary again(r.dir.filePath(QStringLiteral("Sons2")), nullptr, std::move(fakeBackend(&r.fake).decoder));
        for (int i = 0; i < lib->rowCount(); ++i)
            QVERIFY(again.sound(lib->index(i).data(AudioLibrary::IdRole).toString()));
        // filtrar por categoria e buscar pelo nome
        lib->setCategory(QStringLiteral("ambience"));
        QCOMPARE(lib->count(), 3);
        lib->setCategory(QString());
        lib->setSearch(QStringLiteral("CHUVA"));
        QCOMPARE(lib->count(), 1);
        const QString chuva = lib->index(0).data(AudioLibrary::IdRole).toString();
        lib->setSearch(QString());
        // importar: decodifica para saber a duração; o mesmo arquivo de novo não duplica
        const QString wav = r.wav(QStringLiteral("trovão.wav"), level(8000, 1.25));
        QCOMPARE(lib->importFiles({QUrl::fromLocalFile(wav).toString()}, QStringLiteral("ambience")), 1);
        QVERIFY(lib->waitIdle());
        QCOMPARE(lib->total(), int(media::builtinSoundKeys().size()) + 1);
        QCOMPARE(lib->importFiles({wav}, QStringLiteral("sfx")), 1);
        QCOMPARE(lib->total(), int(media::builtinSoundKeys().size()) + 1);
        QVERIFY(lib->status().contains(QStringLiteral("já está")));
        const QString trovao = mediaAssetId(readFile(wav));
        QCOMPARE(lib->info(trovao).value("duration").toDouble(), 1.25);
        QCOMPARE(lib->info(trovao).value("category").toString(), QStringLiteral("ambience"));
        // FLAC pelo decodificador da plataforma (o falso), em segundo plano
        QCOMPARE(lib->importFiles({fx("tone.flac")}, QStringLiteral("music")), 1);
        QVERIFY(lib->busy());
        QVERIFY(lib->waitIdle());
        QCOMPARE(lib->total(), int(media::builtinSoundKeys().size()) + 2);
        // arquivo que não é áudio: recusado com o motivo
        QCOMPARE(lib->importFiles({fx("alpha.png")}, QStringLiteral("sfx")), 0);
        QVERIFY(lib->status().contains(QStringLiteral("alpha.png")));
        // favoritos, albums, renomear, mudar de categoria
        QVERIFY(lib->setFavorite(chuva, true));
        lib->setCategory(QStringLiteral("favorites"));
        QCOMPARE(lib->count(), 1);
        const QString album = lib->createAlbum(QStringLiteral("Curta da escola"));
        QVERIFY(!album.isEmpty());
        QVERIFY(lib->addToAlbum(chuva, album));
        QVERIFY(lib->addToAlbum(trovao, album));
        lib->setCategory(QStringLiteral("albums"));
        lib->setAlbum(album);
        QCOMPARE(lib->count(), 2);
        QCOMPARE(lib->albums().first().toMap().value("count").toInt(), 2);
        QVERIFY(lib->rename(trovao, QStringLiteral("Trovão longe")));
        QVERIFY(!lib->rename(trovao, QStringLiteral("  ")));
        QVERIFY(lib->setSoundCategory(trovao, QStringLiteral("foley")));
        QVERIFY(!lib->setSoundCategory(trovao, QStringLiteral("inventada")));
        // remover um som inicial: não volta sozinho; "restaurar" traz de volta
        const QString pop = [&] {
            for (int i = 0; i < lib->total(); ++i) {}
            AudioLibrary* l = lib.get();
            l->setCategory(QString());
            l->setAlbum(QString());
            l->setSearch(QStringLiteral("Pop"));
            return l->index(0).data(AudioLibrary::IdRole).toString();
        }();
        lib->setSearch(QString());
        QVERIFY(lib->remove(pop));
        QVERIFY(!lib->sound(pop));
        // tudo persiste ao abrir de novo
        lib.reset();
        lib = std::make_unique<AudioLibrary>(root, &r.audio, std::move(fakeBackend(&r.fake).decoder));
        QVERIFY(!lib->sound(pop));
        QCOMPARE(lib->info(trovao).value("name").toString(), QStringLiteral("Trovão longe"));
        QCOMPARE(lib->info(trovao).value("category").toString(), QStringLiteral("foley"));
        QVERIFY(lib->info(chuva).value("favorite").toBool());
        QCOMPARE(lib->info(chuva).value("albums").toStringList(), QStringList{QStringLiteral("Curta da escola")});
        QCOMPARE(lib->restoreBuiltins(), 1);
        QVERIFY(lib->sound(pop));
        // apagar o album não apaga os sons
        QVERIFY(lib->deleteAlbum(album));
        QVERIFY(lib->sound(chuva));
        QVERIFY(lib->albums().isEmpty());
    }

    void librarySoundsGoIntoTheProjectAndRecordingsIntoVoices()
    {
        Rig r;
        AudioLibrary lib(r.dir.filePath(QStringLiteral("Sons")), &r.audio, std::move(fakeBackend(&r.fake).decoder));
        lib.setSearch(QStringLiteral("Ding"));
        const QString ding = lib.index(0).data(AudioLibrary::IdRole).toString();
        r.editor.selectFrame(4);
        QVERIFY(lib.addToTimeline(ding));
        QCOMPARE(r.arr().clips.size(), 1);
        QCOMPARE(r.clip(r.audio.currentClipId()).startFrame, 4); // na agulha
        QCOMPARE(r.doc()->asset(r.clip(r.audio.currentClipId()).assetId)->data, lib.fileData(ding)); // o mesmo arquivo
        QCOMPARE(r.audio.name(), QStringLiteral("Ding"));
        // gravar: vira um clipe no projeto E um som em Vozes
        QVERIFY(r.audio.startRecording(false));
        r.fake.captured = level(16000, 0.8);
        QVERIFY(r.audio.stopRecording());
        QVERIFY(lib.waitIdle());
        lib.setSearch(QString());
        lib.setCategory(QStringLiteral("voices"));
        QCOMPARE(lib.count(), 1);
        QCOMPARE(lib.index(0).data(AudioLibrary::SourceRole).toString(), QStringLiteral("recorded"));
        // um arquivo trocado por fora da biblioteca não entra no projeto
        const QString path = lib.rootPath() + QLatin1Char('/') + lib.sound(ding)->file;
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("outro conteúdo");
        f.close();
        QVERIFY(!lib.addToTimeline(ding));
        QVERIFY(lib.status().contains(QStringLiteral("alterado")));
    }

    void previewPlaysOnceWithoutTouchingTheProject()
    {
        Rig r;
        AudioLibrary lib(r.dir.filePath(QStringLiteral("Sons")), &r.audio, std::move(fakeBackend(&r.fake).decoder));
        lib.setSearch(QStringLiteral("Clique"));
        const QString id = lib.index(0).data(AudioLibrary::IdRole).toString();
        const int steps = r.editor.undoStack()->count();
        lib.preview(id);
        QCOMPARE(lib.previewing(), id);
        QVERIFY(r.audio.previewingSound());
        QVERIFY(r.fake.running);
        QCOMPARE(r.editor.undoStack()->count(), steps); // o projeto não mudou
        QVERIFY(r.arr().clips.isEmpty());
        // o mixer da amostra entrega o som do começo
        std::vector<qint16> out(400 * 2);
        r.fake.mixer->render(out.data(), 400);
        QVERIFY(std::any_of(out.cbegin(), out.cend(), [](qint16 v) { return std::abs(v) > 1000; }));
        // termina sozinho quando o dispositivo tocou tudo
        r.fake.played = 10'000'000;
        QTRY_VERIFY(!r.audio.previewingSound());
        QVERIFY(lib.previewing().isEmpty());
        QVERIFY(!r.fake.running);
        // tocar a animação encerra a amostra
        r.importAt(r.wav("a.wav", level(8000, 1.0)), 0);
        lib.preview(id);
        QVERIFY(r.audio.previewingSound());
        r.editor.play();
        QVERIFY(!r.audio.previewingSound());
        QVERIFY(lib.previewing().isEmpty());
        QVERIFY(r.fake.running); // agora é o áudio do projeto
        QVERIFY(r.fake.mixer == &r.audio.mixer());
        r.editor.pause();
        // tocar de novo a mesma amostra para
        lib.preview(id);
        lib.preview(id);
        QVERIFY(!r.audio.previewingSound());
    }

    void aDamagedLibraryIndexIsSurvived()
    {
        QTemporaryDir dir;
        const QString root = dir.filePath(QStringLiteral("Sons"));
        { AudioLibrary lib(root, nullptr, nullptr); }
        QFile index(root + QStringLiteral("/biblioteca.json"));
        QVERIFY(index.open(QIODevice::ReadOnly));
        QJsonObject o = QJsonDocument::fromJson(index.readAll()).object();
        index.close();
        QJsonArray sounds = o["sounds"].toArray();
        QJsonObject evil = sounds[0].toObject();
        evil["file"] = "../../fora.wav"; // fora da pasta: ignorado
        evil["id"] = "sha1-" + QString(40, 'e');
        sounds.append(evil);
        QJsonObject noFile = sounds[1].toObject();
        noFile["id"] = "sha1-" + QString(40, 'f');
        noFile["file"] = "arquivos/nao-existe.wav";
        sounds.append(noFile);
        o["sounds"] = sounds;
        QVERIFY(index.open(QIODevice::WriteOnly | QIODevice::Truncate));
        index.write(QJsonDocument(o).toJson());
        index.close();
        {
            AudioLibrary lib(root, nullptr, nullptr);
            QCOMPARE(lib.total(), int(media::builtinSoundKeys().size()));
        }
        // índice ilegível: começa de novo com os sons iniciais (os arquivos continuam na pasta)
        QVERIFY(index.open(QIODevice::WriteOnly | QIODevice::Truncate));
        index.write("{ isto não é json");
        index.close();
        AudioLibrary lib(root, nullptr, nullptr);
        QCOMPARE(lib.total(), int(media::builtinSoundKeys().size()));
    }

    // ----------------------------------------------------------------------------------- sincronia
    void longPlaybackHasNoProgressiveDrift()
    {
        // 9 minutos, saída a 48 kHz, fonte a 44,1 kHz, em blocos de tamanho irregular: a amostra que sai no instante t é
        // a do arquivo em t (sem erro acumulado de um bloco para o outro)
        media::PcmAudio src;
        src.sampleRate = 44100;
        src.channels = 1;
        const qint64 frames = 44100LL * 60 * 9;
        src.samples.resize(size_t(frames));
        for (qint64 i = 0; i < frames; ++i)
            src.samples[size_t(i)] = qint16(i % 32000);
        AudioClip clip;
        clip.id = 1;
        clip.laneId = 1;
        clip.trimEndUs = src.durationUs();
        media::MixVoice v{std::make_shared<const media::PcmAudio>(std::move(src)), {0, 0, 9LL * 60 * 1'000'000}, 1.f, clip, 0};
        media::AudioMixer m;
        m.setOutputFormat(48000, 1);
        m.setVoices({v});
        m.seek(0);
        std::vector<qint16> block(4801);
        qint64 done = 0;
        const qint64 total = 48000LL * 60 * 9 - 48000;
        int checks = 0;
        while (done < total) {
            const qint64 n = std::min<qint64>(qint64(block.size()) - (done % 7), total - done);
            m.render(block.data(), n);
            // confere a primeira amostra do bloco: posição exata na fonte = done * 44100 / 48000
            const double srcPos = double(done) * 44100.0 / 48000.0;
            const qint64 s0 = qint64(std::floor(srcPos));
            const double expected = double(s0 % 32000) + (srcPos - double(s0)) * ((s0 + 1) % 32000 - s0 % 32000);
            if (s0 % 32000 != 31999) { // fora da volta da rampa
                QVERIFY2(std::abs(block[0] - expected) <= 1.0,
                         qPrintable(QStringLiteral("t=%1 s: %2 x %3").arg(double(done) / 48000).arg(block[0]).arg(expected)));
                ++checks;
            }
            done += n;
        }
        QVERIFY(checks > 5000);
        QCOMPARE(m.position(), total * 1'000'000 / 48000);
    }
};

QTEST_MAIN(TstAudioArea)
#include "tst_audioarea.moc"
