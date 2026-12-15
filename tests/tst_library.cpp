// Teatro (V.3): a biblioteca de projetos lida do armazenamento real. Confere que tudo é feito nos ARQUIVOS (criar,
// renomear, duplicar, mover, excluir para a lixeira e desfazer), que nada reescreve um projeto existente, que projetos
// danificados continuam na lista, que as miniaturas vêm do conteúdo real e que os metadados sobrevivem a reinícios.
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QTemporaryDir>
#include <QTest>

#include "drawing/Paper.h"
#include "library/NewProject.h"
#include "library/ProjectLibrary.h"
#include "persistence/ProjectSerializer.h"

using namespace flippad;

namespace {

QByteArray hashOf(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256);
}

QStringList names(const ProjectLibrary& lib)
{
    QStringList out;
    for (int r = 0; r < lib.rowCount(); ++r)
        out << lib.data(lib.index(r), ProjectLibrary::NameRole).toString();
    return out;
}

} // namespace

class TstLibrary : public QObject {
    Q_OBJECT
private slots:
    void everyFormatCreatesAValidProjectWithTheRightSizeFpsAndFrames()
    {
        QTemporaryDir dir;
        ProjectLibrary lib(dir.path());
        int n = 0;
        for (const FormatPreset& f : formatPresets()) {
            for (int k = 0; k < f.sizes.size(); ++k) {
                const QString name = QStringLiteral("p%1").arg(++n);
                const QString path = lib.createProject({{"nome", name}, {"formato", f.id}, {"largura", f.sizes[k].width()},
                                                        {"altura", f.sizes[k].height()}, {"fps", 15}, {"quadros", 5}});
                QVERIFY2(!path.isEmpty(), qPrintable(lib.lastError()));
                const ParsedProject p = ProjectSerializer::parseFile(path);
                QVERIFY2(p.ok(), qPrintable(p.error));
                QCOMPARE(QSize(p.settings.canvasWidth, p.settings.canvasHeight), f.sizes[k]);
                QCOMPARE(p.settings.framesPerSecond, 15);
                QCOMPARE(int(p.scene.frames.size()), 5);
                QCOMPARE(int(p.scene.layers.size()), 4); // fundo, cenário, personagem, efeitos
                // a proporção é exatamente a do formato
                const QStringList r = f.ratio.split(u':');
                QCOMPARE(f.sizes[k].width() * r[1].toInt(), f.sizes[k].height() * r[0].toInt());
            }
        }
        QCOMPARE(lib.totalCount(), n);
    }

    void aBackgroundIsRealContentSharedByAllInitialFramesAndPaperStaysEmpty()
    {
        QTemporaryDir dir;
        ProjectLibrary lib(dir.path());
        const QString colored = lib.createProject({{"nome", "Noite"}, {"largura", 960}, {"altura", 540}, {"quadros", 6}, {"fundo", "noite"}});
        const QString paper = lib.createProject({{"nome", "Papel"}, {"largura", 960}, {"altura", 540}, {"quadros", 6}, {"fundo", "papel"}});
        QVERIFY(!colored.isEmpty() && !paper.isEmpty());
        const ParsedProject c = ProjectSerializer::parseFile(colored);
        QVERIFY(c.ok());
        const LayerId bottom = c.scene.layers.first().id;
        const CelPtr first = c.scene.frames.first().cel(bottom);
        QVERIFY(first);
        for (const AnimationFrame& f : c.scene.frames)
            QCOMPARE(f.cel(bottom), first); // um conteúdo só (compartilhado), como "segurar" o fundo
        const ParsedProject p = ProjectSerializer::parseFile(paper);
        for (const AnimationFrame& f : p.scene.frames)
            for (const Layer& l : p.scene.layers)
                QVERIFY(!f.cel(l.id)); // papel padrão: nada pintado
    }

    void invalidChoicesAreRefusedWithAReasonAndNothingIsWritten()
    {
        QTemporaryDir dir;
        ProjectLibrary lib(dir.path());
        QVERIFY(lib.createProject({{"nome", "a"}, {"largura", 8000}, {"altura", 100}}).isEmpty());
        QVERIFY(!lib.lastError().isEmpty());
        QVERIFY(lib.createProject({{"nome", "b"}, {"fps", 0}}).isEmpty());
        QVERIFY(lib.createProject({{"nome", "c"}, {"quadros", 0}}).isEmpty());
        QVERIFY(lib.createProject({{"nome", "d"}, {"fundo", "arco-íris"}}).isEmpty());
        QCOMPARE(QDir(dir.path()).entryList({"*.flipad"}, QDir::Files).size(), 0);
        QVERIFY(!lib.createProject({{"nome", "Igual"}}).isEmpty());
        QVERIFY(lib.createProject({{"nome", "Igual"}}).isEmpty()); // não sobrescreve
        QVERIFY(lib.lastError().contains(QStringLiteral("Já existe")));
        // nome vazio ou com caracteres proibidos
        QCOMPARE(ProjectLibrary::sanitizeName(QStringLiteral("  a/b:c*?  ")), QStringLiteral("abc"));
        QVERIFY(ProjectLibrary::sanitizeName(QStringLiteral(".oculto")).isEmpty());
        const QString auto1 = lib.createProject({{"nome", ""}});
        QCOMPARE(QFileInfo(auto1).fileName(), QStringLiteral("Projeto 1.flipad"));
    }

    void renameDuplicateMoveAndRemoveWorkOnTheFilesAndCanBeUndone()
    {
        QTemporaryDir dir;
        ProjectLibrary lib(dir.path());
        const QString a = lib.createProject({{"nome", "Gato"}});
        QFile::copy(a, a + QStringLiteral(".bak")); // a cópia de segurança acompanha o projeto
        const QByteArray original = hashOf(a);
        lib.setFavorite(a, true);
        QVERIFY(lib.renameProject(a, QStringLiteral("Gato Azul")));
        const QString b = dir.filePath(QStringLiteral("Gato Azul.flipad"));
        QVERIFY(QFileInfo::exists(b) && !QFileInfo::exists(a));
        QVERIFY(QFileInfo::exists(b + QStringLiteral(".bak")));
        QCOMPARE(hashOf(b), original); // renomear não reescreve o conteúdo
        QVERIFY(lib.projectInfo(b).value("favorite").toBool()); // os metadados acompanham
        QVERIFY(lib.createProject({{"nome", "Cão"}}).size() > 0);
        QVERIFY(!lib.renameProject(b, QStringLiteral("Cão"))); // não pisa em outro
        QVERIFY(!lib.renameProject(b, QStringLiteral("///")));
        const QString copy = lib.duplicateProject(b);
        QCOMPARE(QFileInfo(copy).fileName(), QStringLiteral("Gato Azul (cópia).flipad"));
        QCOMPARE(hashOf(copy), original);
        QCOMPARE(QFileInfo(lib.duplicateProject(b)).fileName(), QStringLiteral("Gato Azul (cópia 2).flipad"));
        // pastas de verdade
        QVERIFY(lib.createFolder(QStringLiteral("Escola")));
        QVERIFY(!lib.createFolder(QStringLiteral("Escola")));
        QVERIFY(QFileInfo(dir.filePath(QStringLiteral("Escola"))).isDir());
        QVERIFY(lib.moveToFolder(b, QStringLiteral("Escola")));
        const QString moved = dir.filePath(QStringLiteral("Escola/Gato Azul.flipad"));
        QVERIFY(QFileInfo::exists(moved));
        QCOMPARE(hashOf(moved), original);
        QVERIFY(!lib.removeFolder(QStringLiteral("Escola"))); // não está vazia
        lib.setFolder(QStringLiteral("Escola"));
        QCOMPARE(names(lib), QStringList{QStringLiteral("Gato Azul")});
        // excluir = mover para a lixeira; desfazer devolve o mesmo arquivo ao mesmo lugar
        QVERIFY(lib.removeProject(moved));
        QVERIFY(!QFileInfo::exists(moved));
        QVERIFY(lib.canUndo());
        const QStringList trash = QDir(dir.filePath(QStringLiteral(".teatro/lixeira"))).entryList({"*.flipad"}, QDir::Files);
        QCOMPARE(trash.size(), 1);
        QVERIFY(lib.undoRemove());
        QVERIFY(QFileInfo::exists(moved));
        QCOMPARE(hashOf(moved), original);
        QVERIFY(lib.projectInfo(moved).value("favorite").toBool());
        QVERIFY(lib.moveToFolder(moved, QString())); // de volta à raiz
        QVERIFY(lib.removeFolder(QStringLiteral("Escola")));
        QVERIFY(!QFileInfo::exists(dir.filePath(QStringLiteral("Escola"))));
    }

    // Mega Update, Parte 3: a lixeira do Teatro (lista, restaurar sem pisar em ninguém, apagar de vez, esvaziar)
    void theTrashListsRestoresWithoutOverwritingAndDeletesForever()
    {
        QTemporaryDir dir;
        ProjectLibrary lib(dir.path());
        const QString a = lib.createProject({{"nome", "Gato"}});
        QFile::copy(a, a + QStringLiteral(".bak"));
        const QByteArray original = hashOf(a);
        lib.setFavorite(a, true);
        QVERIFY(lib.removeProject(a));
        QCOMPARE(lib.trashItems().size(), 1);
        const QVariantMap item = lib.trashItems().first().toMap();
        QCOMPARE(item.value("name").toString(), QStringLiteral("Gato"));
        QVERIFY(item.value("when").toString().startsWith(QStringLiteral("Excluído: ")));
        lib.setView(QStringLiteral("lixeira"));
        QCOMPARE(lib.count(), 0); // a grade do Teatro não mostra a lixeira
        // um projeto novo com o mesmo nome: restaurar não pisa nele (ganha "(2)"), e volta com o favorito
        lib.setView(QStringLiteral("todos"));
        const QString other = lib.createProject({{"nome", "Gato"}});
        QCOMPARE(other, a);
        QVERIFY(lib.restoreFromTrash(item.value("path").toString()));
        const QString restored = dir.filePath(QStringLiteral("Gato (2).flipad"));
        QVERIFY(QFileInfo::exists(restored));
        QCOMPARE(hashOf(restored), original);
        QVERIFY(QFileInfo::exists(restored + QStringLiteral(".bak"))); // a cópia de segurança voltou junto
        QVERIFY(lib.projectInfo(restored).value("favorite").toBool());
        QVERIFY(lib.trashItems().isEmpty());
        QVERIFY(!lib.restoreFromTrash(dir.filePath(QStringLiteral("Gato.flipad")))); // só restaura o que está na lixeira
        // apagar de vez leva a cópia de segurança junto; esvaziar apaga tudo
        QVERIFY(lib.removeProject(restored));
        const QString trashed = lib.trashItems().first().toMap().value("path").toString();
        QVERIFY(QFileInfo::exists(trashed + QStringLiteral(".bak")));
        QVERIFY(lib.deleteForever(trashed));
        QVERIFY(!QFileInfo::exists(trashed) && !QFileInfo::exists(trashed + QStringLiteral(".bak")));
        QVERIFY(!lib.deleteForever(a)); // um projeto fora da lixeira nunca é apagado por aqui
        QVERIFY(QFileInfo::exists(a));
        QVERIFY(lib.removeProject(a));
        QCOMPARE(lib.emptyTrash(), 1);
        QVERIFY(lib.trashItems().isEmpty());
        QVERIFY(QDir(dir.filePath(QStringLiteral(".teatro/lixeira"))).entryList(QDir::Files).isEmpty());
    }

    void searchViewsAndSortingFilterTheList()
    {
        QTemporaryDir dir;
        ProjectLibrary lib(dir.path());
        lib.createProject({{"nome", "Banana"}});
        QTest::qWait(15);
        lib.createProject({{"nome", "abacaxi"}});
        QTest::qWait(15);
        const QString c = lib.createProject({{"nome", "Caju"}});
        lib.setSortMode(QStringLiteral("nome"));
        QCOMPARE(names(lib), (QStringList{"abacaxi", "Banana", "Caju"}));
        lib.setSortMode(QStringLiteral("criacao"));
        QCOMPARE(names(lib).first(), QStringLiteral("Caju"));
        lib.setSearch(QStringLiteral("AN"));
        QCOMPARE(names(lib), QStringList{QStringLiteral("Banana")});
        lib.setSearch(QString());
        lib.setFavorite(c, true);
        lib.setView(QStringLiteral("favoritos"));
        QCOMPARE(names(lib), QStringList{QStringLiteral("Caju")});
        lib.setView(QStringLiteral("recentes"));
        QCOMPARE(lib.count(), 3);
        lib.markOpened(dir.filePath(QStringLiteral("Banana.flipad")));
        QCOMPARE(names(lib).first(), QStringLiteral("Banana")); // o último aberto vem primeiro
    }

    void thumbnailsComeFromTheRealContentAndInfoIsCached()
    {
        QTemporaryDir dir;
        {
            ProjectLibrary lib(dir.path());
            const QString p = lib.createProject({{"nome", "Vermelho"}, {"largura", 640}, {"altura", 360}, {"fundo", "preto"}, {"fps", 8},
                                                 {"quadros", 3}});
            QVERIFY(lib.waitForThumbnails(20000));
            const QString url = lib.data(lib.index(0), ProjectLibrary::ThumbnailRole).toString();
            QVERIFY(!url.isEmpty());
            const QImage thumb(QUrl(url).toLocalFile());
            QVERIFY(!thumb.isNull());
            QCOMPARE(thumb.size(), QSize(640, 360).scaled(360, 360, Qt::KeepAspectRatio)); // no máximo 360 px, na proporção
            QVERIFY(thumb.pixelColor(180, 100).lightness() < 40); // o fundo preto do projeto
            QCOMPARE(lib.data(lib.index(0), ProjectLibrary::InfoTextRole).toString(), QStringLiteral("640 × 360 · 3 quadros · 8 fps"));
            Q_UNUSED(p)
        }
        // outra instância (reinício): a informação vem do cache, sem precisar ler o projeto de novo
        ProjectLibrary again(dir.path());
        QCOMPARE(again.pendingThumbnails(), 0);
        QCOMPARE(again.data(again.index(0), ProjectLibrary::StatusRole).toString(), QStringLiteral("ok"));
        QVERIFY(!again.data(again.index(0), ProjectLibrary::ThumbnailRole).toString().isEmpty());
    }

    void readingTheLibraryNeverChangesAProjectFile()
    {
        QTemporaryDir dir;
        QString path;
        {
            ProjectLibrary lib(dir.path());
            path = lib.createProject({{"nome", "Intocado"}});
        }
        const QByteArray before = hashOf(path);
        const QDateTime mtime = QFileInfo(path).lastModified();
        for (int k = 0; k < 3; ++k) {
            ProjectLibrary lib(dir.path());
            QVERIFY(lib.waitForThumbnails(20000));
            lib.refresh();
            lib.setFavorite(path, k % 2 == 0);
            lib.markOpened(path);
        }
        QCOMPARE(hashOf(path), before);
        QCOMPARE(QFileInfo(path).lastModified(), mtime);
    }

    void damagedProjectsStayListedWithTheReasonAndLegacyOnesAppearOnce()
    {
        QTemporaryDir dir;
        { QFile f(dir.filePath(QStringLiteral("Quebrado.flipad"))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("{ isto não é um projeto"); }
        // projeto antigo (.flippad.json) e um que já foi salvo como .flipad ao lado: aparece uma vez só
        {
            ProjectLibrary seed(dir.path());
            const QString p = seed.createProject({{"nome", "Antigo"}});
            QVERIFY(QFile::copy(p, dir.filePath(QStringLiteral("Velho.flippad.json"))));
            QVERIFY(QFile::copy(p, dir.filePath(QStringLiteral("Antigo.flippad.json"))));
        }
        ProjectLibrary lib(dir.path());
        QVERIFY(lib.waitForThumbnails(20000));
        lib.setSortMode(QStringLiteral("nome"));
        QCOMPARE(names(lib), (QStringList{"Antigo", "Quebrado", "Velho"}));
        QCOMPARE(lib.data(lib.index(1), ProjectLibrary::StatusRole).toString(), QStringLiteral("danificado"));
        QVERIFY(!lib.data(lib.index(1), ProjectLibrary::ErrorRole).toString().isEmpty());
        QVERIFY(lib.data(lib.index(2), ProjectLibrary::LegacyRole).toBool());
        QVERIFY(!lib.data(lib.index(0), ProjectLibrary::LegacyRole).toBool());
        QVERIFY(QFileInfo::exists(dir.filePath(QStringLiteral("Antigo.flippad.json")))); // o antigo continua no disco
    }

    void favoritesSurviveARestartAndABrokenCatalogLosesNoProject()
    {
        QTemporaryDir dir;
        QString p;
        {
            ProjectLibrary lib(dir.path());
            p = lib.createProject({{"nome", "Estrela"}});
            lib.setFavorite(p, true);
        }
        {
            ProjectLibrary lib(dir.path());
            QVERIFY(lib.projectInfo(p).value("favorite").toBool());
        }
        { QFile f(dir.filePath(QStringLiteral(".teatro/biblioteca.json"))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("lixo"); }
        ProjectLibrary lib(dir.path());
        QCOMPARE(lib.totalCount(), 1); // o projeto continua; só os metadados recomeçam
        QVERIFY(QFileInfo::exists(dir.filePath(QStringLiteral(".teatro/biblioteca.json.danificado"))));
    }

    void ignoredFoldersAndHiddenFilesAreNotProjects()
    {
        QTemporaryDir dir;
        QDir(dir.path()).mkpath(QStringLiteral("Pincéis"));
        QDir(dir.path()).mkpath(QStringLiteral(".escondida"));
        ProjectLibrary lib(dir.path());
        lib.setIgnoredFolders({QStringLiteral("Pincéis")});
        QVERIFY(lib.folders().isEmpty());
        lib.createProject({{"nome", "Um"}});
        QFile::copy(dir.filePath(QStringLiteral("Um.flipad")), dir.filePath(QStringLiteral(".Um.flipad")));
        lib.refresh();
        QCOMPARE(lib.totalCount(), 1);
    }
};

QTEST_MAIN(TstLibrary)
#include "tst_library.moc"
