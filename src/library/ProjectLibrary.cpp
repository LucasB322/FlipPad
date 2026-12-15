#include "library/ProjectLibrary.h"

#include <QCollator>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSaveFile>
#include <QSet>
#include <QThread>
#include <QUrl>

#include <algorithm>

#include "export/FrameExporter.h"
#include "library/NewProject.h"
#include "persistence/ProjectFiles.h"
#include "persistence/ProjectSerializer.h"

namespace flippad {

namespace {

constexpr int kRecentLimit = 12;
constexpr int kThumbSide = 360;

QString signatureOf(const QFileInfo& fi)
{
    return QStringLiteral("%1-%2").arg(fi.size()).arg(fi.lastModified().toMSecsSinceEpoch());
}

bool isProjectFile(const QString& fileName)
{
    return fileName.endsWith(QLatin1String(projectfiles::kSuffix)) || fileName.endsWith(QLatin1String(projectfiles::kLegacySuffix));
}

QString dateText(const QDateTime& when)
{
    if (!when.isValid())
        return {};
    const QLocale br(QLocale::Portuguese, QLocale::Brazil);
    const QDate today = QDate::currentDate();
    const QDateTime local = when.toLocalTime();
    if (local.date() == today)
        return QStringLiteral("Hoje, ") + br.toString(local.time(), QStringLiteral("HH:mm"));
    if (local.date() == today.addDays(-1))
        return QStringLiteral("Ontem, ") + br.toString(local.time(), QStringLiteral("HH:mm"));
    return br.toString(local.date(), QStringLiteral("d 'de' MMM 'de' yyyy"));
}

QString thumbKey(const QString& rel)
{
    return QString::fromLatin1(QCryptographicHash::hash(rel.toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
}

// Trabalho de fundo: lê o projeto (com a cópia de segurança se preciso), guarda as dimensões e renderiza a miniatura
// do quadro em que ele foi salvo. Não toca em nada da biblioteca (o resultado volta pela fila de eventos).
struct ThumbResult {
    int width = 0, height = 0, frames = 0, fps = 0;
    QString thumb;
    QString error;
};

ThumbResult makeThumbnail(const QString& path, const QString& outFile)
{
    ThumbResult r;
    const ParsedProject p = ProjectSerializer::parseFileWithRecovery(path);
    if (!p.ok()) {
        r.error = p.error.isEmpty() ? QStringLiteral("não foi possível ler o projeto") : p.error;
        return r;
    }
    r.width = p.settings.canvasWidth;
    r.height = p.settings.canvasHeight;
    r.frames = int(p.scene.frames.size());
    r.fps = p.settings.framesPerSecond;
    if (r.frames <= 0)
        return r;
    const OfflineRenderer renderer(p.settings, p.scene);
    const QImage full = renderer.render(std::clamp(p.currentFrame, 0, r.frames - 1), true);
    const QImage small = full.scaled(QSize(kThumbSide, kThumbSide), Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QDir().mkpath(QFileInfo(outFile).absolutePath());
    QSaveFile f(outFile);
    if (f.open(QIODevice::WriteOnly) && small.save(&f, "PNG") && f.commit())
        r.thumb = outFile;
    return r;
}

} // namespace

ProjectLibrary::ProjectLibrary(const QString& root, QObject* parent)
    : QAbstractListModel(parent), root_(QDir(root).absolutePath())
{
    QDir().mkpath(root_);
    pool_.setMaxThreadCount(1); // um projeto grande por vez (memória)
    loadCatalog();
    refresh();
}

ProjectLibrary::~ProjectLibrary()
{
    pool_.clear();
    pool_.waitForDone();
}

QString ProjectLibrary::thumbDir() const { return root_ + QStringLiteral("/.teatro/miniaturas"); }
QString ProjectLibrary::trashDir() const { return root_ + QStringLiteral("/.teatro/lixeira"); }
QString ProjectLibrary::relOf(const QString& path) const { return QDir(root_).relativeFilePath(path); }

int ProjectLibrary::indexOfPath(const QString& path) const
{
    const QString abs = QFileInfo(path).absoluteFilePath();
    for (int k = 0; k < all_.size(); ++k)
        if (all_[k].path == abs)
            return k;
    return -1;
}

// ------------------------------------------------------------------ metadados (.teatro/biblioteca.json)
void ProjectLibrary::loadCatalog()
{
    const QString file = root_ + QStringLiteral("/.teatro/biblioteca.json");
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return;
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    f.close();
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        // metadados estragados: guarda o arquivo de lado (não apaga nada) e começa de novo; os projetos não são afetados
        QFile::remove(file + QStringLiteral(".danificado"));
        QFile::rename(file, file + QStringLiteral(".danificado"));
        return;
    }
    const QJsonObject projects = doc.object().value(QStringLiteral("projetos")).toObject();
    for (auto it = projects.begin(); it != projects.end(); ++it) {
        const QJsonObject o = it.value().toObject();
        Meta m;
        m.favorite = o.value(QStringLiteral("favorito")).toBool();
        m.created = QDateTime::fromString(o.value(QStringLiteral("criado")).toString(), Qt::ISODateWithMs);
        m.opened = QDateTime::fromString(o.value(QStringLiteral("aberto")).toString(), Qt::ISODateWithMs);
        m.signature = o.value(QStringLiteral("assinatura")).toString();
        m.width = o.value(QStringLiteral("largura")).toInt();
        m.height = o.value(QStringLiteral("altura")).toInt();
        m.frames = o.value(QStringLiteral("quadros")).toInt();
        m.fps = o.value(QStringLiteral("fps")).toInt();
        m.thumb = o.value(QStringLiteral("miniatura")).toString();
        m.error = o.value(QStringLiteral("erro")).toString();
        meta_.insert(it.key(), m);
    }
}

void ProjectLibrary::saveCatalog()
{
    QJsonObject projects;
    for (auto it = meta_.begin(); it != meta_.end(); ++it) {
        const Meta& m = it.value();
        QJsonObject o;
        if (m.favorite)
            o.insert(QStringLiteral("favorito"), true);
        if (m.created.isValid())
            o.insert(QStringLiteral("criado"), m.created.toUTC().toString(Qt::ISODateWithMs));
        if (m.opened.isValid())
            o.insert(QStringLiteral("aberto"), m.opened.toUTC().toString(Qt::ISODateWithMs));
        o.insert(QStringLiteral("assinatura"), m.signature);
        o.insert(QStringLiteral("largura"), m.width);
        o.insert(QStringLiteral("altura"), m.height);
        o.insert(QStringLiteral("quadros"), m.frames);
        o.insert(QStringLiteral("fps"), m.fps);
        if (!m.thumb.isEmpty())
            o.insert(QStringLiteral("miniatura"), QFileInfo(m.thumb).fileName());
        if (!m.error.isEmpty())
            o.insert(QStringLiteral("erro"), m.error);
        projects.insert(it.key(), o);
    }
    QDir().mkpath(root_ + QStringLiteral("/.teatro"));
    QSaveFile f(root_ + QStringLiteral("/.teatro/biblioteca.json"));
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(QJsonObject{{QStringLiteral("versao"), 1}, {QStringLiteral("projetos"), projects}}).toJson());
        f.commit();
    }
}

// ------------------------------------------------------------------ leitura da pasta
void ProjectLibrary::refresh()
{
    QDir().mkpath(root_);
    QVector<Entry> entries;
    QStringList folders;
    QStringList dirs{QString()};
    const QDir rootDir(root_);
    for (const QFileInfo& d : rootDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase)) {
        if (d.fileName().startsWith(u'.') || ignored_.contains(d.fileName(), Qt::CaseInsensitive))
            continue; // .teatro, pastas ocultas e as que não são de projetos
        folders << d.fileName();
        dirs << d.fileName();
    }
    bool metaChanged = false;
    for (const QString& sub : std::as_const(dirs)) {
        const QDir dir(sub.isEmpty() ? root_ : root_ + u'/' + sub);
        const QFileInfoList files = dir.entryInfoList(QDir::Files | QDir::Readable, QDir::Time);
        QSet<QString> modernNames;
        for (const QFileInfo& fi : files)
            if (fi.fileName().endsWith(QLatin1String(projectfiles::kSuffix)))
                modernNames.insert(projectfiles::nameOf(fi.filePath()));
        for (const QFileInfo& fi : files) {
            if (!isProjectFile(fi.fileName()) || fi.fileName().startsWith(u'.'))
                continue;
            Entry e;
            e.path = fi.absoluteFilePath();
            e.legacy = projectfiles::isLegacy(e.path);
            e.name = projectfiles::nameOf(e.path);
            if (e.legacy && modernNames.contains(e.name))
                continue; // já foi salvo como .flipad: o antigo fica intacto no disco, mas não aparece duas vezes
            e.rel = relOf(e.path);
            e.folder = sub;
            e.modified = fi.lastModified();
            e.size = fi.size();
            e.signature = signatureOf(fi);
            Meta& m = meta_[e.rel];
            if (!m.created.isValid()) {
                m.created = fi.birthTime().isValid() ? fi.birthTime() : fi.lastModified();
                metaChanged = true;
            }
            e.favorite = m.favorite;
            e.created = m.created;
            e.opened = m.opened;
            const bool fresh = m.signature == e.signature && (m.width > 0 || !m.error.isEmpty());
            if (fresh) {
                e.width = m.width;
                e.height = m.height;
                e.frames = m.frames;
                e.fps = m.fps;
                e.error = m.error;
                e.thumb = m.thumb.isEmpty() ? QString() : thumbDir() + u'/' + QFileInfo(m.thumb).fileName();
                if (!e.thumb.isEmpty() && !QFileInfo::exists(e.thumb))
                    e.thumb.clear();
                e.status = e.error.isEmpty() ? QStringLiteral("ok") : QStringLiteral("danificado");
            } else {
                e.status = QStringLiteral("lendo");
            }
            entries.push_back(e);
        }
    }
    // metadados de projetos que não existem mais (apagados fora do FlipPad) saem do catálogo
    QSet<QString> alive;
    for (const Entry& e : std::as_const(entries))
        alive.insert(e.rel);
    for (auto it = meta_.begin(); it != meta_.end();) {
        if (!alive.contains(it.key())) {
            it = meta_.erase(it);
            metaChanged = true;
        } else {
            ++it;
        }
    }
    all_ = entries;
    if (folders != folders_) {
        folders_ = folders;
        emit foldersChanged();
    }
    if (view_ == QLatin1String("pasta") && !folders_.contains(folder_)) {
        view_ = QStringLiteral("todos");
        folder_.clear();
        emit filterChanged();
    }
    if (metaChanged)
        saveCatalog();
    rebuildVisible();
    emit projectsChanged();
    for (const Entry& e : std::as_const(all_))
        if (e.status == QLatin1String("lendo") || (e.status == QLatin1String("ok") && e.thumb.isEmpty() && e.frames > 0))
            scheduleThumbnail(e);
}

void ProjectLibrary::scheduleThumbnail(const Entry& e)
{
    if (scheduled_.value(e.rel) == e.signature)
        return;
    scheduled_.insert(e.rel, e.signature);
    ++pending_;
    emit progressChanged();
    const QString path = e.path, rel = e.rel, signature = e.signature;
    const QString out = thumbDir() + u'/' + thumbKey(rel) + u'-' + signature + QStringLiteral(".png");
    pool_.start([this, path, rel, signature, out] {
        const ThumbResult r = makeThumbnail(path, out);
        QMetaObject::invokeMethod(this, [this, rel, signature, r] { onThumbnailDone(rel, signature, r.width, r.height, r.frames, r.fps, r.thumb, r.error); },
                                  Qt::QueuedConnection);
    });
}

void ProjectLibrary::onThumbnailDone(const QString& rel, const QString& signature, int w, int h, int frames, int fps,
                                     const QString& thumb, const QString& error)
{
    pending_ = std::max(0, pending_ - 1);
    emit progressChanged();
    if (scheduled_.value(rel) == signature)
        scheduled_.remove(rel);
    int index = -1;
    for (int k = 0; k < all_.size(); ++k)
        if (all_[k].rel == rel)
            index = k;
    if (index < 0 || all_[index].signature != signature)
        return; // o arquivo mudou (ou saiu) enquanto a miniatura era feita: outra já foi pedida
    Entry& e = all_[index];
    e.width = w;
    e.height = h;
    e.frames = frames;
    e.fps = fps;
    e.error = error;
    e.status = error.isEmpty() ? QStringLiteral("ok") : QStringLiteral("danificado");
    // miniaturas antigas do mesmo projeto saem do cache
    const QString prefix = thumbKey(rel) + u'-';
    for (const QFileInfo& old : QDir(thumbDir()).entryInfoList({prefix + u'*'}, QDir::Files))
        if (old.absoluteFilePath() != QFileInfo(thumb).absoluteFilePath())
            QFile::remove(old.absoluteFilePath());
    e.thumb = thumb;
    Meta& m = meta_[rel];
    m.signature = signature;
    m.width = w;
    m.height = h;
    m.frames = frames;
    m.fps = fps;
    m.error = error;
    m.thumb = thumb.isEmpty() ? QString() : QFileInfo(thumb).fileName();
    saveCatalog();
    const int row = int(visible_.indexOf(index));
    if (row >= 0)
        emit dataChanged(this->index(row), this->index(row));
    emit thumbnailReady(e.path);
}

void ProjectLibrary::setIgnoredFolders(const QStringList& names)
{
    ignored_ = names;
    refresh();
}

bool ProjectLibrary::waitForThumbnails(int msecs)
{
    QElapsedTimer t;
    t.start();
    while (pending_ > 0 && t.elapsed() < msecs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(2);
    }
    QCoreApplication::processEvents();
    return pending_ == 0;
}

// ------------------------------------------------------------------ filtro e ordem
void ProjectLibrary::rebuildVisible()
{
    beginResetModel();
    visible_.clear();
    const QString needle = search_.trimmed();
    for (int k = 0; k < all_.size(); ++k) {
        const Entry& e = all_[k];
        if (view_ == QLatin1String("lixeira"))
            break; // a lixeira não mostra projetos do Teatro (a lista dela é trashItems)
        if (view_ == QLatin1String("favoritos") && !e.favorite)
            continue;
        if (view_ == QLatin1String("pasta") && e.folder != folder_)
            continue;
        if (!needle.isEmpty() && !e.name.contains(needle, Qt::CaseInsensitive))
            continue;
        visible_.push_back(k);
    }
    const auto lastTouch = [this](int k) { return std::max(all_[k].opened, all_[k].modified); };
    if (view_ == QLatin1String("recentes")) {
        std::stable_sort(visible_.begin(), visible_.end(), [&](int a, int b) { return lastTouch(a) > lastTouch(b); });
        if (visible_.size() > kRecentLimit)
            visible_.resize(kRecentLimit);
    } else if (sortMode_ == QLatin1String("nome")) {
        // ordem de dicionário em português: sem diferenciar maiúsculas, acentos no lugar certo e "Projeto 2" antes de "10"
        QCollator collator(QLocale(QLocale::Portuguese, QLocale::Brazil));
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        collator.setNumericMode(true);
        std::stable_sort(visible_.begin(), visible_.end(), [&](int a, int b) { return collator.compare(all_[a].name, all_[b].name) < 0; });
    } else if (sortMode_ == QLatin1String("criacao")) {
        std::stable_sort(visible_.begin(), visible_.end(), [this](int a, int b) { return all_[a].created > all_[b].created; });
    } else {
        std::stable_sort(visible_.begin(), visible_.end(), [this](int a, int b) { return all_[a].modified > all_[b].modified; });
    }
    endResetModel();
    emit countChanged();
}

void ProjectLibrary::setView(const QString& view)
{
    static const QStringList valid{QStringLiteral("todos"), QStringLiteral("recentes"), QStringLiteral("favoritos"), QStringLiteral("pasta"),
                                   QStringLiteral("lixeira")};
    if (!valid.contains(view) || view == view_)
        return;
    view_ = view;
    emit filterChanged();
    rebuildVisible();
}

void ProjectLibrary::setFolder(const QString& folder)
{
    if (folder == folder_ && view_ == QLatin1String("pasta"))
        return;
    folder_ = folder;
    view_ = QStringLiteral("pasta");
    emit filterChanged();
    rebuildVisible();
}

void ProjectLibrary::setSearch(const QString& search)
{
    if (search == search_)
        return;
    search_ = search;
    emit filterChanged();
    rebuildVisible();
}

void ProjectLibrary::setSortMode(const QString& mode)
{
    static const QStringList valid{QStringLiteral("edicao"), QStringLiteral("criacao"), QStringLiteral("nome")};
    if (!valid.contains(mode) || mode == sortMode_)
        return;
    sortMode_ = mode;
    emit filterChanged();
    rebuildVisible();
}

// ------------------------------------------------------------------ modelo
int ProjectLibrary::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : int(visible_.size());
}

QHash<int, QByteArray> ProjectLibrary::roleNames() const
{
    return {{NameRole, "name"}, {PathRole, "path"}, {FolderRole, "folder"}, {FavoriteRole, "favorite"}, {ModifiedRole, "modified"},
            {ModifiedTextRole, "modifiedText"}, {CreatedRole, "created"}, {WidthRole, "projectWidth"}, {HeightRole, "projectHeight"},
            {FramesRole, "frames"}, {FpsRole, "fps"}, {InfoTextRole, "infoText"}, {ThumbnailRole, "thumbnail"}, {StatusRole, "status"},
            {ErrorRole, "error"}, {LegacyRole, "legacy"}, {AspectRole, "aspect"}};
}

QVariant ProjectLibrary::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= visible_.size())
        return {};
    const Entry& e = all_[visible_[index.row()]];
    switch (role) {
    case NameRole: return e.name;
    case PathRole: return e.path;
    case FolderRole: return e.folder;
    case FavoriteRole: return e.favorite;
    case ModifiedRole: return e.modified;
    case ModifiedTextRole: return dateText(e.modified);
    case CreatedRole: return e.created;
    case WidthRole: return e.width;
    case HeightRole: return e.height;
    case FramesRole: return e.frames;
    case FpsRole: return e.fps;
    case InfoTextRole:
        if (e.status == QLatin1String("danificado"))
            return QStringLiteral("Não foi possível ler este projeto");
        if (e.width <= 0)
            return QStringLiteral("Lendo…");
        return QStringLiteral("%1 × %2 · %3 %4 · %5 fps").arg(e.width).arg(e.height).arg(e.frames)
            .arg(e.frames == 1 ? QStringLiteral("quadro") : QStringLiteral("quadros")).arg(e.fps);
    case ThumbnailRole: return e.thumb.isEmpty() ? QString() : QUrl::fromLocalFile(e.thumb).toString();
    case StatusRole: return e.status;
    case ErrorRole: return e.error;
    case LegacyRole: return e.legacy;
    case AspectRole: return e.width > 0 && e.height > 0 ? double(e.width) / e.height : 16.0 / 9.0;
    default: return {};
    }
}

QVariantList ProjectLibrary::formats() const { return formatsForQml(); }
QVariantList ProjectLibrary::backgrounds() const { return backgroundsForQml(); }
QVariantList ProjectLibrary::fpsOptions() const
{
    QVariantList out;
    for (int f : fpsPresets())
        out << f;
    return out;
}

// ------------------------------------------------------------------ operações
QString ProjectLibrary::sanitizeName(const QString& name)
{
    QString out;
    for (const QChar c : name) {
        if (c.category() == QChar::Other_Control || QStringLiteral("/\\:*?\"<>|").contains(c))
            continue;
        out += c;
    }
    out = out.simplified();
    if (out.size() > 80)
        out = out.left(80).trimmed();
    if (out.startsWith(u'.') || out == QLatin1String("..") || out.isEmpty())
        return {};
    return out;
}

QString ProjectLibrary::targetPath(const QString& dir, const QString& name, bool legacy) const
{
    return dir + u'/' + name + QLatin1String(legacy ? projectfiles::kLegacySuffix : projectfiles::kSuffix);
}

bool ProjectLibrary::moveFile(const QString& from, const QString& to)
{
    if (QFileInfo::exists(to))
        return false;
    QDir().mkpath(QFileInfo(to).absolutePath());
    if (!QFile::rename(from, to))
        return false;
    const QString bak = ProjectSerializer::backupPath(from);
    if (QFileInfo::exists(bak) && !QFileInfo::exists(ProjectSerializer::backupPath(to)))
        QFile::rename(bak, ProjectSerializer::backupPath(to)); // a cópia de segurança acompanha o projeto
    return true;
}

void ProjectLibrary::setMessage(const QString& m)
{
    message_ = m;
    emit messageChanged();
}

void ProjectLibrary::setError(const QString& e)
{
    lastError_ = e;
    emit errorChanged();
}

void ProjectLibrary::clearMessage() { setMessage({}); }
void ProjectLibrary::clearError() { setError({}); }

QString ProjectLibrary::suggestedName() const
{
    QSet<QString> used;
    for (const Entry& e : all_)
        used.insert(e.name.toLower());
    for (int n = 1;; ++n) {
        const QString name = QStringLiteral("Projeto %1").arg(n);
        if (!used.contains(name.toLower()) && !QFileInfo::exists(targetPath(root_, name, false))
            && !QFileInfo::exists(targetPath(root_, name, true)))
            return name;
    }
}

QString ProjectLibrary::createProject(const QVariantMap& spec)
{
    NewProjectSpec s;
    s.name = sanitizeName(spec.value(QStringLiteral("nome")).toString());
    if (s.name.isEmpty())
        s.name = suggestedName();
    s.format = spec.value(QStringLiteral("formato"), s.format).toString();
    s.size = QSize(spec.value(QStringLiteral("largura"), s.size.width()).toInt(), spec.value(QStringLiteral("altura"), s.size.height()).toInt());
    s.fps = spec.value(QStringLiteral("fps"), s.fps).toInt();
    s.frames = spec.value(QStringLiteral("quadros"), s.frames).toInt();
    s.background = spec.value(QStringLiteral("fundo"), s.background).toString();
    s.folder = spec.value(QStringLiteral("pasta")).toString();
    if (!s.folder.isEmpty() && sanitizeName(s.folder) != s.folder) {
        setError(QStringLiteral("Pasta inválida: %1").arg(s.folder));
        return {};
    }
    const QString dir = s.folder.isEmpty() ? root_ : root_ + u'/' + s.folder;
    const QString path = targetPath(dir, s.name, false);
    if (QFileInfo::exists(path) || QFileInfo::exists(targetPath(dir, s.name, true))) {
        setError(QStringLiteral("Já existe um projeto chamado \"%1\".").arg(s.name));
        return {};
    }
    QString why;
    std::unique_ptr<AnimationDocument> doc = buildNewProject(s, &why);
    if (!doc) {
        setError(why);
        return {};
    }
    QDir().mkpath(dir);
    if (!ProjectSerializer::save(*doc, path, &why)) {
        setError(QStringLiteral("Não foi possível criar o projeto: %1").arg(why));
        return {};
    }
    Meta& m = meta_[relOf(path)];
    m.created = QDateTime::currentDateTime();
    m.opened = m.created;
    saveCatalog();
    setError({});
    refresh();
    return path;
}

bool ProjectLibrary::renameProject(const QString& path, const QString& newName)
{
    const int k = indexOfPath(path);
    if (k < 0) {
        setError(QStringLiteral("Projeto não encontrado."));
        return false;
    }
    const QString name = sanitizeName(newName);
    if (name.isEmpty()) {
        setError(QStringLiteral("Escolha um nome com letras ou números (sem / \\ : * ? \" < > |)."));
        return false;
    }
    const Entry e = all_[k];
    const QString target = targetPath(QFileInfo(e.path).absolutePath(), name, e.legacy);
    if (target == e.path)
        return true;
    // mudar só maiúsculas/minúsculas num sistema que não diferencia: passa por um nome temporário
    const bool caseOnly = target.compare(e.path, Qt::CaseInsensitive) == 0;
    if (!caseOnly && (QFileInfo::exists(target) || QFileInfo::exists(targetPath(QFileInfo(e.path).absolutePath(), name, !e.legacy)))) {
        setError(QStringLiteral("Já existe um projeto chamado \"%1\".").arg(name));
        return false;
    }
    bool ok = false;
    if (caseOnly) {
        const QString temp = e.path + QStringLiteral(".renomeando");
        ok = moveFile(e.path, temp) && moveFile(temp, target);
    } else {
        ok = moveFile(e.path, target);
    }
    if (!ok) {
        setError(QStringLiteral("Não foi possível renomear o arquivo."));
        return false;
    }
    Meta m = meta_.take(e.rel);
    if (!m.thumb.isEmpty()) { // a miniatura acompanha (o conteúdo não mudou)
        const QString newThumb = thumbKey(relOf(target)) + u'-' + m.signature + QStringLiteral(".png");
        if (QFile::rename(thumbDir() + u'/' + m.thumb, thumbDir() + u'/' + newThumb))
            m.thumb = newThumb;
        else
            m.thumb.clear();
    }
    meta_.insert(relOf(target), m);
    saveCatalog();
    setError({});
    refresh();
    return true;
}

QString ProjectLibrary::duplicateProject(const QString& path)
{
    const int k = indexOfPath(path);
    if (k < 0) {
        setError(QStringLiteral("Projeto não encontrado."));
        return {};
    }
    const Entry e = all_[k];
    const QString dir = QFileInfo(e.path).absolutePath();
    QString name;
    for (int n = 1;; ++n) {
        name = n == 1 ? QStringLiteral("%1 (cópia)").arg(e.name) : QStringLiteral("%1 (cópia %2)").arg(e.name).arg(n);
        if (!QFileInfo::exists(targetPath(dir, name, false)) && !QFileInfo::exists(targetPath(dir, name, true)))
            break;
    }
    const QString target = targetPath(dir, name, e.legacy);
    if (!QFile::copy(e.path, target)) {
        setError(QStringLiteral("Não foi possível duplicar o projeto."));
        return {};
    }
    Meta& m = meta_[relOf(target)];
    m.created = QDateTime::currentDateTime();
    saveCatalog();
    setError({});
    refresh();
    return target;
}

bool ProjectLibrary::removeProject(const QString& path)
{
    const int k = indexOfPath(path);
    if (k < 0) {
        setError(QStringLiteral("Projeto não encontrado."));
        return false;
    }
    const Entry e = all_[k];
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"));
    const QString trashed = trashDir() + u'/' + stamp + u'-' + QFileInfo(e.path).fileName();
    if (!moveFile(e.path, trashed)) {
        setError(QStringLiteral("Não foi possível mover o projeto para a lixeira."));
        return false;
    }
    trash_.push_back({e.path, trashed, meta_.take(e.rel)});
    saveCatalog();
    setError({});
    setMessage(QStringLiteral("Projeto enviado para a lixeira do Teatro: \"%1\"").arg(e.name));
    refresh();
    emit trashChanged();
    return true;
}

namespace {
// "20261214-021903-123-Meu projeto.flipad" -> "Meu projeto.flipad" (o carimbo da hora em que foi para a lixeira)
QString withoutStamp(const QString& fileName)
{
    static const int kStamp = int(QStringLiteral("yyyyMMdd-HHmmss-zzz-").size());
    return fileName.size() > kStamp && fileName.at(kStamp - 1) == u'-' ? fileName.mid(kStamp) : fileName;
}
} // namespace

QVariantList ProjectLibrary::trashItems() const
{
    QVariantList out;
    const QFileInfoList files = QDir(trashDir()).entryInfoList({QStringLiteral("*.flipad")}, QDir::Files, QDir::Name | QDir::Reversed);
    for (const QFileInfo& f : files) {
        const QString original = withoutStamp(f.fileName());
        const QDateTime when = QDateTime::fromString(f.fileName().left(19), QStringLiteral("yyyyMMdd-HHmmss-zzz"));
        QVariantMap m;
        m.insert(QStringLiteral("path"), f.absoluteFilePath());
        m.insert(QStringLiteral("name"), projectfiles::nameOf(original));
        m.insert(QStringLiteral("when"), QStringLiteral("Excluído: %1").arg(dateText(when.isValid() ? when : f.lastModified())));
        out << m;
    }
    return out;
}

bool ProjectLibrary::restoreFromTrash(const QString& trashedPath)
{
    const QFileInfo info(trashedPath);
    if (!info.exists() || QDir::cleanPath(info.absolutePath()) != QDir::cleanPath(trashDir())) {
        setError(QStringLiteral("Esse projeto não está na lixeira."));
        return false;
    }
    // o lugar de antes (se ainda foi excluído nesta sessão) ou a raiz do Teatro; nunca por cima de outro projeto
    QString target = root_ + u'/' + withoutStamp(info.fileName());
    Meta meta;
    for (qsizetype i = 0; i < trash_.size(); ++i)
        if (QDir::cleanPath(trash_[i].trashed) == QDir::cleanPath(info.absoluteFilePath())) {
            target = trash_[i].original;
            meta = trash_[i].meta;
            trash_.removeAt(i);
            break;
        }
    const QString base = projectfiles::nameOf(target);
    const QString dir = QFileInfo(target).absolutePath();
    for (int n = 2; QFileInfo::exists(target) && n < 1000; ++n)
        target = dir + u'/' + base + QStringLiteral(" (%1).flipad").arg(n);
    if (!moveFile(info.absoluteFilePath(), target)) {
        setError(QStringLiteral("Não foi possível restaurar o projeto."));
        return false;
    }
    meta_.insert(relOf(target), meta);
    saveCatalog();
    setError({});
    setMessage(QStringLiteral("Projeto restaurado: \"%1\"").arg(projectfiles::nameOf(target)));
    refresh();
    emit trashChanged();
    return true;
}

bool ProjectLibrary::deleteForever(const QString& trashedPath)
{
    const QFileInfo info(trashedPath);
    if (!info.exists() || QDir::cleanPath(info.absolutePath()) != QDir::cleanPath(trashDir()))
        return false;
    if (!QFile::remove(info.absoluteFilePath())) {
        setError(QStringLiteral("Não foi possível apagar o arquivo da lixeira."));
        return false;
    }
    QFile::remove(ProjectSerializer::backupPath(info.absoluteFilePath())); // a cópia de segurança foi junto para a lixeira
    for (qsizetype i = 0; i < trash_.size(); ++i)
        if (QDir::cleanPath(trash_[i].trashed) == QDir::cleanPath(info.absoluteFilePath()))
            trash_.removeAt(i--);
    setMessage(QStringLiteral("Apagado de vez: \"%1\"").arg(projectfiles::nameOf(withoutStamp(info.fileName()))));
    emit messageChanged(); // canUndo mudou (a lixeira desta sessão pode ter ficado vazia)
    emit trashChanged();
    return true;
}

int ProjectLibrary::emptyTrash()
{
    int removed = 0;
    for (const QVariant& v : trashItems()) {
        const QString path = v.toMap().value(QStringLiteral("path")).toString();
        if (QFile::remove(path)) {
            ++removed;
            QFile::remove(ProjectSerializer::backupPath(path));
        }
    }
    trash_.clear();
    setMessage(removed ? QStringLiteral("Lixeira esvaziada (%1).").arg(removed) : QString());
    emit messageChanged();
    emit trashChanged();
    return removed;
}

bool ProjectLibrary::undoRemove()
{
    if (trash_.isEmpty())
        return false;
    const Trashed t = trash_.last();
    if (QFileInfo::exists(t.original)) {
        setError(QStringLiteral("Já existe outro projeto com esse nome: renomeie-o antes de restaurar."));
        return false;
    }
    if (!moveFile(t.trashed, t.original)) {
        setError(QStringLiteral("Não foi possível restaurar o projeto."));
        return false;
    }
    trash_.pop_back();
    meta_.insert(relOf(t.original), t.meta);
    emit trashChanged();
    saveCatalog();
    setError({});
    setMessage(QStringLiteral("Projeto restaurado: \"%1\"").arg(projectfiles::nameOf(t.original)));
    refresh();
    return true;
}

void ProjectLibrary::setFavorite(const QString& path, bool favorite)
{
    const int k = indexOfPath(path);
    if (k < 0 || all_[k].favorite == favorite)
        return;
    all_[k].favorite = favorite;
    meta_[all_[k].rel].favorite = favorite;
    saveCatalog();
    if (view_ == QLatin1String("favoritos")) {
        rebuildVisible();
    } else {
        const int row = int(visible_.indexOf(k));
        if (row >= 0)
            emit dataChanged(index(row), index(row), {FavoriteRole});
    }
}

bool ProjectLibrary::moveToFolder(const QString& path, const QString& folder)
{
    const int k = indexOfPath(path);
    if (k < 0) {
        setError(QStringLiteral("Projeto não encontrado."));
        return false;
    }
    if (!folder.isEmpty() && sanitizeName(folder) != folder) {
        setError(QStringLiteral("Pasta inválida: %1").arg(folder));
        return false;
    }
    const Entry e = all_[k];
    if (e.folder == folder)
        return true;
    const QString dir = folder.isEmpty() ? root_ : root_ + u'/' + folder;
    const QString target = targetPath(dir, e.name, e.legacy);
    if (QFileInfo::exists(target) || QFileInfo::exists(targetPath(dir, e.name, !e.legacy))) {
        setError(QStringLiteral("Já existe um projeto chamado \"%1\" nessa pasta.").arg(e.name));
        return false;
    }
    if (!moveFile(e.path, target)) {
        setError(QStringLiteral("Não foi possível mover o projeto."));
        return false;
    }
    Meta m = meta_.take(e.rel);
    if (!m.thumb.isEmpty()) {
        const QString newThumb = thumbKey(relOf(target)) + u'-' + m.signature + QStringLiteral(".png");
        if (QFile::rename(thumbDir() + u'/' + m.thumb, thumbDir() + u'/' + newThumb))
            m.thumb = newThumb;
        else
            m.thumb.clear();
    }
    meta_.insert(relOf(target), m);
    saveCatalog();
    setError({});
    refresh();
    return true;
}

bool ProjectLibrary::createFolder(const QString& name)
{
    const QString n = sanitizeName(name);
    if (n.isEmpty()) {
        setError(QStringLiteral("Escolha um nome para a pasta (sem / \\ : * ? \" < > |)."));
        return false;
    }
    if (QFileInfo::exists(root_ + u'/' + n)) {
        setError(QStringLiteral("Já existe uma pasta chamada \"%1\".").arg(n));
        return false;
    }
    if (!QDir(root_).mkdir(n)) {
        setError(QStringLiteral("Não foi possível criar a pasta."));
        return false;
    }
    setError({});
    refresh();
    return true;
}

bool ProjectLibrary::removeFolder(const QString& name)
{
    if (!folders_.contains(name))
        return false;
    for (const Entry& e : std::as_const(all_)) {
        if (e.folder == name) {
            setError(QStringLiteral("A pasta \"%1\" não está vazia: mova ou exclua os projetos antes.").arg(name));
            return false;
        }
    }
    if (!QDir(root_).rmdir(name)) {
        setError(QStringLiteral("A pasta \"%1\" tem outros arquivos e não foi removida.").arg(name));
        return false;
    }
    setError({});
    refresh();
    return true;
}

void ProjectLibrary::markOpened(const QString& path)
{
    const int k = indexOfPath(path);
    if (k < 0)
        return;
    all_[k].opened = QDateTime::currentDateTime();
    meta_[all_[k].rel].opened = all_[k].opened;
    saveCatalog();
    if (view_ == QLatin1String("recentes"))
        rebuildVisible();
}

QVariantMap ProjectLibrary::projectInfo(const QString& path) const
{
    const int k = indexOfPath(path);
    if (k < 0)
        return {};
    const Entry& e = all_[k];
    return {{QStringLiteral("name"), e.name}, {QStringLiteral("path"), e.path}, {QStringLiteral("folder"), e.folder},
            {QStringLiteral("favorite"), e.favorite}, {QStringLiteral("status"), e.status}, {QStringLiteral("error"), e.error},
            {QStringLiteral("legacy"), e.legacy}};
}

} // namespace flippad
