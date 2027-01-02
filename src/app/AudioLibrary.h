#pragma once
#include <atomic>
#include <memory>

#include <QAbstractListModel>
#include <QHash>
#include <QList>
#include <QStringList>
#include <QVariant>

#include "app/AudioBackend.h"

namespace flippad {

class AudioController;

// Biblioteca de sons do FlipPad (Albums), FORA dos projetos: os sons ficam na pasta de dados do aplicativo e servem a
// todos os projetos. Cada arquivo é guardado uma vez (o nome no disco é o SHA-1 do conteúdo: importar o mesmo arquivo de
// novo não duplica nada). Ao usar um som num projeto, os bytes vão para dentro do projeto (o projeto abre em outro
// aparelho, sem a biblioteca).
//
// Categorias: Efeitos sonoros, Música, Ambiente, Foley e Vozes; mais Favoritos e os albums do usuário. Os sons iniciais
// são sintetizados pelo próprio FlipPad na primeira vez (media::SoundSynth: sem licença de terceiros). Gravações do
// microfone entram em Vozes.
//
// Pasta:  <raiz>/biblioteca.json   índice (gravado de forma atômica)
//         <raiz>/arquivos/<sha1>.<formato>
class AudioLibrary : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString category READ category WRITE setCategory NOTIFY filterChanged)
    Q_PROPERTY(QString album READ album WRITE setAlbum NOTIFY filterChanged)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY filterChanged)
    Q_PROPERTY(QVariantList categories READ categories NOTIFY languageChanged)
    Q_PROPERTY(QVariantList albums READ albums NOTIFY albumsChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(int total READ total NOTIFY countChanged)
    Q_PROPERTY(int missingBuiltins READ missingBuiltins NOTIFY countChanged) // sons iniciais removidos (dá para restaurar)
    Q_PROPERTY(bool preparingBuiltins READ preparingBuiltins NOTIFY countChanged) // 1ª vez: sintetizando os iniciais
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString previewing READ previewing NOTIFY previewChanged)
    Q_PROPERTY(QString rootPath READ rootPath CONSTANT)
public:
    enum Role { IdRole = Qt::UserRole + 1, NameRole, CategoryRole, CategoryNameRole, FormatRole, DurationRole, PeaksRole,
                FavoriteRole, AlbumsRole, BuiltinRole, BytesRole, SourceRole };
    struct Sound {
        QString id;       // sha1-<hex> do arquivo
        QString file;     // relativo à raiz
        QString name;
        QString category; // sfx, music, ambience, foley, voices
        QString format;
        qint64 durationUs = 0;
        QByteArray peaks;
        bool favorite = false;
        QStringList albums;
        QString builtin;  // chave do som inicial ("" = do usuário)
        QString source;   // builtin, imported, recorded
        qint64 bytes = 0;
        QString added;    // ISO 8601
    };
    struct Album {
        QString id;
        QString name;
    };
    static constexpr int kMaxSounds = 5000;
    static constexpr int kMaxAlbums = 200;

    // Os sons iniciais que faltam: sintetizados NA HORA (testes, ferramentas) ou numa linha separada (o aplicativo: na
    // primeira vez a síntese levava segundos ANTES de a janela aparecer; correção do Android, dez/2026). Em segundo plano,
    // os sons entram na lista quando ficam prontos (preparingBuiltins diz quando ainda faltam).
    enum class Seeding { Now, InBackground };

    AudioLibrary(const QString& root, AudioController* audio, std::unique_ptr<AudioDecoder> platformDecoder,
                 QObject* parent = nullptr, Seeding seeding = Seeding::Now);
    explicit AudioLibrary(const QString& root, AudioController* audio = nullptr, QObject* parent = nullptr);
    AudioLibrary(const QString& root, AudioController* audio, Seeding seeding);
    ~AudioLibrary() override;

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString category() const { return category_; }
    void setCategory(const QString& c);
    QString album() const { return album_; }
    void setAlbum(const QString& id);
    QString search() const { return search_; }
    void setSearch(const QString& s);
    QVariantList categories() const;
    QVariantList albums() const;
    int count() const { return int(visible_.size()); }
    int total() const { return int(sounds_.size()); }
    int missingBuiltins() const { return int(removedBuiltins_.size()); }
    bool preparingBuiltins() const { return seeding_ != nullptr; }
    bool waitBuiltins(int timeoutMs = 30000); // testes: espera a síntese em segundo plano terminar
    bool busy() const { return busy_ || !jobs_.isEmpty(); }
    QString status() const { return status_; }
    QString previewing() const { return previewing_; }
    QString rootPath() const { return root_; }

    // Importa arquivos de áudio para a categoria (decodifica cada um para saber a duração e desenhar a forma de onda).
    Q_INVOKABLE int importFiles(const QVariantList& urls, const QString& category);
    Q_INVOKABLE bool addToTimeline(const QString& id);   // na agulha, na faixa atual do projeto aberto
    Q_INVOKABLE void preview(const QString& id);         // tocar/parar a amostra
    Q_INVOKABLE void stopPreview();
    Q_INVOKABLE bool setFavorite(const QString& id, bool favorite);
    Q_INVOKABLE bool rename(const QString& id, const QString& name);
    Q_INVOKABLE bool setSoundCategory(const QString& id, const QString& category);
    Q_INVOKABLE bool remove(const QString& id);
    Q_INVOKABLE QString createAlbum(const QString& name); // "" = recusado
    Q_INVOKABLE bool renameAlbum(const QString& id, const QString& name);
    Q_INVOKABLE bool deleteAlbum(const QString& id);      // os sons continuam na biblioteca
    Q_INVOKABLE bool addToAlbum(const QString& soundId, const QString& albumId);
    Q_INVOKABLE bool removeFromAlbum(const QString& soundId, const QString& albumId);
    Q_INVOKABLE QVariantMap info(const QString& id) const;
    Q_INVOKABLE int restoreBuiltins();                    // gera de novo os sons iniciais que foram removidos
    Q_INVOKABLE void clearStatus() { setStatus(QString()); }

    // Acrescenta bytes já lidos (gravações). `source`: imported ou recorded.
    bool addSound(const QByteArray& data, const QString& name, const QString& category, const QString& source);
    const Sound* sound(const QString& id) const;
    QByteArray fileData(const QString& id) const;
    bool waitIdle(int timeoutMs = 20000);
    static QString categoryName(const QString& key);
    static bool isCategory(const QString& key);
    static QString shownName(const Sound& sound);

signals:
    void languageChanged();
    void filterChanged();
    void albumsChanged();
    void countChanged();
    void busyChanged();
    void statusChanged();
    void previewChanged();

private:
    struct Job {
        QByteArray data;
        QString name;
        QString category;
        QString source;
        QString format;
        bool background = false;
        bool forPreview = false;
        QString previewId;
    };
    void load();
    bool save();
    void ensureBuiltins();
    void seedBuiltinsInBackground();
    QStringList missingBuiltinKeys() const;
    bool mergeBuiltins(const QList<Sound>& made); // true se algo entrou
    static QList<Sound> makeBuiltins(const QString& root, const QStringList& keys, const std::atomic<bool>* cancel);
    static bool storeFile(const QString& root, const QByteArray& data, const QString& format, Sound* out);
    void refilter();
    void setStatus(const QString& text);
    bool store(const QByteArray& data, const QString& format, Sound* out);
    void pump();
    void finishJob(const Job& job, std::optional<media::PcmAudio> pcm, const QString& error);
    AudioDecoder* decoderFor(bool background) const;
    Sound* find(const QString& id);

    QString root_;
    AudioController* audio_;
    std::unique_ptr<AudioDecoder> ownDecoder_;
    std::unique_ptr<AudioDecoder> platformDecoder_;
    QList<Sound> sounds_;
    QList<Album> albums_;
    QStringList removedBuiltins_;
    QList<int> visible_; // índices em sounds_ que passam no filtro
    QString category_;
    QString album_;
    QString search_;
    QString status_;
    QString previewing_;
    QList<Job> jobs_;
    bool busy_ = false;
    quint64 generation_ = 0;
    struct Seeder;
    std::unique_ptr<Seeder> seeding_; // síntese dos sons iniciais em andamento (segundo plano)
};

} // namespace flippad
