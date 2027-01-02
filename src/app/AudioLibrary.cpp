#include "app/AudioLibrary.h"

#include <algorithm>
#include <cmath>

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPromise>
#include <QSaveFile>
#include <QThreadPool>
#include <QUrl>
#include <QUuid>

#include "app/AudioController.h"
#include "app/OwnAudioDecoder.h"
#include "domain/Language.h"
#include "domain/Media.h"
#include "domain/SimdState.h"
#include "media/AudioCodec.h"
#include "media/SoundSynth.h"

namespace flippad {

namespace {

constexpr qint64 kMaxIndexBytes = 64LL * 1024 * 1024;

// idiomas: textos desta tabela
const QList<QPair<QString, QString>>& categoryList()
{
    static const QList<QPair<QString, QString>> list = {
        {QStringLiteral("sfx"), QStringLiteral("Efeitos sonoros")},
        {QStringLiteral("music"), QStringLiteral("Música")},
        {QStringLiteral("ambience"), QStringLiteral("Ambiente")},
        {QStringLiteral("foley"), QStringLiteral("Foley")},
        {QStringLiteral("voices"), QStringLiteral("Vozes")},
    };
    return list;
}
// idiomas: fim

QString localPath(const QString& pathOrUrl)
{
    const QUrl url(pathOrUrl);
    return url.isLocalFile() ? url.toLocalFile() : pathOrUrl;
}

bool backgroundFormat(const QString& format)
{
    return format == QLatin1String("mp3") || format == QLatin1String("mp2");
}

} // namespace

struct AudioLibrary::Seeder {
    std::shared_ptr<std::atomic<bool>> cancel = std::make_shared<std::atomic<bool>>(false);
    QFutureWatcher<QList<Sound>> watcher;
};

AudioLibrary::AudioLibrary(const QString& root, AudioController* audio, std::unique_ptr<AudioDecoder> platformDecoder,
                           QObject* parent, Seeding seeding)
    : QAbstractListModel(parent)
    , root_(root)
    , audio_(audio)
    , ownDecoder_(std::make_unique<OwnAudioDecoder>())
    , platformDecoder_(std::move(platformDecoder))
{
    onLanguageChange(this, &AudioLibrary::languageChanged);
    onLanguageChange(this, [this] { setStatus(QString()); }); // um aviso antigo não fica no idioma de antes
    onLanguageChange(this, [this] { refilter(); }); // os nomes dos sons de fábrica mudam, e com eles a ordem
    QDir().mkpath(root_ + QStringLiteral("/arquivos"));
    load();
    if (seeding == Seeding::Now)
        ensureBuiltins();
    else
        seedBuiltinsInBackground();
    refilter();
    if (audio_) {
        connect(audio_, &AudioController::recordingSaved, this, [this](const QByteArray& wav, const QString& name) {
            addSound(wav, name, QStringLiteral("voices"), QStringLiteral("recorded"));
        });
        connect(audio_, &AudioController::previewFinished, this, [this] {
            if (!previewing_.isEmpty()) {
                previewing_.clear();
                emit previewChanged();
            }
        });
    }
}

AudioLibrary::AudioLibrary(const QString& root, AudioController* audio, QObject* parent)
    : AudioLibrary(root, audio, createPlatformAudioDecoder(), parent)
{
}

AudioLibrary::AudioLibrary(const QString& root, AudioController* audio, Seeding seeding)
    : AudioLibrary(root, audio, createPlatformAudioDecoder(), nullptr, seeding)
{
}

AudioLibrary::~AudioLibrary()
{
    if (seeding_) { // fechando no meio da primeira síntese: para entre um som e outro e espera
        seeding_->cancel->store(true);
        seeding_->watcher.waitForFinished();
    }
    ++generation_;
    ownDecoder_->cancel();
    if (platformDecoder_)
        platformDecoder_->cancel();
}

// ------------------------------------------------------------------------------------------------ categorias
QString AudioLibrary::categoryName(const QString& key)
{
    for (const auto& [k, name] : categoryList())
        if (k == key)
            return say(name.toUtf8().constData());
    if (key == QLatin1String("favorites"))
        return say("Favoritos");
    if (key == QLatin1String("albums"))
        return say("Meus albums");
    return QString();
}

// Os sons que o FlipPad já traz têm o nome no idioma ligado; os da pessoa ficam como ela deu.
QString AudioLibrary::shownName(const Sound& s)
{
    return s.builtin.isEmpty() ? s.name : say(s.name.toUtf8().constData());
}

bool AudioLibrary::isCategory(const QString& key)
{
    return std::any_of(categoryList().cbegin(), categoryList().cend(), [&](const auto& c) { return c.first == key; });
}

QVariantList AudioLibrary::categories() const
{
    QVariantList list;
    list.append(QVariantMap{{QStringLiteral("key"), QString()}, {QStringLiteral("name"), say("Todos")}});
    for (const auto& [key, name] : categoryList())
        list.append(QVariantMap{{QStringLiteral("key"), key}, {QStringLiteral("name"), categoryName(key)}});
    list.append(QVariantMap{{QStringLiteral("key"), QStringLiteral("favorites")}, {QStringLiteral("name"), say("Favoritos")}});
    list.append(QVariantMap{{QStringLiteral("key"), QStringLiteral("albums")}, {QStringLiteral("name"), say("Meus albums")}});
    return list;
}

QVariantList AudioLibrary::albums() const
{
    QVariantList list;
    for (const Album& a : albums_) {
        const int n = int(std::count_if(sounds_.cbegin(), sounds_.cend(), [&](const Sound& s) { return s.albums.contains(a.id); }));
        list.append(QVariantMap{{QStringLiteral("id"), a.id}, {QStringLiteral("name"), a.name}, {QStringLiteral("count"), n}});
    }
    return list;
}

// ------------------------------------------------------------------------------------------------ modelo
int AudioLibrary::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : int(visible_.size());
}

QVariant AudioLibrary::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= visible_.size())
        return {};
    const Sound& s = sounds_.at(visible_.at(index.row()));
    switch (role) {
    case IdRole: return s.id;
    case NameRole: return shownName(s);
    case CategoryRole: return s.category;
    case CategoryNameRole: return categoryName(s.category);
    case FormatRole: return s.format.toUpper();
    case DurationRole: return double(s.durationUs) / 1e6;
    case PeaksRole: return s.peaks;
    case FavoriteRole: return s.favorite;
    case AlbumsRole: return s.albums;
    case BuiltinRole: return !s.builtin.isEmpty();
    case BytesRole: return s.bytes;
    case SourceRole: return s.source;
    default: return {};
    }
}

QHash<int, QByteArray> AudioLibrary::roleNames() const
{
    return {{IdRole, "soundId"},         {NameRole, "name"},       {CategoryRole, "category"},
            {CategoryNameRole, "categoryName"}, {FormatRole, "format"}, {DurationRole, "duration"},
            {PeaksRole, "peaks"},        {FavoriteRole, "favorite"}, {AlbumsRole, "albums"},
            {BuiltinRole, "builtin"},    {BytesRole, "bytes"},     {SourceRole, "source"}};
}

void AudioLibrary::setCategory(const QString& c)
{
    if (c == category_)
        return;
    category_ = c;
    refilter();
    emit filterChanged();
}

void AudioLibrary::setAlbum(const QString& id)
{
    if (id == album_)
        return;
    album_ = id;
    refilter();
    emit filterChanged();
}

void AudioLibrary::setSearch(const QString& s)
{
    if (s == search_)
        return;
    search_ = s;
    refilter();
    emit filterChanged();
}

void AudioLibrary::refilter()
{
    QList<int> rows;
    const QString needle = search_.trimmed();
    for (int i = 0; i < sounds_.size(); ++i) {
        const Sound& s = sounds_[i];
        if (category_ == QLatin1String("favorites")) {
            if (!s.favorite)
                continue;
        } else if (category_ == QLatin1String("albums")) {
            if (album_.isEmpty() ? s.albums.isEmpty() : !s.albums.contains(album_))
                continue;
        } else if (!category_.isEmpty() && s.category != category_) {
            continue;
        }
        if (!needle.isEmpty() && !shownName(s).contains(needle, Qt::CaseInsensitive)
            && !categoryName(s.category).contains(needle, Qt::CaseInsensitive))
            continue;
        rows.append(i);
    }
    std::stable_sort(rows.begin(), rows.end(), [this](int a, int b) {
        return QString::localeAwareCompare(shownName(sounds_[a]), shownName(sounds_[b])) < 0;
    });
    beginResetModel();
    visible_ = rows;
    endResetModel();
    emit countChanged();
}

void AudioLibrary::setStatus(const QString& text)
{
    if (text == status_)
        return;
    status_ = text;
    emit statusChanged();
}

AudioLibrary::Sound* AudioLibrary::find(const QString& id)
{
    for (Sound& s : sounds_)
        if (s.id == id)
            return &s;
    return nullptr;
}

const AudioLibrary::Sound* AudioLibrary::sound(const QString& id) const
{
    for (const Sound& s : sounds_)
        if (s.id == id)
            return &s;
    return nullptr;
}

QByteArray AudioLibrary::fileData(const QString& id) const
{
    const Sound* s = sound(id);
    if (!s)
        return {};
    QFile f(root_ + QLatin1Char('/') + s->file);
    if (!f.open(QIODevice::ReadOnly) || f.size() > MediaAsset::kMaxAudioBytes)
        return {};
    const QByteArray data = f.readAll();
    return mediaAssetId(data) == s->id ? data : QByteArray(); // o arquivo foi trocado por fora: não usa
}

// ------------------------------------------------------------------------------------------------ disco
void AudioLibrary::load()
{
    QFile f(root_ + QStringLiteral("/biblioteca.json"));
    if (!f.open(QIODevice::ReadOnly) || f.size() > kMaxIndexBytes)
        return;
    const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
    if (root.value(QLatin1String("format")).toString() != QLatin1String("flippad-sounds"))
        return;
    for (const QJsonValue& v : root.value(QLatin1String("albums")).toArray()) {
        const QJsonObject o = v.toObject();
        Album a{o.value(QLatin1String("id")).toString(), o.value(QLatin1String("name")).toString().left(80)};
        if (!a.id.isEmpty() && !a.name.isEmpty() && albums_.size() < kMaxAlbums)
            albums_.append(a);
    }
    for (const QJsonValue& v : root.value(QLatin1String("removedBuiltins")).toArray())
        removedBuiltins_.append(v.toString());
    for (const QJsonValue& v : root.value(QLatin1String("sounds")).toArray()) {
        const QJsonObject o = v.toObject();
        Sound s;
        s.id = o.value(QLatin1String("id")).toString();
        s.file = o.value(QLatin1String("file")).toString();
        s.name = o.value(QLatin1String("name")).toString().left(MediaAsset::kMaxNameLength);
        s.category = o.value(QLatin1String("category")).toString();
        s.format = o.value(QLatin1String("format")).toString();
        s.durationUs = o.value(QLatin1String("durationUs")).toInteger();
        s.peaks = QByteArray::fromBase64(o.value(QLatin1String("peaks")).toString().toLatin1());
        s.favorite = o.value(QLatin1String("favorite")).toBool();
        for (const QJsonValue& a : o.value(QLatin1String("albums")).toArray())
            if (std::any_of(albums_.cbegin(), albums_.cend(), [&](const Album& al) { return al.id == a.toString(); }))
                s.albums.append(a.toString());
        s.builtin = o.value(QLatin1String("builtin")).toString();
        s.source = o.value(QLatin1String("source")).toString();
        s.added = o.value(QLatin1String("added")).toString();
        // só entradas coerentes, cujo arquivo existe dentro da pasta (nada de "../" no caminho)
        const QFileInfo fi(root_ + QLatin1Char('/') + s.file);
        if (!s.id.startsWith(QLatin1String("sha1-")) || s.name.isEmpty() || !isCategory(s.category) || s.durationUs <= 0
            || s.file.contains(QLatin1String("..")) || !fi.exists() || find(s.id) || sounds_.size() >= kMaxSounds)
            continue;
        s.bytes = fi.size();
        sounds_.append(s);
    }
}

bool AudioLibrary::save()
{
    QJsonArray sounds;
    for (const Sound& s : sounds_) {
        QJsonObject o{{QStringLiteral("id"), s.id},         {QStringLiteral("file"), s.file},
                      {QStringLiteral("name"), s.name},     {QStringLiteral("category"), s.category},
                      {QStringLiteral("format"), s.format}, {QStringLiteral("durationUs"), s.durationUs},
                      {QStringLiteral("peaks"), QString::fromLatin1(s.peaks.toBase64())},
                      {QStringLiteral("favorite"), s.favorite}, {QStringLiteral("albums"), QJsonArray::fromStringList(s.albums)},
                      {QStringLiteral("source"), s.source}, {QStringLiteral("added"), s.added}};
        if (!s.builtin.isEmpty())
            o[QStringLiteral("builtin")] = s.builtin;
        sounds.append(o);
    }
    QJsonArray albums;
    for (const Album& a : albums_)
        albums.append(QJsonObject{{QStringLiteral("id"), a.id}, {QStringLiteral("name"), a.name}});
    const QJsonObject root{{QStringLiteral("format"), QStringLiteral("flippad-sounds")},
                           {QStringLiteral("version"), 1},
                           {QStringLiteral("sounds"), sounds},
                           {QStringLiteral("albums"), albums},
                           {QStringLiteral("removedBuiltins"), QJsonArray::fromStringList(removedBuiltins_)}};
    QSaveFile f(root_ + QStringLiteral("/biblioteca.json"));
    if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(root).toJson(QJsonDocument::Indented)) < 0 || !f.commit()) {
        setStatus(tr("A biblioteca de sons não pôde ser gravada em \"%1\".").arg(root_));
        return false;
    }
    return true;
}

bool AudioLibrary::store(const QByteArray& data, const QString& format, Sound* out) { return storeFile(root_, data, format, out); }

bool AudioLibrary::storeFile(const QString& root, const QByteArray& data, const QString& format, Sound* out)
{
    out->id = mediaAssetId(data);
    out->file = QStringLiteral("arquivos/%1.%2").arg(out->id, format);
    out->format = format;
    out->bytes = data.size();
    const QString path = root + QLatin1Char('/') + out->file;
    if (QFileInfo::exists(path) && QFileInfo(path).size() == data.size())
        return true; // o mesmo conteúdo já está no disco
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit();
}

QStringList AudioLibrary::missingBuiltinKeys() const
{
    QStringList keys;
    for (const QString& key : media::builtinSoundKeys()) {
        if (removedBuiltins_.contains(key)
            || std::any_of(sounds_.cbegin(), sounds_.cend(), [&](const Sound& s) { return s.builtin == key; }))
            continue;
        keys << key;
    }
    return keys;
}

// Só funções puras e arquivos com o nome do próprio conteúdo: pode rodar fora da linha principal.
QList<AudioLibrary::Sound> AudioLibrary::makeBuiltins(const QString& root, const QStringList& keys, const std::atomic<bool>* cancel)
{
    QList<Sound> made;
    for (const QString& key : keys) {
        if (cancel && cancel->load())
            break;
        resetSimdState(); // depois de QString/arquivos: a síntese em SSE sem a penalidade do AVX "sujo" (SimdState.h)
        const media::BuiltinSound b = media::synthesizeBuiltin(key);
        if (b.pcm.isEmpty())
            continue;
        Sound s;
        if (!storeFile(root, media::encodeWav(b.pcm), QStringLiteral("wav"), &s))
            continue;
        s.name = b.name;
        s.category = b.category;
        s.durationUs = b.pcm.durationUs();
        s.peaks = media::computePeaks(b.pcm, MediaAsset::kPeakIntervalUs);
        s.builtin = key;
        s.source = QStringLiteral("builtin");
        s.added = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        made.append(s);
    }
    return made;
}

bool AudioLibrary::mergeBuiltins(const QList<Sound>& made)
{
    bool changed = false;
    for (const Sound& s : made) {
        // enquanto a síntese rodava, o usuário pode ter removido um inicial ou importado o mesmo arquivo
        if (removedBuiltins_.contains(s.builtin) || find(s.id) || sounds_.size() >= kMaxSounds
            || std::any_of(sounds_.cbegin(), sounds_.cend(), [&](const Sound& o) { return o.builtin == s.builtin; }))
            continue;
        sounds_.append(s);
        changed = true;
    }
    return changed;
}

void AudioLibrary::ensureBuiltins()
{
    if (mergeBuiltins(makeBuiltins(root_, missingBuiltinKeys(), nullptr)))
        save();
}

void AudioLibrary::seedBuiltinsInBackground()
{
    const QStringList keys = missingBuiltinKeys();
    if (keys.isEmpty() || seeding_)
        return;
    seeding_ = std::make_unique<Seeder>();
    auto promise = std::make_shared<QPromise<QList<Sound>>>();
    seeding_->watcher.setFuture(promise->future());
    connect(&seeding_->watcher, &QFutureWatcherBase::finished, this, [this] {
        const QList<Sound> made = seeding_->watcher.future().resultCount() > 0 ? seeding_->watcher.result() : QList<Sound>();
        seeding_.reset();
        if (mergeBuiltins(made))
            save();
        refilter();
        emit countChanged();
    });
    promise->start();
    QThreadPool::globalInstance()->start([promise, root = root_, keys, cancel = seeding_->cancel] {
        promise->addResult(makeBuiltins(root, keys, cancel.get()));
        promise->finish();
    });
}

bool AudioLibrary::waitBuiltins(int timeoutMs)
{
    QElapsedTimer t;
    t.start();
    while (seeding_ && t.elapsed() < timeoutMs)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return !seeding_;
}

int AudioLibrary::restoreBuiltins()
{
    const qsizetype before = sounds_.size();
    removedBuiltins_.clear();
    ensureBuiltins();
    save();
    refilter();
    return int(sounds_.size() - before);
}

// ------------------------------------------------------------------------------------------------ importar
AudioDecoder* AudioLibrary::decoderFor(bool background) const
{
    if (background)
        return ownDecoder_.get();
    return platformDecoder_ && platformDecoder_->available() ? platformDecoder_.get() : nullptr;
}

int AudioLibrary::importFiles(const QVariantList& urls, const QString& category)
{
    const QString cat = isCategory(category) ? category : QStringLiteral("sfx");
    int queued = 0;
    QStringList refused;
    for (const QVariant& u : urls) {
        const QString path = localPath(u.toString());
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly) || f.size() <= 0 || f.size() > MediaAsset::kMaxAudioBytes) {
            refused << QFileInfo(path).fileName();
            continue;
        }
        const QByteArray data = f.readAll();
        if (addSound(data, QFileInfo(path).completeBaseName(), cat, QStringLiteral("imported")))
            ++queued;
        else
            refused << QFileInfo(path).fileName();
    }
    if (!refused.isEmpty())
        setStatus(tr("Não foram importados: %1. %2").arg(refused.join(QStringLiteral(", ")), status_));
    return queued;
}

bool AudioLibrary::addSound(const QByteArray& data, const QString& name, const QString& category, const QString& source)
{
    if (sounds_.size() >= kMaxSounds) {
        setStatus(tr("A biblioteca chegou ao limite de %1 sons.").arg(kMaxSounds));
        return false;
    }
    const media::AudioFormatInfo info = media::identifyAudioData(data);
    if (info.format.isEmpty()) {
        setStatus(info.error.isEmpty() ? tr("\"%1\" não é um arquivo de áudio suportado.").arg(name) : info.error);
        return false;
    }
    if (Sound* existing = find(mediaAssetId(data))) { // o mesmo arquivo: não duplica
        setStatus(tr("\"%1\" já está na biblioteca (como \"%2\").").arg(name, existing->name));
        return true;
    }
    Job job;
    job.data = data;
    job.name = name.left(MediaAsset::kMaxNameLength);
    job.category = isCategory(category) ? category : QStringLiteral("sfx");
    job.source = source;
    job.format = info.format;
    job.background = info.ownDecoder && backgroundFormat(info.format);
    if (info.ownDecoder && !job.background) { // WAV, AIFF, CAF: na hora
        QString error;
        finishJob(job, media::decodeOwn(info.format, data, MediaAsset::kMaxDurationUs, &error), error);
        return find(mediaAssetId(data)) != nullptr;
    }
    if (!decoderFor(job.background)) {
        setStatus(tr("%1 não pode ser lido neste aparelho.").arg(info.label));
        return false;
    }
    jobs_.append(job);
    emit busyChanged();
    pump();
    return true;
}

void AudioLibrary::pump()
{
    if (busy_ || jobs_.isEmpty())
        return;
    const Job job = jobs_.takeFirst();
    AudioDecoder* decoder = decoderFor(job.background);
    if (!decoder) {
        finishJob(job, std::nullopt, tr("sem decodificador"));
        pump();
        return;
    }
    busy_ = true;
    emit busyChanged();
    const quint64 generation = ++generation_;
    decoder->decode(job.data, job.format, MediaAsset::kMaxDurationUs,
                    [this, generation, job](std::optional<media::PcmAudio> pcm, QString error) {
                        if (generation != generation_)
                            return;
                        busy_ = false;
                        finishJob(job, std::move(pcm), error);
                        emit busyChanged();
                        pump();
                    });
}

void AudioLibrary::finishJob(const Job& job, std::optional<media::PcmAudio> pcm, const QString& error)
{
    if (!pcm || pcm->isEmpty()) {
        setStatus(tr("\"%1\" não pôde ser lido: %2").arg(job.name, error));
        if (job.forPreview && previewing_ == job.previewId) {
            previewing_.clear();
            emit previewChanged();
        }
        return;
    }
    if (job.forPreview) {
        if (previewing_ == job.previewId && audio_
            && !audio_->previewSound(std::make_shared<const media::PcmAudio>(std::move(*pcm)))) {
            previewing_.clear();
            emit previewChanged();
            setStatus(tr("Este aparelho não toca o áudio."));
        }
        return;
    }
    Sound s;
    if (!store(job.data, job.format, &s)) {
        setStatus(tr("\"%1\" não pôde ser guardado na biblioteca.").arg(job.name));
        return;
    }
    if (find(s.id))
        return;
    s.name = job.name.isEmpty() ? tr("Som") : job.name;
    s.category = job.category;
    s.durationUs = pcm->durationUs();
    s.peaks = media::computePeaks(*pcm, MediaAsset::kPeakIntervalUs);
    s.source = job.source;
    s.added = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
    sounds_.append(s);
    save();
    refilter();
    emit albumsChanged();
    setStatus(tr("\"%1\" entrou em %2.").arg(s.name, categoryName(s.category)));
}

bool AudioLibrary::waitIdle(int timeoutMs)
{
    QElapsedTimer t;
    t.start();
    while (busy() && t.elapsed() < timeoutMs)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    return !busy();
}

// ------------------------------------------------------------------------------------------------ usar
bool AudioLibrary::addToTimeline(const QString& id)
{
    const Sound* s = sound(id);
    if (!s || !audio_)
        return false;
    const QByteArray data = fileData(id);
    if (data.isEmpty()) {
        setStatus(tr("O arquivo de \"%1\" sumiu ou foi alterado fora do FlipPad.").arg(shownName(*s)));
        return false;
    }
    return audio_->importAudioData(data, shownName(*s));
}

void AudioLibrary::preview(const QString& id)
{
    if (!previewing_.isEmpty() && previewing_ == id) {
        stopPreview();
        return;
    }
    stopPreview();
    const Sound* s = sound(id);
    if (!s || !audio_)
        return;
    if (!audio_->canPlay()) {
        setStatus(tr("Este aparelho não toca o áudio (%1).").arg(audio_->playbackNote()));
        return;
    }
    const QByteArray data = fileData(id);
    if (data.isEmpty())
        return;
    previewing_ = id;
    emit previewChanged();
    // já decodificado no projeto aberto: usa a mesma decodificação
    if (auto pcm = audio_->pcmFor(id)) {
        if (!audio_->previewSound(pcm)) {
            previewing_.clear();
            emit previewChanged();
        }
        return;
    }
    const media::AudioFormatInfo info = media::identifyAudioData(data);
    Job job;
    job.data = data;
    job.name = shownName(*s);
    job.format = info.format;
    job.background = info.ownDecoder && backgroundFormat(info.format);
    job.forPreview = true;
    job.previewId = id;
    if (info.ownDecoder && !job.background) {
        QString error;
        finishJob(job, media::decodeOwn(info.format, data, MediaAsset::kMaxDurationUs, &error), error);
        return;
    }
    jobs_.prepend(job); // a amostra passa na frente
    emit busyChanged();
    pump();
}

void AudioLibrary::stopPreview()
{
    if (previewing_.isEmpty())
        return;
    previewing_.clear();
    jobs_.erase(std::remove_if(jobs_.begin(), jobs_.end(), [](const Job& j) { return j.forPreview; }), jobs_.end());
    if (audio_)
        audio_->stopPreview();
    emit previewChanged();
}

// ------------------------------------------------------------------------------------------------ organizar
bool AudioLibrary::setFavorite(const QString& id, bool favorite)
{
    Sound* s = find(id);
    if (!s || s->favorite == favorite)
        return s != nullptr;
    s->favorite = favorite;
    save();
    refilter();
    return true;
}

bool AudioLibrary::rename(const QString& id, const QString& name)
{
    Sound* s = find(id);
    const QString clean = name.trimmed().left(MediaAsset::kMaxNameLength);
    if (!s || clean.isEmpty())
        return false;
    s->name = clean;
    save();
    refilter();
    return true;
}

bool AudioLibrary::setSoundCategory(const QString& id, const QString& category)
{
    Sound* s = find(id);
    if (!s || !isCategory(category))
        return false;
    s->category = category;
    save();
    refilter();
    return true;
}

bool AudioLibrary::remove(const QString& id)
{
    const auto it = std::find_if(sounds_.begin(), sounds_.end(), [&](const Sound& s) { return s.id == id; });
    if (it == sounds_.end())
        return false;
    if (previewing_ == id)
        stopPreview();
    if (!it->builtin.isEmpty() && !removedBuiltins_.contains(it->builtin))
        removedBuiltins_.append(it->builtin); // não volta sozinho na próxima abertura
    QFile::remove(root_ + QLatin1Char('/') + it->file);
    sounds_.erase(it);
    save();
    refilter();
    emit albumsChanged();
    return true;
}

QString AudioLibrary::createAlbum(const QString& name)
{
    const QString clean = name.trimmed().left(80);
    if (clean.isEmpty() || albums_.size() >= kMaxAlbums)
        return QString();
    Album a{QStringLiteral("album-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8), clean};
    albums_.append(a);
    save();
    emit albumsChanged();
    return a.id;
}

bool AudioLibrary::renameAlbum(const QString& id, const QString& name)
{
    const QString clean = name.trimmed().left(80);
    for (Album& a : albums_) {
        if (a.id == id && !clean.isEmpty()) {
            a.name = clean;
            save();
            emit albumsChanged();
            return true;
        }
    }
    return false;
}

bool AudioLibrary::deleteAlbum(const QString& id)
{
    const auto it = std::find_if(albums_.begin(), albums_.end(), [&](const Album& a) { return a.id == id; });
    if (it == albums_.end())
        return false;
    albums_.erase(it);
    for (Sound& s : sounds_)
        s.albums.removeAll(id);
    if (album_ == id)
        album_.clear();
    save();
    refilter();
    emit albumsChanged();
    return true;
}

bool AudioLibrary::addToAlbum(const QString& soundId, const QString& albumId)
{
    Sound* s = find(soundId);
    if (!s || std::none_of(albums_.cbegin(), albums_.cend(), [&](const Album& a) { return a.id == albumId; }))
        return false;
    if (!s->albums.contains(albumId))
        s->albums.append(albumId);
    save();
    refilter();
    emit albumsChanged();
    return true;
}

bool AudioLibrary::removeFromAlbum(const QString& soundId, const QString& albumId)
{
    Sound* s = find(soundId);
    if (!s || !s->albums.removeAll(albumId))
        return false;
    save();
    refilter();
    emit albumsChanged();
    return true;
}

QVariantMap AudioLibrary::info(const QString& id) const
{
    const Sound* s = sound(id);
    if (!s)
        return {};
    QStringList albumNames;
    for (const Album& a : albums_)
        if (s->albums.contains(a.id))
            albumNames << a.name;
    return {{QStringLiteral("id"), s->id},
            {QStringLiteral("name"), shownName(*s)},
            {QStringLiteral("category"), s->category},
            {QStringLiteral("categoryName"), categoryName(s->category)},
            {QStringLiteral("format"), s->format.toUpper()},
            {QStringLiteral("duration"), double(s->durationUs) / 1e6},
            {QStringLiteral("bytes"), s->bytes},
            {QStringLiteral("favorite"), s->favorite},
            {QStringLiteral("albums"), albumNames},
            {QStringLiteral("source"), s->source},
            {QStringLiteral("added"), s->added},
            {QStringLiteral("license"), s->builtin.isEmpty() ? tr("do usuário") : tr("criado pelo FlipPad (domínio público)")}};
}

} // namespace flippad
