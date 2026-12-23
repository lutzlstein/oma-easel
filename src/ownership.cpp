#include "ownership.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QMutexLocker>
#include <QSaveFile>

#include "library.h"

namespace {
// The renderer's install, colour matching and the UI write the list from
// different threads; each change reads and writes it whole, under this.
QRecursiveMutex &guard() {
    static QRecursiveMutex mutex;
    return mutex;
}

QString tr(const char *text) {
    return QCoreApplication::translate("Ownership", text);
}
}

Ownership::Ownership(const QString &dataFolder) : m_file(dataFolder + "/owned.json") {}

QString Ownership::resolve(const QString &path) {
    const QFileInfo info(path);
    const QString canonical = info.canonicalFilePath();
    if (!canonical.isEmpty())
        return canonical;
    // Not there (yet): its folder resolved, its name as given.
    const QString folder = QFileInfo(info.absolutePath()).canonicalFilePath();
    return QDir::cleanPath((folder.isEmpty() ? info.absolutePath() : folder) + "/" + info.fileName());
}

QHash<QString, Ownership::Entry> Ownership::load() const {
    QHash<QString, Entry> entries;
    QFile file(m_file);
    if (!file.open(QIODevice::ReadOnly))
        return entries;
    const QJsonObject files = QJsonDocument::fromJson(file.readAll()).object().value("files").toObject();
    for (auto it = files.begin(); it != files.end(); ++it) {
        const QJsonObject record = it.value().toObject();
        entries.insert(it.key(), {qint64(record.value("size").toDouble(-1)), qint64(record.value("modified").toDouble())});
    }
    return entries;
}

bool Ownership::save(const QHash<QString, Entry> &entries) const {
    QJsonObject root;
    {
        QFile file(m_file);
        if (file.open(QIODevice::ReadOnly))
            root = QJsonDocument::fromJson(file.readAll()).object();
    }
    QJsonObject files;
    for (auto it = entries.begin(); it != entries.end(); ++it)
        files.insert(it.key(), QJsonObject{{"size", double(it->size)}, {"modified", double(it->modified)}});
    root.insert("files", files);
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile out(m_file);
    return out.open(QIODevice::WriteOnly) && out.write(QJsonDocument(root).toJson(QJsonDocument::Compact)) >= 0
           && out.commit();
}

void Ownership::claim(const QString &path) {
    claim(QStringList{path});
}

void Ownership::claim(const QStringList &paths) {
    QMutexLocker lock(&guard());
    QHash<QString, Entry> entries = load();
    bool changed = false;
    for (const QString &path : paths) {
        if (path.isEmpty())
            continue;
        const QFileInfo info(resolve(path));
        if (!info.isFile())
            continue;
        entries.insert(info.filePath(), {info.size(), info.lastModified().toMSecsSinceEpoch()});
        changed = true;
    }
    if (changed)
        save(entries);
}

bool Ownership::owns(const QString &path, QString *why) const {
    QMutexLocker lock(&guard());
    const QString resolved = resolve(path);
    const QFileInfo info(resolved);
    auto refuse = [&](const QString &reason) {
        if (why)
            *why = reason;
        return false;
    };
    if (!info.isFile())
        return refuse(tr("%1 isn't a file.").arg(info.fileName()));
    const QHash<QString, Entry> entries = load();
    const auto found = entries.constFind(resolved);
    if (found == entries.cend())
        return refuse(tr("%1 wasn't made by Oma Easel, so Oma Easel leaves it alone.").arg(info.fileName()));
    if (found->size != info.size() || found->modified != info.lastModified().toMSecsSinceEpoch())
        return refuse(tr("%1 has changed since Oma Easel made it, so Oma Easel leaves it alone.").arg(info.fileName()));
    return true;
}

bool Ownership::trash(const QString &path, QString *error) {
    QMutexLocker lock(&guard());
    if (path.isEmpty() || !QFileInfo::exists(path))
        return true;
    const QString resolved = resolve(path);
    if (!owns(resolved, error))
        return false;
    if (!QFile::moveToTrash(resolved) && !QFile::remove(resolved)) {
        if (error)
            *error = tr("Could not move %1 to the trash.").arg(resolved);
        return false;
    }
    forget(resolved);
    return true;
}

bool Ownership::remove(const QString &path, QString *error) {
    QMutexLocker lock(&guard());
    if (path.isEmpty() || !QFileInfo::exists(path))
        return true;
    const QString resolved = resolve(path);
    if (!owns(resolved, error))
        return false;
    if (!QFile::remove(resolved)) {
        if (error)
            *error = tr("Could not delete %1.").arg(resolved);
        return false;
    }
    forget(resolved);
    return true;
}

bool Ownership::rename(const QString &from, const QString &to, QString *error) {
    QMutexLocker lock(&guard());
    const QString source = resolve(from);
    if (!owns(source, error))
        return false;
    const QString target = resolve(to);
    if (QFileInfo::exists(target) || QFileInfo(target).isSymLink()) {
        if (error)
            *error = tr("%1 is taken.").arg(QFileInfo(target).fileName());
        return false;
    }
    if (!QFile::rename(source, target)) {
        if (error)
            *error = tr("Could not rename %1.").arg(QFileInfo(source).fileName());
        return false;
    }
    QHash<QString, Entry> entries = load();
    entries.remove(source);
    const QFileInfo moved(target);
    entries.insert(resolve(target), {moved.size(), moved.lastModified().toMSecsSinceEpoch()});
    save(entries);
    return true;
}

bool Ownership::mayWrite(const QString &path, QString *why) const {
    if (!QFileInfo::exists(path) && !QFileInfo(path).isSymLink())
        return true;
    return owns(path, why);
}

void Ownership::forget(const QString &path) {
    QMutexLocker lock(&guard());
    QHash<QString, Entry> entries = load();
    if (entries.remove(resolve(path)) || entries.remove(path))
        save(entries);
}

void Ownership::adoptRecorded(const QString &artworkFolder) {
    QMutexLocker lock(&guard());
    QJsonObject root;
    {
        QFile file(m_file);
        if (file.open(QIODevice::ReadOnly))
            root = QJsonDocument::fromJson(file.readAll()).object();
    }
    if (root.value("adopted").toBool())
        return;
    QStringList proven;
    // A batch names its candidates by shape, and its imports.
    QDirIterator batches(artworkFolder, {"batch.json"}, QDir::Files, QDirIterator::Subdirectories);
    while (batches.hasNext()) {
        const QString record = batches.next();
        const QString folder = QFileInfo(record).absolutePath();
        const QJsonObject batch = Library::readBatch(folder);
        QStringList names;
        for (const QString &key : {QString("candidateShapes"), QString("imports")})
            names += batch.value(key).toObject().keys();
        // Older batches don't list their candidates; a generation record
        // (its backend and time) covers the candidate files written after it.
        const QDateTime created = QDateTime::fromString(batch.value("createdAt").toString(), Qt::ISODate);
        if (names.isEmpty() && !batch.value("backend").toString().isEmpty() && created.isValid())
            for (const QString &name : QDir(folder).entryList({"candidate-*.png"}, QDir::Files))
                if (QFileInfo(folder + "/" + name).lastModified() >= created.addSecs(-60))
                    names << name;
        for (const QString &name : names)
            if (!name.contains('/'))
                proven << folder + "/" + name;
    }
    // A kept background's record names its export; its master is beside it.
    QDirIterator records(QFileInfo(m_file).absolutePath(), {"*.json"}, QDir::Files, QDirIterator::Subdirectories);
    while (records.hasNext()) {
        const QString path = records.next();
        if (path.startsWith(artworkFolder + "/"))
            continue;
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QJsonObject record = QJsonDocument::fromJson(file.readAll()).object();
        const QString exported = record.value("exported").toString();
        const QDateTime kept = QDateTime::fromString(record.value("keptAt").toString(), Qt::ISODate);
        if (exported.isEmpty() || !record.contains("candidate") || !kept.isValid())
            continue;
        // Only files written when it was kept, or since.
        auto since = [&](const QString &file) { return QFileInfo(file).lastModified() >= kept.addSecs(-60); };
        const QFileInfo info(path);
        for (const QString &file : {path, info.absolutePath() + "/" + info.completeBaseName() + ".png", exported})
            if (since(file))
                proven << file;
    }
    claim(proven);
    QFile file(m_file);
    if (file.open(QIODevice::ReadOnly))
        root = QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    root.insert("adopted", true);
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile out(m_file);
    if (out.open(QIODevice::WriteOnly) && out.write(QJsonDocument(root).toJson(QJsonDocument::Compact)) >= 0)
        out.commit();
}
