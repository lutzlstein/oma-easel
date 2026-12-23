#include "library.h"
#include "ownership.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>

namespace {
bool writeJson(const QString &path, const QJsonObject &object) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
    return file.commit();
}
}

Library::Library(const Paths &paths, const QString &magick) : m_paths(paths), m_magick(magick) {}

QString Library::createBatch(const QString &themeSlug, const QJsonObject &info, QString *error) const {
    const QString stamp = QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss-zzz");
    const QString batch = m_paths.artwork + "/" + themeSlug + "/" + stamp;
    if (!QDir().mkpath(batch) || !writeJson(batch + "/batch.json", info)) {
        if (error)
            *error = "Could not create the candidate folder " + batch;
        return {};
    }
    return batch;
}

QString Library::candidatePath(const QString &batch, int index) {
    return QString("%1/candidate-%2.png").arg(batch).arg(index + 1);
}

QJsonObject Library::readBatch(const QString &batch) {
    QFile file(batch + "/batch.json");
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}

void Library::recordShape(const QString &candidate, const Target &target) {
    const QString batch = QFileInfo(candidate).absolutePath();
    QJsonObject info = readBatch(batch);
    QJsonArray shapes = info.value("shapes").toArray();
    bool known = false;
    for (const QJsonValue &value : shapes)
        known = known || value.toObject().value("key").toString() == target.key();
    if (!known)
        shapes.append(target.toJson());
    QJsonObject byCandidate = info.value("candidateShapes").toObject();
    byCandidate.insert(QFileInfo(candidate).fileName(), target.key());
    info.insert("shapes", shapes);
    info.insert("candidateShapes", byCandidate);
    writeJson(batch + "/batch.json", info);
}

// Brings images made elsewhere into a batch as candidates, after any it
// already has. Like generated candidates they are stored as PNG, so keeping
// one works the same whichever way it was made. The originals are untouched.
QStringList Library::importInto(const QString &batch, const QStringList &files, QString *error) {
    int index = QDir(batch).entryList({"candidate-*.png"}, QDir::Files).size();
    QStringList imported;
    QJsonObject info = readBatch(batch);
    QJsonObject sources = info.value("imports").toObject();
    const QString now = QDateTime::currentDateTime().toString(Qt::ISODate);
    auto record = [&] {
        info.insert("imports", sources);
        writeJson(batch + "/batch.json", info);
    };
    for (const QString &file : files) {
        const QImage image(file);
        if (image.isNull()) {
            if (error)
                *error = "Not an image Oma Easel can read: " + file;
            return {};
        }
        const QString candidate = candidatePath(batch, index++);
        if (!image.save(candidate, "PNG")) {
            record();
            if (error)
                *error = "Could not write " + candidate;
            return {};
        }
        sources.insert(QFileInfo(candidate).fileName(),
                       QJsonObject{{"source", QFileInfo(file).absoluteFilePath()}, {"importedAt", now}});
        imported << candidate;
    }
    record();
    return imported;
}

namespace {
bool copyFolder(const QString &from, const QString &to) {
    if (!QDir().mkpath(to))
        return false;
    QDirIterator it(from, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString file = it.next();
        const QString target = to + "/" + QDir(from).relativeFilePath(file);
        if (!QDir().mkpath(QFileInfo(target).absolutePath()) || (!QFileInfo::exists(target) && !QFile::copy(file, target)))
            return false;
    }
    return true;
}
}

int Library::migrateCache(const Paths &paths) {
    const QString marker = paths.artwork + "/.migrated-from-cache";
    if (QFileInfo::exists(marker) || !QDir().mkpath(paths.artwork))
        return 0;
    QList<QPair<QString, QString>> moved;
    const QDir cache(paths.cache);
    for (const QString &theme : cache.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        const QDir themeFolder(cache.filePath(theme));
        for (const QString &stamp : themeFolder.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            const QString from = themeFolder.filePath(stamp);
            const QString to = paths.artwork + "/" + theme + "/" + stamp;
            // Only batches; Qt's own caches share the folder.
            if (!QFileInfo(from + "/batch.json").isFile() || QFileInfo::exists(to))
                continue;
            if (!QDir().mkpath(paths.artwork + "/" + theme))
                continue;
            if (QDir().rename(from, to) || copyFolder(from, to))
                moved.append({from + "/", to + "/"});
        }
        // Emptied theme folders go; rmdir leaves any with files in them.
        QDir().rmdir(themeFolder.absolutePath());
    }

    // Masters, sets and batches record candidate paths; point them at the
    // library so kept candidates still show as kept.
    if (!moved.isEmpty()) {
        QDirIterator it(paths.data, {"*.json"}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            QFile file(it.next());
            if (!file.open(QIODevice::ReadOnly))
                continue;
            QString text = QString::fromUtf8(file.readAll());
            file.close();
            const QString before = text;
            if (text.contains(paths.cache + "/"))
                for (const auto &[from, to] : moved)
                    text.replace(from, to);
            if (text != before) {
                QSaveFile out(file.fileName());
                if (out.open(QIODevice::WriteOnly)) {
                    out.write(text.toUtf8());
                    out.commit();
                }
            }
        }
    }
    writeJson(marker, QJsonObject{{"from", paths.cache},
                                  {"batches", int(moved.size())},
                                  {"at", QDateTime::currentDateTime().toString(Qt::ISODate)}});
    return int(moved.size());
}

QHash<QString, QString> Library::names() const {
    QHash<QString, QString> found;
    QFile file(m_paths.data + "/names.json");
    if (!file.open(QIODevice::ReadOnly))
        return found;
    const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
    for (auto it = object.begin(); it != object.end(); ++it)
        found.insert(it.key(), it.value().toString());
    return found;
}

QString Library::nameOf(const QString &path) const {
    return names().value(path);
}

bool Library::setName(const QString &path, const QString &name) const {
    QJsonObject object;
    const auto all = names();
    for (auto it = all.begin(); it != all.end(); ++it)
        object.insert(it.key(), it.value());
    if (name.trimmed().isEmpty())
        object.remove(path);
    else
        object.insert(path, name.trimmed());
    return QDir().mkpath(m_paths.data) && writeJson(m_paths.data + "/names.json", object);
}

bool Library::moveName(const QString &from, const QString &to) const {
    const QString name = nameOf(from);
    if (name.isEmpty())
        return true;
    return setName(from, {}) && setName(to, name);
}

// "Misty harbor at dawn, fishing boats" becomes "misty-harbor-dawn-fishing-boats".
QString Library::slugify(const QString &text, int maxWords) {
    QString lower = text.toLower();
    lower.replace(QRegularExpression("[^a-z0-9]+"), " ");
    // Little words make names longer without saying more, so they are dropped
    // unless nothing else is left.
    static const QSet<QString> filler{"a", "an", "the", "at", "of", "with", "and", "in", "on", "to", "by", "for"};
    const QStringList all = lower.split(' ', Qt::SkipEmptyParts);
    QStringList words;
    for (const QString &word : all)
        if (!filler.contains(word))
            words << word;
    if (words.isEmpty())
        words = all;
    if (words.size() > maxWords)
        words = words.mid(0, maxWords);
    return words.isEmpty() ? QString("background") : words.join('-');
}

// Backgrounds are numbered like Omarchy's stock themes ("1-tree-tops.webp"),
// so a new one sorts after everything the theme already has.
// A master and its export share a name, so they count once.
int Library::nextNumber(const QStringList &fileNames) {
    static const QRegularExpression numbered("^(\\d+)-");
    QSet<QString> names;
    int highest = 0;
    for (const QString &path : fileNames) {
        const QString name = QFileInfo(path).completeBaseName();
        names.insert(name);
        const auto match = numbered.match(name);
        if (match.hasMatch())
            highest = std::max(highest, match.captured(1).toInt());
    }
    return std::max(highest, int(names.size())) + 1;
}

Target Library::targetFor(const QString &candidate, const Target &fallback) {
    const QJsonObject batch = readBatch(QFileInfo(candidate).absolutePath());
    const QString key = batch.value("candidateShapes").toObject().value(QFileInfo(candidate).fileName()).toString();
    for (const QJsonValue &value : batch.value("shapes").toArray())
        if (value.toObject().value("key").toString() == key)
            return Target::fromJson(value.toObject());
    if (batch.contains("target"))
        return Target::fromJson(batch.value("target").toObject());
    return fallback;
}

namespace {
// A background's version for one shape, whatever format it was exported in.
QString variantFile(const QString &directory, const QString &base) {
    const QStringList found = QDir(directory).entryList({base + ".*"}, QDir::Files);
    for (const QString &name : found)
        if (QFileInfo(name).completeBaseName() == base && !name.endsWith(".partial"))
            return QDir(directory).filePath(name);
    return {};
}

}

QStringList Library::variantsOf(const ThemeInfo &theme, const QString &background) {
    const QString base = QFileInfo(background).completeBaseName();
    QStringList keys;
    static const QRegularExpression shapeFolder("^\\d+x\\d+$");
    for (const QString &folder : QDir(theme.userBackgroundDirectory).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
        if (shapeFolder.match(folder).hasMatch() && !variantFile(theme.userBackgroundDirectory + "/" + folder, base).isEmpty())
            keys << folder;
    return keys;
}

std::optional<Library::Kept> Library::keep(const QString &candidate, const ThemeInfo &theme,
                                           const Target &target, const QString &name, QString *error,
                                           const ExportOptions &options, const QString &variantOf) const {
    auto failWith = [error](const QString &message) {
        if (error)
            *error = message;
        return std::nullopt;
    };
    if (!QFileInfo(candidate).isFile())
        return failWith("No candidate at " + candidate);

    const QJsonObject batch = readBatch(QFileInfo(candidate).absolutePath());
    const bool variant = !variantOf.isEmpty();
    Ownership ownership(m_paths.data);
    const QString shapeFolder = variant ? "/" + target.key() : QString();
    const QString masterDirectory = m_paths.data + "/" + theme.slug + shapeFolder;
    const QString exportDirectory = theme.userBackgroundDirectory + shapeFolder;
    if (!QDir().mkpath(masterDirectory) || !QDir().mkpath(exportDirectory))
        return failWith("Could not create " + masterDirectory + " or " + exportDirectory);

    QString base;
    if (variant) {
        // A version takes its background's name; an earlier version for the
        // same shape goes to the trash.
        base = QFileInfo(variantOf).completeBaseName();
        // Only an earlier version Oma Easel made; a file of the user's by
        // that name stops the keep instead.
        for (const QString &old : {variantFile(exportDirectory, base), masterDirectory + "/" + base + ".png",
                                   masterDirectory + "/" + base + ".json"})
            if (!ownership.trash(old, error))
                return std::nullopt;
    } else {
        // Numbers continue after both the theme's backgrounds and earlier
        // masters, so a master and its export always share a name.
        QStringList existing = theme.backgrounds;
        for (const QString &file : QDir(masterDirectory).entryList({"*.png"}, QDir::Files))
            existing << file;
        base = QString("%1-%2")
                   .arg(nextNumber(existing))
                   .arg(slugify(!name.isEmpty()           ? name
                                : !nameOf(candidate).isEmpty() ? nameOf(candidate)
                                                               : batch.value("scene").toString()));
    }

    Kept kept;
    kept.master = masterDirectory + "/" + base + ".png";
    kept.sidecar = masterDirectory + "/" + base + ".json";
    const QString extension = options.format == "jpeg" ? "jpg" : options.format;
    kept.exported = exportDirectory + "/" + base + "." + extension;
    if (QFileInfo::exists(kept.master) || QFileInfo::exists(kept.exported))
        return failWith("A background named " + base + " already exists.");

    // Any image can be kept, not only generated PNGs: others are converted
    // so the master is always a lossless PNG.
    if (QImageReader(candidate).format() == "png") {
        if (!QFile::copy(candidate, kept.master))
            return failWith("Could not copy the candidate to " + kept.master);
    } else {
        QProcess convert;
        convert.start(m_magick, {candidate, "png:" + kept.master});
        if (!convert.waitForFinished(120000) || convert.exitCode() != 0)
            return failWith("Could not convert " + candidate + " to PNG.");
    }
    ownership.claim(kept.master);

    QJsonObject sidecar = batch;
    sidecar.insert("theme", theme.slug);
    sidecar.insert("candidate", candidate);
    sidecar.insert("keptAt", QDateTime::currentDateTime().toString(Qt::ISODate));
    sidecar.insert("exported", kept.exported);
    sidecar.insert("target", target.toJson());
    if (variant)
        sidecar.insert("variantOf", variantOf);
    if (!writeJson(kept.sidecar, sidecar)) {
        ownership.remove(kept.master, nullptr);
        return failWith("Could not write " + kept.sidecar);
    }
    ownership.claim(kept.sidecar);

    if (!exportImage(kept.master, kept.exported, target, options, error)) {
        ownership.remove(kept.master, nullptr);
        ownership.remove(kept.sidecar, nullptr);
        return std::nullopt;
    }

    // The optional second copy, under the same name. A failure here doesn't
    // undo the keep; it's reported and the background stays in the theme.
    if (!options.extraFolder.isEmpty()) {
        const QString folder = options.extraFolder + shapeFolder;
        const QString copy = folder + "/" + QFileInfo(kept.exported).fileName();
        // An earlier copy of this version goes only if Oma Easel made it.
        QString why;
        if (variant && !variantFile(folder, base).isEmpty())
            ownership.trash(variantFile(folder, base), &why);
        if (QDir().mkpath(folder) && !QFileInfo::exists(copy) && QFile::copy(kept.exported, copy)) {
            kept.extraCopy = copy;
            ownership.claim(copy);
        } else if (error) {
            *error = "Kept, but could not copy it to " + folder + (why.isEmpty() ? QString() : ": " + why);
        }
    }
    // A name given to the candidate follows it into the theme.
    if (!variant) {
        const QString given = nameOf(candidate);
        if (!given.isEmpty())
            setName(kept.exported, given);
    }
    return kept;
}

// Lanczos keeps painterly brushwork better than AI upscalers, and WebP at
// quality 85 (the default) is visually lossless for wallpapers at a fraction
// of PNG's size. The file is written beside the target and renamed, so
// Omarchy's background cycle never sees half an image.
bool Library::exportImage(const QString &source, const QString &destination, const Target &target,
                          const ExportOptions &options, QString *error) const {
    const QString size = QString("%1x%2").arg(target.width).arg(target.height);
    const QString partial = destination + ".partial";
    // ImageMagick would write over whatever is there.
    if (QFileInfo::exists(partial) || QFileInfo(partial).isSymLink()) {
        if (error)
            *error = partial + " is in the way; move it and try again.";
        return false;
    }
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    QStringList arguments{source, "-filter", "Lanczos", "-resize", size + "^", "-gravity", "center", "-extent", size};
    if (options.format == "png")
        arguments << "-define" << "png:compression-level=9";
    else
        arguments << "-quality" << QString::number(options.quality);
    if (options.format == "webp")
        arguments << "-define" << "webp:method=6";
    if (options.format == "jpeg")
        arguments << "-sampling-factor" << "4:4:4" << "-strip";
    arguments << options.format + ":" + partial;
    process.start(m_magick, arguments);
    if (!process.waitForStarted(5000)) {
        if (error)
            *error = "Could not run ImageMagick (" + m_magick + "). Install the imagemagick package.";
        return false;
    }
    if (!process.waitForFinished(120000) || process.exitCode() != 0) {
        QFile::remove(partial);
        if (error)
            *error = "ImageMagick failed: " + QString::fromUtf8(process.readAll()).trimmed();
        return false;
    }
    // Never over a file that isn't Oma Easel's.
    Ownership ownership(m_paths.data);
    QString why;
    if (!ownership.mayWrite(destination, &why) || !ownership.remove(destination, &why)) {
        QFile::remove(partial);
        if (error)
            *error = why;
        return false;
    }
    if (!QFile::rename(partial, destination)) {
        QFile::remove(partial);
        if (error)
            *error = "Could not move the export to " + destination;
        return false;
    }
    ownership.claim(destination);
    return true;
}

QHash<QString, QString> Library::addedBackgrounds(const QString &themeSlug) const {
    QHash<QString, QString> added;
    const QDir masters(m_paths.data + "/" + themeSlug);
    for (const QString &name : masters.entryList({"*.json"}, QDir::Files)) {
        QFile file(masters.filePath(name));
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString exported = QJsonDocument::fromJson(file.readAll()).object().value("exported").toString();
        if (!exported.isEmpty())
            added.insert(exported, masters.filePath(QFileInfo(name).completeBaseName() + ".png"));
    }
    return added;
}

// Only backgrounds Oma Easel added can be removed, and they go to the trash
// rather than being deleted, so a mistake can be undone from the file manager.
bool Library::remove(const QString &exported, const QString &themeSlug, QString *error) const {
    const QHash<QString, QString> added = addedBackgrounds(themeSlug);
    if (!added.contains(exported)) {
        if (error)
            *error = QFileInfo(exported).fileName() + " wasn't added by Oma Easel, so it won't be removed.";
        return false;
    }
    const QString master = added.value(exported);
    const QString base = QFileInfo(master).completeBaseName();
    const QString masters = QFileInfo(master).absolutePath();
    Ownership ownership(m_paths.data);
    // The background itself must be Oma Easel's, as made.
    if (!ownership.owns(exported, error))
        return false;
    QStringList paths{exported, master, masters + "/" + base + ".json"};
    // Its versions for other screen shapes go with it, those Oma Easel
    // made; a file of the user's that shares the name stays.
    const QString exports = QFileInfo(exported).absolutePath();
    QStringList versions;
    for (const QString &folder : QDir(exports).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        versions << variantFile(exports + "/" + folder, base) << masters + "/" + folder + "/" + base + ".png"
                 << masters + "/" + folder + "/" + base + ".json";
    for (const QString &path : paths)
        if (!ownership.trash(path, error))
            return false;
    for (const QString &path : versions)
        if (!path.isEmpty() && QFileInfo::exists(path) && ownership.owns(path))
            ownership.trash(path, nullptr);
    return true;
}

QJsonObject Library::Kept::toJson() const {
    QJsonObject json{{"master", master}, {"sidecar", sidecar}, {"exported", exported}};
    if (!extraCopy.isEmpty())
        json.insert("extraCopy", extraCopy);
    return json;
}
