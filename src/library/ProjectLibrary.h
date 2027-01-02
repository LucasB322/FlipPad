#pragma once
#include <QAbstractListModel>
#include <QDateTime>
#include <QHash>
#include <QStringList>
#include <QThreadPool>
#include <QVariantList>
#include <QVector>

namespace flippad {

// O TEATRO (V.3): a biblioteca de projetos, lida do armazenamento real (a pasta de projetos do FlipPad).
//
// - Os projetos são os próprios arquivos (.flipad e os antigos .flippad.json), na pasta de projetos e em subpastas de um
//   nível (as PASTAS do Teatro são pastas de verdade, visíveis no gerenciador de arquivos).
// - Metadados que o arquivo não guarda (favorito, data de criação, última abertura) ficam em
//   <pasta>/.teatro/biblioteca.json; resolução, quadros e FPS são lidos do projeto e guardados ali em cache, junto
//   com a "assinatura" do arquivo (tamanho + data). Mudou o arquivo, a informação e a miniatura são refeitas.
// - Miniaturas: o quadro em que o projeto foi salvo, renderizado do conteúdo real FORA da tela (OfflineRenderer), numa
//   thread de fundo (uma por vez, para não estourar a memória com projetos grandes), em .teatro/miniaturas/.
// - Excluir nunca apaga: o arquivo (e a cópia .bak) vai para .teatro/lixeira/, e dá para desfazer.
// - Nada aqui reescreve, migra ou recria um projeto: renomear/mover/duplicar só mexem no arquivo como um todo.
// - Projeto danificado: continua na lista, marcado, com o motivo; abrir tenta a cópia de segurança (o editor faz isso).
class ProjectLibrary : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString view READ view WRITE setView NOTIFY filterChanged)       // "todos", "recentes", "favoritos", "pasta", "lixeira"
    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY filterChanged) // a pasta aberta (view == "pasta")
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY filterChanged)
    Q_PROPERTY(QString sortMode READ sortMode WRITE setSortMode NOTIFY filterChanged) // "edicao", "criacao", "nome"
    Q_PROPERTY(QStringList folders READ folders NOTIFY foldersChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)              // projetos mostrados (com o filtro)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY projectsChanged) // todos os projetos
    Q_PROPERTY(int pendingThumbnails READ pendingThumbnails NOTIFY progressChanged)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)    // aviso curto (ex.: "Projeto enviado para a lixeira")
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY messageChanged)       // desfazer a última exclusão
    Q_PROPERTY(QString lastError READ lastError NOTIFY errorChanged)
    Q_PROPERTY(QString rootPath READ root CONSTANT)
    // Mega Update, Parte 3: a lixeira do Teatro (o que foi excluído, mais recente primeiro): restaurar ou apagar de vez
    Q_PROPERTY(QVariantList trashItems READ trashItems NOTIFY trashChanged)
    Q_PROPERTY(QVariantList formats READ formats NOTIFY languageChanged)
    Q_PROPERTY(QVariantList backgrounds READ backgrounds NOTIFY languageChanged)
    Q_PROPERTY(QVariantList fpsOptions READ fpsOptions CONSTANT)
public:
    enum Role {
        NameRole = Qt::UserRole + 1, PathRole, FolderRole, FavoriteRole, ModifiedRole, ModifiedTextRole, CreatedRole,
        WidthRole, HeightRole, FramesRole, FpsRole, InfoTextRole, ThumbnailRole, StatusRole, ErrorRole, LegacyRole, AspectRole
    };
    explicit ProjectLibrary(const QString& root, QObject* parent = nullptr);
    ~ProjectLibrary() override;

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString view() const { return view_; }
    void setView(const QString& view);
    QString folder() const { return folder_; }
    void setFolder(const QString& folder);
    QString search() const { return search_; }
    void setSearch(const QString& search);
    QString sortMode() const { return sortMode_; }
    void setSortMode(const QString& mode);
    QStringList folders() const { return folders_; }
    int count() const { return int(visible_.size()); }
    int totalCount() const { return int(all_.size()); }
    int pendingThumbnails() const { return pending_; }
    QString message() const { return message_; }
    bool canUndo() const { return !trash_.isEmpty() && !message_.isEmpty() && message_ == removedMessage_; }
    QString lastError() const { return lastError_; }
    QString root() const { return root_; }
    QVariantList formats() const;
    QVariantList backgrounds() const;
    QVariantList fpsOptions() const;

    // Relê a pasta (rápido: só lista arquivos); miniaturas e informações desatualizadas são refeitas em segundo plano.
    Q_INVOKABLE void refresh();
    // Cria o projeto no disco e devolve o caminho ("" = erro em lastError). spec: nome, formato, largura, altura, fps,
    // quadros, fundo, pasta.
    Q_INVOKABLE QString createProject(const QVariantMap& spec);
    Q_INVOKABLE bool renameProject(const QString& path, const QString& newName);
    Q_INVOKABLE QString duplicateProject(const QString& path);
    Q_INVOKABLE bool removeProject(const QString& path); // vai para a lixeira do Teatro (desfazer com undoRemove)
    Q_INVOKABLE bool undoRemove();
    QVariantList trashItems() const;
    Q_INVOKABLE bool restoreFromTrash(const QString& trashedPath); // volta para o Teatro (sem pasta), com um nome livre
    Q_INVOKABLE bool deleteForever(const QString& trashedPath);    // apaga o arquivo de vez (a interface confirma antes)
    Q_INVOKABLE int emptyTrash();                                   // apaga tudo o que está na lixeira (confirmado antes)
    Q_INVOKABLE void setFavorite(const QString& path, bool favorite);
    Q_INVOKABLE bool moveToFolder(const QString& path, const QString& folder); // "" = raiz
    Q_INVOKABLE bool createFolder(const QString& name);
    Q_INVOKABLE bool removeFolder(const QString& name); // só se estiver vazia
    Q_INVOKABLE void markOpened(const QString& path);  // "recentes"
    Q_INVOKABLE QString suggestedName() const;          // "Projeto N" que ainda não existe
    Q_INVOKABLE QVariantMap projectInfo(const QString& path) const;
    Q_INVOKABLE void clearMessage();
    Q_INVOKABLE void clearError();

    bool waitForThumbnails(int msecs); // testes: espera a fila de miniaturas esvaziar
    // Pastas que existem na pasta de projetos mas não são pastas do Teatro (ex.: "Pincéis", onde ficam os .flipbrush).
    void setIgnoredFolders(const QStringList& names);
    static QString sanitizeName(const QString& name); // sem / \ : * ? " < > | e sem espaços nas pontas

signals:
    void languageChanged(); // os textos das propriedades foram traduzidos de novo
    void filterChanged();
    void foldersChanged();
    void countChanged();
    void projectsChanged();
    void progressChanged();
    void messageChanged();
    void errorChanged();
    void thumbnailReady(const QString& path);
    void trashChanged();

private:
    struct Entry {
        QString path;      // absoluto
        QString rel;       // relativo à raiz (chave dos metadados)
        QString name;
        QString folder;    // "" = raiz
        bool legacy = false;
        QDateTime modified;
        qint64 size = 0;
        QString signature;
        bool favorite = false;
        QDateTime created;
        QDateTime opened;
        int width = 0, height = 0, frames = 0, fps = 0;
        QString thumb;     // arquivo PNG da miniatura ("" = ainda não)
        QString status;    // "ok", "lendo", "danificado"
        QString error;
    };
    struct Meta {
        bool favorite = false;
        QDateTime created;
        QDateTime opened;
        QString signature;
        int width = 0, height = 0, frames = 0, fps = 0;
        QString thumb;
        QString error;
    };
    struct Trashed { QString original; QString trashed; Meta meta; };

    void loadCatalog();
    void saveCatalog();
    void rebuildVisible();
    void scheduleThumbnail(const Entry& e);
    void onThumbnailDone(const QString& rel, const QString& signature, int w, int h, int frames, int fps, const QString& thumb,
                         const QString& error);
    QString thumbDir() const;
    QString trashDir() const;
    QString relOf(const QString& path) const;
    int indexOfPath(const QString& path) const;
    bool moveFile(const QString& from, const QString& to); // + a cópia .bak junto
    void setMessage(const QString& m);
    void setError(const QString& e);
    QString targetPath(const QString& dir, const QString& name, bool legacy) const;

    QString root_;
    QVector<Entry> all_;
    QVector<int> visible_;
    QHash<QString, Meta> meta_; // por caminho relativo
    QStringList folders_;
    QStringList ignored_;
    QString view_ = QStringLiteral("todos");
    QString folder_;
    QString search_;
    QString sortMode_ = QStringLiteral("edicao");
    QString message_;
    QString removedMessage_; // o aviso da última exclusão: enquanto ele está à mostra, dá para desfazer
    QString lastError_;
    QVector<Trashed> trash_;
    QThreadPool pool_;
    int pending_ = 0;
    QHash<QString, QString> scheduled_; // rel -> assinatura já pedida
};

} // namespace flippad
