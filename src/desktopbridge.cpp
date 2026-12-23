#include "desktopbridge.h"

#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QGuiApplication>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QThread>
#include <QUrl>
#include <QtConcurrent>
#include <algorithm>

#include "library.h"
#include "ownership.h"
#include "rendererplugin.h"
#include "settings.h"
#include "themelibrary.h"
#include "thumbnails.h"

namespace {
QString stateFolder(const Paths &paths) {
    return QFileInfo(paths.currentThemeName).absolutePath();
}

QString canonical(const QString &path) {
    const QString resolved = QFileInfo(path).canonicalFilePath();
    return resolved.isEmpty() ? path : resolved;
}

// The file in `directory` named `base` with any extension.
QString fileNamed(const QString &directory, const QString &base) {
    for (const QString &name : QDir(directory).entryList({base + ".*"}, QDir::Files))
        if (QFileInfo(name).completeBaseName() == base)
            return QDir(directory).filePath(name);
    return {};
}

bool sameContents(const QString &a, const QString &b) {
    if (canonical(a) == canonical(b))
        return true;
    QFile left(a), right(b);
    if (left.size() != right.size() || !left.open(QIODevice::ReadOnly) || !right.open(QIODevice::ReadOnly))
        return false;
    while (!left.atEnd())
        if (left.read(1 << 20) != right.read(1 << 20))
            return false;
    return true;
}

QString shortName(const QString &path) {
    return QFileInfo(path).fileName();
}
} // namespace

DesktopBridge::DesktopBridge(const Paths &paths, QObject *parent) : DesktopBridge(paths, Options{}, parent) {}

DesktopBridge::DesktopBridge(const Paths &paths, const Options &options, QObject *parent)
    : QObject(parent), m_paths(paths), m_options(options) {
    m_verify.setInterval(m_options.verifyInterval);
    connect(&m_verify, &QTimer::timeout, this, &DesktopBridge::verify);
    // omarchy-theme-set rewrites theme.name; watching its folder survives
    // the file being replaced.
    const QString state = stateFolder(m_paths);
    if (QFileInfo(state).isDir())
        m_themeWatcher.addPath(state);
    connect(&m_themeWatcher, &QFileSystemWatcher::directoryChanged, this, &DesktopBridge::themeMaybeChanged);
}

DesktopBridge::~DesktopBridge() {
    if (m_previewing)
        endPreview(true);
}

QList<Monitor> DesktopBridge::monitors() const {
    return m_options.monitors ? *m_options.monitors : Screens::query(m_options.commands.hyprctl);
}

QString DesktopBridge::lastingPath(const QString &path) const {
    const QString copy = canonical(stateFolder(m_paths) + "/theme") + "/";
    const QString resolved = canonical(path);
    const QString active = ThemeLibrary(m_paths).currentSlug();
    if (!active.isEmpty() && resolved.startsWith(copy)) {
        for (const QString &base : {m_paths.userThemes, m_paths.stockThemes}) {
            const QString original = base + "/" + active + "/" + resolved.mid(copy.size());
            if (QFileInfo(original).isFile())
                return canonical(original);
        }
    }
    return resolved;
}

// Saved sets whose images are all still there.
QVariantList DesktopBridge::presentSets() const {
    QVariantList sets;
    QFile store(m_paths.data + "/sets.json");
    if (!store.open(QIODevice::ReadOnly))
        return sets;
    for (const QJsonValue &value : QJsonDocument::fromJson(store.readAll()).array()) {
        const QVariantMap set = value.toObject().toVariantMap();
        bool present = QFileInfo(QUrl(set.value("background").toString()).toLocalFile()).isFile();
        for (const QVariant &path : set.value("displays").toMap())
            present = present && QFileInfo(QUrl(path.toString()).toLocalFile()).isFile();
        if (present)
            sets << set;
    }
    return sets;
}

QVariantMap DesktopBridge::panel(const QString &requested) const {
    const ThemeLibrary library(m_paths);
    const QString current = library.currentSlug();
    const QString shown = QFileInfo(backgroundLink()).isFile() ? lastingPath(backgroundLink()) : QString();

    QVariantList themes;
    for (const QString &slug : library.slugs())
        themes << QVariantMap{{"slug", slug}, {"name", ThemeLibrary::displayName(slug)}};
    QVariantMap result{{"current", current}, {"shown", shown}, {"themes", themes}};

    QStringList wanted;
    QVariantList images;
    if (const auto theme = library.load(requested.isEmpty() ? current : requested)) {
        result.insert("theme", theme->slug);
        result.insert("themeName", theme->name);
        QHash<QString, QString> given;
        const auto names = Library(m_paths).names();
        for (auto it = names.begin(); it != names.end(); ++it)
            given.insert(canonical(it.key()), it.value());
        for (const QString &background : theme->backgrounds) {
            const QString path = canonical(background);
            QString name = given.value(path);
            if (name.isEmpty())
                name = ThemeLibrary::displayName(
                    QFileInfo(background).completeBaseName().remove(QRegularExpression("^\\d+-")).replace('_', '-'));
            images << QVariantMap{{"path", path},
                                  {"name", name},
                                  {"kind", background.startsWith(m_paths.userBackgrounds + "/") ? "saved" : "original"},
                                  {"shown", theme->slug == current && path == shown}};
            wanted << path;
        }
    }
    QVariantList sets;
    for (const QVariant &value : presentSets()) {
        const QVariantMap set = value.toMap();
        const QString slug = set.value("theme").toString();
        if (themeFolder(slug).isEmpty())
            continue;
        const QString path = canonical(QUrl(set.value("background").toString()).toLocalFile());
        sets << QVariantMap{{"name", set.value("name")}, {"theme", slug}, {"themeName", ThemeLibrary::displayName(slug)},
                            {"path", path}, {"shown", slug == current && path == shown}};
        wanted << path;
    }

    // The library's own small copies; the first time a theme is looked at
    // they are made, several at once.
    wanted.removeDuplicates();
    const QString folder = m_paths.cache + "/thumbs";
    const QStringList copies = QtConcurrent::blockingMapped<QStringList>(
        wanted, [folder](const QString &path) { return Thumbnails::cached(folder, path, 400); });
    auto withThumbs = [&](QVariantList list) {
        for (QVariant &value : list) {
            QVariantMap entry = value.toMap();
            entry.insert("thumb", copies.value(wanted.indexOf(entry.value("path").toString())));
            value = entry;
        }
        return list;
    };
    result.insert("images", withThumbs(images));
    result.insert("sets", withThumbs(sets));
    return result;
}

void DesktopBridge::applyBackground(const QString &path, const QString &requestedTheme) {
    if (m_busy)
        return;
    const QString current = ThemeLibrary(m_paths).currentSlug();
    const QString theme = requestedTheme.isEmpty() ? current : requestedTheme;
    if (theme.isEmpty() || themeFolder(theme).isEmpty())
        return fail(tr("%1 is not an installed Omarchy theme. Nothing was changed.")
                        .arg(theme.isEmpty() ? tr("No theme") : theme));
    if (!QFileInfo(path).isFile())
        return fail(tr("%1 no longer exists. Nothing was changed.").arg(path));
    if (!belongsTo(path, theme))
        return fail(tr("%1 is not one of %2's backgrounds. Nothing was changed.").arg(shortName(path), theme));
    if (m_previewing)
        endPreview(true);

    const auto &commands = m_options.commands;
    const QString background = canonical(path);
    const bool renderer = perScreen();
    QString error;
    // The theme first: switching themes picks a background of its own.
    if (theme != current && !run(commands.setTheme, {theme}, &error, 120000))
        return fail(error);
    if (renderer && (!run(commands.shell, {"-q", "background", "clearScreens"}, &error)
                     || !run(commands.shell, {"-q", "background", "rescanVersions"}, &error)))
        return fail(error);
    if (!run(commands.setBackground, {background}, &error))
        return fail(error);
    QFile::remove(markerPath());
    m_appliedTheme = theme != current ? theme : QString();
    emit applyFinished(true, finishedMessage(tr("Applied %1.").arg(shortName(background))));
}

void DesktopBridge::applySet(const QString &theme, const QString &name) {
    if (m_busy)
        return;
    for (const QVariant &value : presentSets()) {
        const QVariantMap set = value.toMap();
        if (set.value("name").toString() != name || set.value("theme").toString() != theme)
            continue;
        const QVariantMap displays = set.value("displays").toMap();
        QVariantList assignments;
        const QList<Monitor> connected = monitors();
        for (const Monitor &monitor : connected)
            if (displays.contains(monitor.name))
                assignments << QVariantMap{{"name", monitor.name}, {"path", displays.value(monitor.name)}};
        if (perScreen() && !connected.isEmpty() && assignments.size() == connected.size())
            return apply(assignments, theme);
        return applyBackground(QUrl(set.value("background").toString()).toLocalFile(), theme);
    }
    fail(tr("There is no saved set called %1 in %2. Nothing was changed.").arg(name, theme));
}

QVariantMap DesktopBridge::collect() const {
    const QString state = stateFolder(m_paths);
    const QString activeTheme = ThemeLibrary(m_paths).currentSlug();
    const QString active = activeTheme.isEmpty() ? QString("Gallery") : activeTheme;
    QVariantMap themes;
    QStringList images, origins, kinds;
    QVariantMap scenes;
    QSet<QString> seen;
    auto add = [&](const QString &path, const QString &theme, const QString &kind) {
        const QString uri = QUrl::fromLocalFile(canonical(path)).toString();
        if (seen.contains(uri))
            return;
        seen.insert(uri);
        images << uri;
        origins << theme;
        kinds << kind;
    };
    auto collectFolder = [&](const QString &folder, const QString &theme, const QString &kind) {
        QStringList found;
        QDirIterator it(folder, QDir::Files, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
        while (it.hasNext()) {
            const QString path = it.next();
            if (ThemeLibrary::isImage(path))
                found << path;
        }
        found.sort();
        for (const QString &path : found)
            add(path, theme, kind);
    };

    // "shipped" came with the theme; "theme" was added to it afterwards
    // (by Oma Easel or by hand), in Omarchy's backgrounds folder.
    // Files Oma Easel made before it kept a list of them, where its own
    // records prove it.
    Ownership(m_paths.data).adoptRecorded(m_paths.artwork);
    // Omarchy shows the active theme from a copy in its state folder, which
    // the next theme replaces; the theme's own folder is where its
    // backgrounds stay, so they are listed from there.
    auto themeFolder = [&](const QString &name) {
        for (const QString &base : {m_paths.userThemes, m_paths.stockThemes})
            if (!name.isEmpty() && QFileInfo(base + "/" + name).isDir())
                return base + "/" + name;
        return QString();
    };
    if (QFileInfo(state + "/background").isFile()) {
        const QString shown = lastingPath(state + "/background");
        add(shown, active,
            shown.startsWith(canonical(m_paths.userBackgrounds) + "/") ? "theme"
            : shown.startsWith(canonical(m_paths.artwork) + "/")      ? "generated"
                                                                       : "shipped");
    }
    // The state folder's copy only for an active theme with no folder of its own.
    QStringList folders;
    if (themeFolder(activeTheme).isEmpty())
        folders << state + "/theme";
    for (const QString &base : {m_paths.userThemes, m_paths.stockThemes})
        for (const QString &entry : QDir(base).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
            folders << base + "/" + entry;
    for (const QString &folder : folders) {
        const QString name = folder == state + "/theme" ? active : QFileInfo(folder).fileName();
        if (!QFileInfo(folder).isDir())
            continue;
        // A user overlay and the stock theme both add their backgrounds.
        if (themes.contains(name)) {
            collectFolder(folder + "/backgrounds", name, "shipped");
            continue;
        }
        QVariantMap palette;
        const auto colors = ThemeLibrary::readColors(folder + "/colors.toml");
        for (auto it = colors.begin(); it != colors.end(); ++it)
            palette.insert(it.key(), it.value());
        themes.insert(name, palette);
        collectFolder(m_paths.userBackgrounds + "/" + name, name, "theme");
        collectFolder(folder + "/backgrounds", name, "shipped");
    }
    if (themes.isEmpty() || !themes.contains(active))
        themes.insert(active, QVariantMap());
    // What Oma Easel made, by image: {backend, model, createdAt}, for the
    // badge and for Image Details. Imports aren't listed.
    QVariantMap makers;
    auto made = [&](const QString &path, const QJsonObject &record) {
        const QString backend = record.value("backend").toString();
        if (backend.isEmpty() || backend == "manual")
            return;
        makers.insert(QUrl::fromLocalFile(canonical(path)).toString(),
                      QVariantMap{{"backend", backend},
                                  {"model", record.value("model").toString()},
                                  // Records from before createdAt go by the file's date.
                                  {"createdAt", record.contains("createdAt") ? record.value("createdAt").toString()
                                                : QFileInfo(path).lastModified().toString(Qt::ISODate)}});
    };
    // The artwork library, newest generation first.
    for (const QString &theme : QDir(m_paths.artwork).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        QStringList batches = QDir(m_paths.artwork + "/" + theme).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        std::reverse(batches.begin(), batches.end());
        for (const QString &stamp : batches) {
            const QString batch = m_paths.artwork + "/" + theme + "/" + stamp;
            const QJsonObject record = Library::readBatch(batch);
            const QJsonObject imported = record.value("imports").toObject();
            for (const QString &file : QDir(batch).entryList({"candidate-*.png"}, QDir::Files, QDir::Name)) {
                add(batch + "/" + file, theme, imported.contains(file) ? "imported" : "generated");
                if (!imported.contains(file))
                    made(batch + "/" + file, record);
                if (!record.value("scene").toString().isEmpty())
                    scenes.insert(images.last(), record.value("scene").toString());
            }
        }
    }

    // Backgrounds Oma Easel added to a theme keep their record beside the
    // master; versions for other screen shapes share its name. The record
    // names the library candidate it came from: candidates never chosen
    // this way are orphans, suggested for deletion.
    QStringList chosen;
    for (const QString &theme : QDir(m_paths.data).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QDir masters(m_paths.data + "/" + theme);
        for (const QString &name : masters.entryList({"*.json"}, QDir::Files)) {
            QFile file(masters.filePath(name));
            if (!file.open(QIODevice::ReadOnly))
                continue;
            const QJsonObject record = QJsonDocument::fromJson(file.readAll()).object();
            const QString exported = record.value("exported").toString();
            if (exported.isEmpty())
                continue;
            made(exported, record);
            const QString candidate = record.value("candidate").toString();
            if (!candidate.isEmpty() && QFileInfo(candidate).isFile())
                chosen << QUrl::fromLocalFile(canonical(candidate)).toString();
            const QDir exports = QFileInfo(exported).absoluteDir();
            const QString base = QFileInfo(name).completeBaseName();
            for (const QString &shape : exports.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
                for (const QString &version : QDir(exports.filePath(shape)).entryList({base + ".*"}, QDir::Files))
                    made(exports.filePath(shape + "/" + version), record);
        }
    }

    // Names people gave images.
    QVariantMap names;
    const auto given = Library(m_paths).names();
    for (auto it = given.begin(); it != given.end(); ++it)
        names.insert(QUrl::fromLocalFile(canonical(it.key())).toString(), it.value());

    QList<Monitor> found = monitors();
    std::stable_sort(found.begin(), found.end(), [](const Monitor &a, const Monitor &b) {
        return double(a.width) * a.height / (a.scale * a.scale) > double(b.width) * b.height / (b.scale * b.scale);
    });
    QVariantList displays;
    for (const Monitor &monitor : found)
        displays << QVariantMap{{"name", monitor.name}, {"x", monitor.x}, {"y", monitor.y},
                                {"w", monitor.width / monitor.scale}, {"h", monitor.height / monitor.scale}};

    const QVariantList sets = presentSets();

    // When the last session started, so the library can tell this
    // session's images from the last one's; this launch becomes the last.
    QString previousLaunch;
    {
        QFile launches(m_paths.data + "/launches.json");
        if (launches.open(QIODevice::ReadOnly))
            previousLaunch = QJsonDocument::fromJson(launches.readAll()).object().value("last").toString();
        launches.close();
        QDir().mkpath(m_paths.data);
        // A screenshot isn't a session.
        if (qEnvironmentVariableIsEmpty("OMA_EASEL_SCREENSHOT") && launches.open(QIODevice::WriteOnly | QIODevice::Truncate))
            launches.write(QJsonDocument(QJsonObject{{"last", QDateTime::currentDateTime().toString(Qt::ISODate)}}).toJson());
    }

    // A map's keys come out sorted, so the active theme is named.
    return {{"active", active},
            {"themes", themes},
            {"sets", sets},
            {"images", images},
            {"origins", origins},
            {"kinds", kinds},
            {"scenes", scenes},
            {"makers", makers},
            {"chosen", chosen},
            {"previousLaunch", previousLaunch},
            {"names", names},
            {"reduceMotion", reduceMotion()},
            {"displays", displays},
            {"font", "qrc:/assets/fonts/Bitcount.ttf"}};
}

// GNOME's switch, which GTK and Omarchy's own apps follow, or
// OMA_EASEL_REDUCE_MOTION=1.
bool DesktopBridge::reduceMotion() const {
    if (qEnvironmentVariableIntValue("OMA_EASEL_REDUCE_MOTION"))
        return true;
    if (m_options.monitors)
        return false;
    QProcess process;
    process.start("gsettings", {"get", "org.gnome.desktop.interface", "enable-animations"});
    return process.waitForFinished(1000) && process.exitCode() == 0
           && process.readAllStandardOutput().trimmed() == "false";
}

bool DesktopBridge::owns(const QString &image) const {
    return Ownership(m_paths.data).owns(QUrl(image).isLocalFile() ? QUrl(image).toLocalFile() : image);
}

QVariantMap DesktopBridge::trash(const QString &image) {
    const QString path = canonical(QUrl(image).isLocalFile() ? QUrl(image).toLocalFile() : image);
    // Only the artwork library; theme originals and exports stay put.
    if (!path.startsWith(canonical(m_paths.artwork) + "/"))
        return {{"ok", false}, {"message", tr("Only generated and imported artwork can be moved to the trash.")}};
    // And only what Oma Easel made there.
    QString error;
    if (!Ownership(m_paths.data).trash(path, &error))
        return {{"ok", false}, {"message", error}};
    return {{"ok", true}, {"message", tr("Moved %1 to the trash.").arg(shortName(path))}};
}

QVariantList DesktopBridge::dropSets(const std::function<bool(const QJsonObject &)> &match) const {
    QFile store(m_paths.data + "/sets.json");
    if (!store.open(QIODevice::ReadOnly))
        return {};
    QJsonArray records = QJsonDocument::fromJson(store.readAll()).array();
    store.close();
    QVariantList dropped;
    for (int i = records.size() - 1; i >= 0; --i) {
        const QJsonObject record = records.at(i).toObject();
        if (!match(record))
            continue;
        dropped.prepend(QVariantMap{{"name", record.value("name").toString()}, {"theme", record.value("theme").toString()}});
        records.removeAt(i);
    }
    if (dropped.isEmpty())
        return {};
    QSaveFile out(store.fileName());
    if (!out.open(QIODevice::WriteOnly) || out.write(QJsonDocument(records).toJson()) < 0 || !out.commit())
        return {};
    return dropped;
}

QVariantMap DesktopBridge::deleteBackground(const QString &image) {
    auto failed = [](const QString &message) { return QVariantMap{{"ok", false}, {"message", message}}; };
    const QString path = canonical(QUrl(image).isLocalFile() ? QUrl(image).toLocalFile() : image);
    const QString root = canonical(m_paths.userBackgrounds) + "/";
    if (!path.startsWith(root) || !QFileInfo(path).isFile())
        return failed(tr("Only backgrounds added to a theme can be deleted; the ones it shipped with are locked."));
    QString why;
    if (!Ownership(m_paths.data).owns(path, &why))
        return failed(why);
    const QStringList parts = path.mid(root.size()).split('/');
    const QString theme = parts.value(0);
    QString error;
    // An Oma Easel export takes its master, record and versions along.
    // Like Library::remove, it is deleted where there is no trash.
    QString exported;
    if (parts.size() == 2) {
        const auto added = Library(m_paths).addedBackgrounds(theme);
        for (auto it = added.begin(); it != added.end(); ++it)
            if (canonical(it.key()) == path)
                exported = it.key();
    }
    // Anything else in the folder goes only if Oma Easel made it: a version
    // it copied there. A background the user added by hand stays.
    if (!exported.isEmpty() ? !Library(m_paths).remove(exported, theme, &error)
                            : !Ownership(m_paths.data).trash(path, &error))
        return failed(error.isEmpty() ? tr("Could not move %1 to the trash.").arg(shortName(path)) : error);
    // Sets that showed it are gone with it.
    const QString url = QUrl::fromLocalFile(path).toString();
    const QVariantList sets = dropSets([&](const QJsonObject &record) {
        if (canonical(QUrl(record.value("background").toString()).toLocalFile()) == path)
            return true;
        for (const QJsonValue &shown : record.value("displays").toObject())
            if (canonical(QUrl(shown.toString()).toLocalFile()) == path || shown.toString() == url)
                return true;
        return false;
    });
    return {{"ok", true}, {"message", tr("Moved %1 to the trash.").arg(shortName(path))}, {"sets", sets}};
}

QVariantMap DesktopBridge::deleteSet(const QString &theme, const QString &name, bool images) {
    QStringList files;
    const QVariantList sets = dropSets([&](const QJsonObject &record) {
        if (record.value("name").toString() != name || record.value("theme").toString() != theme)
            return false;
        files << record.value("background").toString();
        for (const QJsonValue &shown : record.value("displays").toObject())
            files << shown.toString();
        return true;
    });
    if (sets.isEmpty())
        return {{"ok", false}, {"message", tr("Could not delete the set %1.").arg(name)}};
    files.removeDuplicates();
    int moved = 0;
    QVariantList dropped = sets;
    if (images)
        for (const QString &file : files) {
            const QString path = canonical(QUrl(file).toLocalFile());
            // A version goes with its background.
            if (!QFileInfo(path).isFile())
                continue;
            const QVariantMap result = deleteBackground(file);
            if (result.value("ok").toBool()) {
                moved++;
                dropped += result.value("sets").toList();
            }
        }
    return {{"ok", true},
            {"message", images ? tr("Deleted the set %1 and moved %2 to the trash.")
                                     .arg(name, moved == 1 ? tr("its image") : tr("%1 images").arg(moved))
                               : tr("Deleted the set %1; its images stay in %2's backgrounds.").arg(name, theme)},
            {"sets", dropped}};
}

void DesktopBridge::copyText(const QString &text) const {
    QGuiApplication::clipboard()->setText(text);
}

QVariantMap DesktopBridge::rename(const QString &image, const QString &name) {
    const QString path = canonical(QUrl(image).isLocalFile() ? QUrl(image).toLocalFile() : image);
    const QString wanted = name.simplified();
    const Library library(m_paths);
    auto result = [&](bool ok, const QString &message, const QString &at) {
        return QVariantMap{{"ok", ok}, {"message", message}, {"image", QUrl::fromLocalFile(at).toString()},
                           {"name", ok ? wanted : library.nameOf(path)}};
    };
    const QString backgrounds = canonical(m_paths.userBackgrounds) + "/";
    const bool added = path.startsWith(backgrounds) && path.mid(backgrounds.size()).count('/') == 1;
    Ownership ownership(m_paths.data);
    if (!added && !path.startsWith(canonical(m_paths.artwork) + "/"))
        return result(false, tr("Backgrounds a theme shipped with are locked."), path);
    if (!library.setName(path, wanted))
        return result(false, tr("Could not save the name."), path);
    // Only a file Oma Easel made changes its name on disk; any other keeps
    // its file name, and only the name Oma Easel shows changes.
    if (!added || !ownership.owns(path))
        return result(true, wanted.isEmpty() ? tr("Name cleared.") : tr("Renamed to %1.").arg(wanted), path);

    // A background in a theme: its file name follows, keeping its number.
    const QFileInfo info(path);
    const QString oldBase = info.completeBaseName();
    const QString number = QRegularExpression("^\\d+-").match(oldBase).captured(0);
    const QString newBase = number + Library::slugify(wanted.isEmpty() ? oldBase.mid(number.size()) : wanted, 8);
    if (wanted.isEmpty() || newBase == oldBase)
        return result(true, wanted.isEmpty() ? tr("Name cleared.") : tr("Renamed to %1.").arg(wanted), path);
    const QString stateBackground = canonical(stateFolder(m_paths) + "/background");
    if (stateBackground == path || shown().values().contains(path))
        return result(true, tr("Renamed to %1. The file keeps its name while it's on the desktop.").arg(wanted), path);
    const QDir exports = info.absoluteDir();
    const QString target = exports.filePath(newBase + "." + info.suffix());
    if (QFileInfo::exists(target) || !fileNamed(exports.path(), newBase).isEmpty())
        return result(true, tr("Renamed to %1. %2 is taken, so the file keeps its name.").arg(wanted, newBase), path);

    // The background, its versions for other shapes, and its master and
    // record, which say where the export lives.
    QList<QPair<QString, QString>> moves{{path, target}};
    for (const QString &shape : exports.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString version = fileNamed(exports.filePath(shape), oldBase);
        if (!version.isEmpty() && ownership.owns(version))
            moves.append({version, exports.filePath(shape + "/" + newBase + "." + QFileInfo(version).suffix())});
    }
    const QString theme = exports.dirName();
    const QDir masters(m_paths.data + "/" + theme);
    QStringList records;
    for (const QString &folder : QStringList{""} + masters.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        for (const QString &extension : {".png", ".json"}) {
            const QString from = masters.filePath((folder.isEmpty() ? "" : folder + "/") + oldBase + extension);
            if (!QFileInfo::exists(from) || !ownership.owns(from))
                continue;
            const QString to = masters.filePath((folder.isEmpty() ? "" : folder + "/") + newBase + extension);
            moves.append({from, to});
            if (extension == QString(".json"))
                records << to;
        }
    QList<QPair<QString, QString>> done;
    for (const auto &move : moves) {
        if (!ownership.rename(move.first, move.second, nullptr)) {
            for (auto it = done.rbegin(); it != done.rend(); ++it)
                ownership.rename(it->second, it->first, nullptr);
            return result(true, tr("Renamed to %1, but the file couldn't be renamed.").arg(wanted), path);
        }
        done.append(move);
    }
    // Records and saved sets point at the new files.
    auto repoint = [&](QString text) {
        for (const auto &move : done) {
            text.replace(QUrl::fromLocalFile(move.first).toString(QUrl::FullyEncoded),
                         QUrl::fromLocalFile(move.second).toString(QUrl::FullyEncoded));
            text.replace(move.first, move.second);
        }
        return text;
    };
    for (const QString &file : records + QStringList{m_paths.data + "/sets.json"}) {
        QFile in(file);
        if (!in.open(QIODevice::ReadOnly))
            continue;
        const QString before = QString::fromUtf8(in.readAll());
        in.close();
        const QString after = repoint(before);
        if (after == before)
            continue;
        // A record of Oma Easel's is rewritten only while it is unchanged,
        // and stays on its list after.
        const bool record = records.contains(file);
        if (record && !ownership.owns(file))
            continue;
        QSaveFile out(file);
        if (out.open(QIODevice::WriteOnly)) {
            out.write(after.toUtf8());
            if (out.commit() && record)
                ownership.claim(file);
        }
    }
    library.moveName(path, target);
    return result(true, tr("Renamed to %1 (%2).").arg(wanted, QFileInfo(target).fileName()), target);
}

QHash<QString, QString> DesktopBridge::shown() const {
    QProcess process;
    process.start(m_options.commands.shell, {"background", "shown"});
    QHash<QString, QString> screens;
    if (!process.waitForFinished(3000) || process.exitCode() != 0)
        return screens;
    for (const QString &line : QString::fromUtf8(process.readAllStandardOutput()).split('\n')) {
        const int tab = line.indexOf('\t');
        if (tab > 0)
            screens.insert(line.left(tab), line.mid(tab + 1).trimmed());
    }
    return screens;
}

bool DesktopBridge::perScreen() const {
    return !shown().isEmpty();
}

void DesktopBridge::startRenderer() {
    auto *thread = QThread::create([this] {
        RendererPlugin::Options options;
        options.data = m_paths.data;
        const RendererPlugin::Result result = RendererPlugin::ensure(options);
        QMetaObject::invokeMethod(this, [this, result] {
            m_rendererMessage = result.message;
            if (!result.ready) {
                emit perScreenChanged();
                return;
            }
            // The shell takes a moment to load a plugin it has just been
            // told about; ask until the renderer answers.
            m_rendererChecks = 0;
            auto check = [this](auto &&self) -> void {
                if (perScreen() || ++m_rendererChecks > 20) {
                    if (!perScreen())
                        m_rendererMessage = tr("The background renderer is enabled but did not answer.");
                    emit perScreenChanged();
                    return;
                }
                QTimer::singleShot(500, this, [this, self] { self(self); });
            };
            check(check);
        });
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

bool DesktopBridge::run(const QString &command, const QStringList &arguments, QString *error, int timeout) const {
    QProcess process;
    process.start(command, arguments);
    if (!process.waitForFinished(timeout) || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
        *error = tr("Could not apply the backgrounds: %1 %2 failed. %3")
                     .arg(command, arguments.join(' '), QString::fromUtf8(process.readAllStandardError()).trimmed());
        return false;
    }
    return true;
}

void DesktopBridge::fail(const QString &message) {
    m_verify.stop();
    if (m_busy) {
        m_busy = false;
        emit busyChanged();
    }
    emit applyFinished(false, message);
}

bool DesktopBridge::resolve(const QVariantList &assignments, Plan *plan, QString *error) const {
    plan->displays = monitors();
    if (plan->displays.isEmpty()) {
        *error = tr("No connected displays were found. Nothing was changed.");
        return false;
    }
    QHash<QString, QString> given;
    for (const QVariant &value : assignments) {
        const QVariantMap entry = value.toMap();
        const QString raw = entry.value("path").toString();
        const QUrl url(raw);
        given.insert(entry.value("name").toString(), url.isLocalFile() ? url.toLocalFile() : raw);
    }
    for (const Monitor &monitor : plan->displays) {
        const QString path = given.value(monitor.name);
        if (path.isEmpty()) {
            *error = tr("Stage an image for %1 first. Nothing was changed.").arg(monitor.name);
            return false;
        }
        if (!QFileInfo(path).isFile()) {
            *error = tr("%1 no longer exists. Nothing was changed.").arg(path);
            return false;
        }
        plan->wanted.insert(monitor.name, canonical(path));
    }

    // The largest display's image becomes the background; the others show
    // versions of it.
    std::stable_sort(plan->displays.begin(), plan->displays.end(), [](const Monitor &a, const Monitor &b) {
        return double(a.width) * a.height > double(b.width) * b.height;
    });
    plan->main = plan->wanted.value(plan->displays.first().name);

    // One image per shape: the renderer picks a version by shape alone.
    for (const Target &shape : Screens::shapes(plan->displays))
        for (const QString &name : shape.monitors)
            plan->shapeOf.insert(name, shape.key());
    plan->mainShape = plan->shapeOf.value(plan->displays.first().name);
    for (const Monitor &monitor : plan->displays) {
        const QString key = plan->shapeOf.value(monitor.name);
        const QString path = plan->wanted.value(monitor.name);
        if (plan->byShape.contains(key) && plan->byShape.value(key) != path) {
            *error = tr("%1 and %2 have the same shape, so they must show the same image. Nothing was changed.")
                         .arg(plan->shapeOwner.value(key), monitor.name);
            return false;
        }
        plan->byShape.insert(key, path);
        plan->shapeOwner.insert(key, monitor.name);
    }
    return true;
}

QString DesktopBridge::themeFolder(const QString &theme) const {
    for (const QString &root : {m_paths.userThemes, m_paths.stockThemes})
        if (QFileInfo(root + "/" + theme).isDir())
            return root + "/" + theme;
    return {};
}

// Every copy that makes each shape's image a version of `background` in
// the theme, and what the renderer will then show for each shape.
bool DesktopBridge::planVersions(const Plan &plan, const QString &theme, const QString &background,
                                 QList<Copy> *copies, QHash<QString, QString> *shows, QString *error) const {
    const QString base = QFileInfo(background).completeBaseName();
    const QString userFolder = m_paths.userBackgrounds + "/" + theme;
    const QString ownFolder = themeFolder(theme) + "/backgrounds";
    for (auto it = plan.byShape.begin(); it != plan.byShape.end(); ++it) {
        const QString &path = it.value();
        if (it.key() == plan.mainShape || path == plan.main)
            continue;
        const QString existingUser = fileNamed(userFolder + "/" + it.key(), base);
        const QString existingTheme = fileNamed(ownFolder + "/" + it.key(), base);
        if (!existingUser.isEmpty() && sameContents(existingUser, path)) {
            shows->insert(it.key(), canonical(existingUser));
            continue;
        }
        if (!existingTheme.isEmpty() && sameContents(existingTheme, path)) {
            shows->insert(it.key(), canonical(existingTheme));
            continue;
        }
        if (!existingUser.isEmpty()) {
            *error = tr("%1 already has a %2 version of %3 (%4), and it is a different image. "
                        "Stage that version or remove it first. Nothing was changed.")
                         .arg(plan.shapeOwner.value(it.key()), it.key(), shortName(background), existingUser);
            return false;
        }
        copies->append({path, userFolder + "/" + it.key() + "/" + base + "." + QFileInfo(path).suffix()});
        shows->insert(it.key(), copies->last().to);
    }
    return true;
}

bool DesktopBridge::copyAll(const QList<Copy> &copies, QString *error) const {
    Ownership ownership(m_paths.data);
    for (const Copy &copy : copies) {
        // QFile::copy never replaces a file, so nothing of the user's is lost.
        if (!QDir().mkpath(QFileInfo(copy.to).absolutePath()) || !QFile::copy(copy.from, copy.to)) {
            *error = tr("Could not save %1 as %2.").arg(copy.from, copy.to);
            return false;
        }
        ownership.claim(copy.to);
    }
    return true;
}

QVariantMap DesktopBridge::saveSet(const QString &theme, const QString &name, const QVariantList &assignments,
                                   const QString &main) {
    auto failed = [](const QString &message) { return QVariantMap{{"ok", false}, {"message", message}}; };
    if (themeFolder(theme).isEmpty())
        return failed(tr("%1 is not an installed Omarchy theme. Nothing was saved.").arg(theme));
    Plan plan;
    QString error;
    if (!resolve(assignments, &plan, &error))
        return failed(error.replace("Nothing was changed.", "Nothing was saved."));

    // The background joins the theme's cycle: kept as it is when it already
    // belongs to the theme, otherwise copied in under the set's name.
    QList<Copy> copies;
    QHash<QString, QString> shows;
    QString background;
    if (belongsTo(plan.main, theme)) {
        if (planVersions(plan, theme, plan.main, &copies, &shows, &error))
            background = plan.main;
        copies.clear();
        shows.clear();
    }
    if (background.isEmpty()) {
        // A new background under the set's name, so its versions can't
        // clash with an earlier one's.
        background = exportInto(theme, plan.main, name, Screens::shapes(plan.displays).value(0), false, &error);
        if (background.isEmpty())
            return failed(error);
    }
    if (!planVersions(plan, theme, background, &copies, &shows, &error))
        return failed(error.replace("Nothing was changed.", "Nothing was saved."));
    if (!copyAll(copies, &error))
        return failed(error);
    background = canonical(background);
    for (auto it = shows.begin(); it != shows.end(); ++it)
        it.value() = canonical(it.value());

    QVariantMap displays;
    QStringList files{QUrl::fromLocalFile(background).toString()};
    for (const Monitor &monitor : plan.displays) {
        const QString shown = shows.value(plan.shapeOf.value(monitor.name), background);
        displays.insert(monitor.name, QUrl::fromLocalFile(shown).toString());
        if (!files.contains(displays.value(monitor.name).toString()))
            files << displays.value(monitor.name).toString();
    }
    QVariantMap set{{"name", name}, {"theme", theme}, {"background", files.first()}, {"displays", displays}};
    if (displays.contains(main))
        set.insert("main", displays.value(main));

    QJsonArray records;
    QFile store(m_paths.data + "/sets.json");
    if (store.open(QIODevice::ReadOnly))
        records = QJsonDocument::fromJson(store.readAll()).array();
    store.close();
    for (int i = records.size() - 1; i >= 0; --i) {
        const QJsonObject record = records.at(i).toObject();
        if (record.value("name").toString() == name && record.value("theme").toString() == theme)
            records.removeAt(i);
    }
    records.append(QJsonObject::fromVariantMap(set));
    QDir().mkpath(m_paths.data);
    if (!store.open(QIODevice::WriteOnly | QIODevice::Truncate)
        || store.write(QJsonDocument(records).toJson()) < 0)
        return failed(tr("The images were saved to %1, but the set could not be recorded in %2.")
                          .arg(theme, store.fileName()));
    return {{"ok", true},
            {"message", tr("Saved %1 to %2's backgrounds.").arg(name, theme)},
            {"set", set},
            {"files", files}};
}

void DesktopBridge::apply(const QVariantList &assignments, const QString &requestedTheme) {
    if (m_busy)
        return;
    Plan plan;
    QString error;
    if (!resolve(assignments, &plan, &error))
        return fail(error);
    const QString current = ThemeLibrary(m_paths).currentSlug();
    const QString theme = requestedTheme.isEmpty() ? current : requestedTheme;
    if (theme.isEmpty() || themeFolder(theme).isEmpty())
        return fail(tr("%1 is not an installed Omarchy theme. Nothing was changed.")
                        .arg(theme.isEmpty() ? tr("No theme") : theme));
    QSet<QString> distinct;
    for (const Monitor &monitor : plan.displays)
        distinct.insert(plan.wanted.value(monitor.name));
    const bool renderer = perScreen();
    if (distinct.size() > 1 && !renderer)
        return fail(tr("Showing a different image on each display needs the Oma Easel background renderer, "
                       "which is not running. Nothing was changed."));

    // A preview gives way to the real thing.
    if (m_previewing)
        endPreview(true);

    // Artwork that isn't one of the theme's backgrounds is exported into it
    // first; applying it again reuses that export. A new export has a new
    // name, so its versions can't clash below.
    if (!belongsTo(plan.main, theme)) {
        const QString original = plan.main;
        const QString exported =
            exportInto(theme, original, QString(), Screens::shapes(plan.displays).value(0), true, &error);
        if (exported.isEmpty())
            return fail(error + " " + tr("Nothing was changed."));
        plan.main = canonical(exported);
        for (auto it = plan.byShape.begin(); it != plan.byShape.end(); ++it)
            if (it.value() == original)
                it.value() = plan.main;
    }

    // Plan every copy before changing anything else.
    QList<Copy> copies;
    QHash<QString, QString> shows;
    if (!planVersions(plan, theme, plan.main, &copies, &shows, &error))
        return fail(error);

    m_busy = true;
    emit busyChanged();
    if (!copyAll(copies, &error))
        return fail(error + " " + tr("The background was not changed."));
    for (auto it = shows.begin(); it != shows.end(); ++it)
        it.value() = canonical(it.value());

    const auto &commands = m_options.commands;
    // The theme first: switching themes picks a background of its own.
    if (theme != current && !run(commands.setTheme, {theme}, &error, 120000))
        return fail(error);
    if (renderer && (!run(commands.shell, {"-q", "background", "clearScreens"}, &error)
                     || !run(commands.shell, {"-q", "background", "rescanVersions"}, &error)))
        return fail(error);
    if (!run(commands.setBackground, {plan.main}, &error))
        return fail(error);
    // Nor may a preview in another Oma Easel process undo this.
    QFile::remove(markerPath());
    // A replaced version keeps its path, so force a fresh decode.
    if (renderer && !run(commands.shell, {"-q", "background", "setInstant", plan.main}, &error))
        return fail(error);

    m_appliedTheme = theme != current ? theme : QString();
    if (!renderer) {
        m_busy = false;
        emit busyChanged();
        emit applyFinished(true, finishedMessage(tr("Applied %1.").arg(shortName(plan.main))));
        return;
    }
    m_expected.clear();
    for (const Monitor &monitor : plan.displays)
        m_expected.insert(monitor.name, shows.value(plan.shapeOf.value(monitor.name), plan.main));
    m_attempts = 0;
    m_verify.start();
}

// Whether `path` is already one of `theme`'s backgrounds or their versions.
bool DesktopBridge::belongsTo(const QString &path, const QString &theme) const {
    const QString parent = QFileInfo(canonical(path)).absolutePath();
    for (const QString &folder : {m_paths.userBackgrounds + "/" + theme, themeFolder(theme) + "/backgrounds"}) {
        const QString root = canonical(folder);
        if (!QFileInfo(root).isDir())
            continue;
        if (parent == root || QFileInfo(parent).absolutePath() == root)
            return true;
    }
    return false;
}

QString DesktopBridge::exportInto(const QString &theme, const QString &path, const QString &name, const Target &shape,
                                  bool reuse, QString *error) const {
    const QString source = canonical(path);
    const auto info = ThemeLibrary(m_paths).load(theme);
    if (!info) {
        *error = tr("%1 is not an installed Omarchy theme.").arg(theme);
        return {};
    }
    const Library library(m_paths);
    if (reuse) {
        // Exports record the image they came from.
        const QDir masters(m_paths.data + "/" + info->slug);
        for (const QString &file : masters.entryList({"*.json"}, QDir::Files)) {
            QFile sidecar(masters.filePath(file));
            if (!sidecar.open(QIODevice::ReadOnly))
                continue;
            const QJsonObject record = QJsonDocument::fromJson(sidecar.readAll()).object();
            const QString exported = record.value("exported").toString();
            if (!record.contains("variantOf") && canonical(record.value("candidate").toString()) == source
                && QFileInfo(exported).isFile())
                return exported;
        }
    }
    // Library artwork is named from its scene; anything else keeps its
    // own name, less a number another theme gave it.
    QString title = name;
    if (title.isEmpty() && !QFileInfo(QFileInfo(source).absolutePath() + "/batch.json").isFile())
        title = QFileInfo(source).completeBaseName().remove(QRegularExpression("^\\d+-"));
    ExportOptions options;
    if (m_settings) {
        options.format = m_settings->exportFormat();
        options.quality = m_settings->exportQuality();
        options.extraFolder = m_settings->extraExportFolder(info->slug);
    }
    QString problem;
    const auto kept = library.keep(source, *info, shape, title, &problem, options);
    if (!kept) {
        *error = tr("Could not export %1 into %2: %3").arg(shortName(source), theme, problem);
        return {};
    }
    return kept->exported;
}

QString DesktopBridge::backgroundLink() const {
    return stateFolder(m_paths) + "/background";
}

void DesktopBridge::preview(const QVariantList &assignments) {
    if (m_busy)
        return;
    Plan plan;
    QString error;
    if (!resolve(assignments, &plan, &error)) {
        emit previewFinished(false, error);
        return;
    }
    QSet<QString> distinct;
    for (const Monitor &monitor : plan.displays)
        distinct.insert(plan.wanted.value(monitor.name));
    const bool renderer = perScreen();
    if (distinct.size() > 1 && !renderer) {
        emit previewFinished(false, tr("Previewing a different image on each display needs the Oma Easel background "
                                       "renderer, which is not running."));
        return;
    }
    // The first preview records what to go back to; later ones replace
    // only what is shown.
    if (!m_previewing) {
        QJsonObject shownBefore;
        const auto screens = shown();
        for (auto it = screens.begin(); it != screens.end(); ++it)
            shownBefore.insert(it.key(), it.value());
        const QJsonObject before{{"theme", ThemeLibrary(m_paths).currentSlug()},
                                 {"background", QFileInfo(backgroundLink()).symLinkTarget()},
                                 {"shown", shownBefore}};
        QDir().mkpath(m_paths.data);
        QSaveFile marker(markerPath());
        if (!marker.open(QIODevice::WriteOnly) || marker.write(QJsonDocument(before).toJson()) < 0 || !marker.commit()) {
            emit previewFinished(false, tr("Could not record the current desktop in %1, so nothing was previewed.")
                                            .arg(markerPath()));
            return;
        }
        m_previewTheme = before.value("theme").toString();
    }
    const auto &commands = m_options.commands;
    bool ok = true;
    if (renderer) {
        for (const Monitor &monitor : plan.displays)
            ok = ok && run(commands.shell, {"-q", "background", "setScreen", monitor.name, plan.wanted.value(monitor.name)}, &error);
    } else {
        ok = run(commands.setBackground, {plan.main}, &error);
    }
    if (!m_previewing) {
        m_previewing = true;
        emit previewingChanged();
    }
    if (!ok) {
        endPreview(true);
        emit previewFinished(false, error);
        return;
    }
    emit previewFinished(true, tr("Previewing. Apply keeps it; Revert puts the desktop back."));
}

// Back to `before`: per-screen images drop, and the background returns
// when `background` is set and it changed.
void DesktopBridge::restore(const QJsonObject &before, bool background) {
    const auto &commands = m_options.commands;
    QString ignored;
    const QString was = before.value("background").toString();
    if (background && !was.isEmpty() && QFileInfo(was).isFile() && QFileInfo(backgroundLink()).symLinkTarget() != was)
        run(commands.setBackground, {was}, &ignored);
    if (!perScreen())
        return;
    run(commands.shell, {"-q", "background", "clearScreens"}, &ignored);
    if (!background)
        return;
    // A display that showed an image for this session only gets it back.
    const auto now = shown();
    const QJsonObject screens = before.value("shown").toObject();
    for (auto it = screens.begin(); it != screens.end(); ++it)
        if (canonical(now.value(it.key())) != canonical(it.value().toString()) && QFileInfo(it.value().toString()).isFile())
            run(commands.shell, {"-q", "background", "setScreen", it.key(), it.value().toString()}, &ignored);
}

void DesktopBridge::endPreview(bool background) {
    QFile marker(markerPath());
    QJsonObject before;
    if (marker.open(QIODevice::ReadOnly))
        before = QJsonDocument::fromJson(marker.readAll()).object();
    marker.close();
    restore(before, background);
    QFile::remove(markerPath());
    if (m_previewing) {
        m_previewing = false;
        emit previewingChanged();
    }
}

void DesktopBridge::revert() {
    if (!m_previewing)
        return;
    endPreview(true);
    emit previewFinished(true, tr("Reverted to the applied set."));
}

// A new system theme brings its own background, so a preview only drops
// its per-screen images and leaves the new theme's background alone.
void DesktopBridge::themeMaybeChanged() {
    const QString state = stateFolder(m_paths);
    if (!m_themeWatcher.directories().contains(state) && QFileInfo(state).isDir())
        m_themeWatcher.addPath(state);
    if (!m_previewing || m_busy || ThemeLibrary(m_paths).currentSlug() == m_previewTheme)
        return;
    endPreview(false);
    emit previewFinished(true, tr("The system theme changed, so the preview ended."));
}

bool DesktopBridge::recover() {
    QFile marker(markerPath());
    if (!marker.open(QIODevice::ReadOnly))
        return false;
    const QJsonObject before = QJsonDocument::fromJson(marker.readAll()).object();
    marker.close();
    // The background goes back only if the theme is still the one it
    // belonged to.
    restore(before, before.value("theme").toString() == ThemeLibrary(m_paths).currentSlug());
    QFile::remove(markerPath());
    return true;
}

QString DesktopBridge::finishedMessage(const QString &message) const {
    return m_appliedTheme.isEmpty() ? message : tr("Switched to %1. %2").arg(m_appliedTheme, message);
}

// Waits until the renderer shows every display its image. A display that
// still shows something else, such as a theme's own version, gets its image
// directly; that lasts until the shell restarts.
void DesktopBridge::verify() {
    const auto screens = shown();
    QStringList wrong;
    for (auto it = m_expected.begin(); it != m_expected.end(); ++it)
        if (canonical(screens.value(it.key())) != it.value())
            wrong << it.key();
    if (!wrong.isEmpty() && ++m_attempts < m_options.verifyAttempts)
        return;
    m_verify.stop();
    m_busy = false;
    emit busyChanged();
    if (wrong.isEmpty()) {
        emit applyFinished(true, finishedMessage(tr("Applied to %n display(s).", nullptr, int(m_expected.size()))));
        return;
    }
    wrong.sort();
    for (const QString &name : wrong) {
        QString ignored;
        run(m_options.commands.shell, {"-q", "background", "setScreen", name, m_expected.value(name)}, &ignored);
    }
    emit applyFinished(true, finishedMessage(tr("Applied. %1 kept showing a saved version, so its image is set for this session only.")
                                                 .arg(wrong.join(", "))));
}
