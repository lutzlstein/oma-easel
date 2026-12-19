#include "desktopbridge.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSet>
#include <QUrl>
#include <algorithm>

#include "library.h"
#include "themelibrary.h"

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
}

QList<Monitor> DesktopBridge::monitors() const {
    return m_options.monitors ? *m_options.monitors : Screens::query(m_options.commands.hyprctl);
}

QVariantMap DesktopBridge::collect() const {
    const QString state = stateFolder(m_paths);
    const QString activeTheme = ThemeLibrary(m_paths).currentSlug();
    const QString active = activeTheme.isEmpty() ? QString("Gallery") : activeTheme;
    QVariantMap themes;
    QStringList images, origins;
    QSet<QString> seen;
    auto add = [&](const QString &path, const QString &theme) {
        const QString uri = QUrl::fromLocalFile(canonical(path)).toString();
        if (seen.contains(uri))
            return;
        seen.insert(uri);
        images << uri;
        origins << theme;
    };
    auto collectFolder = [&](const QString &folder, const QString &theme) {
        QStringList found;
        QDirIterator it(folder, QDir::Files, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
        while (it.hasNext()) {
            const QString path = it.next();
            if (ThemeLibrary::isImage(path))
                found << path;
        }
        found.sort();
        for (const QString &path : found)
            add(path, theme);
    };

    if (QFileInfo(state + "/background").isFile())
        add(state + "/background", active);
    QStringList folders{state + "/theme"};
    for (const QString &base : {m_paths.userThemes, m_paths.stockThemes})
        for (const QString &entry : QDir(base).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
            folders << base + "/" + entry;
    for (const QString &folder : folders) {
        const QString name = folder == state + "/theme" ? active : QFileInfo(folder).fileName();
        if (themes.contains(name) || !QFileInfo(folder).isDir())
            continue;
        QVariantMap palette;
        const auto colors = ThemeLibrary::readColors(folder + "/colors.toml");
        for (auto it = colors.begin(); it != colors.end(); ++it)
            palette.insert(it.key(), it.value());
        themes.insert(name, palette);
        collectFolder(m_paths.userBackgrounds + "/" + name, name);
        collectFolder(folder + "/backgrounds", name);
    }
    if (themes.isEmpty() || !themes.contains(active))
        themes.insert(active, QVariantMap());

    QList<Monitor> found = monitors();
    std::stable_sort(found.begin(), found.end(), [](const Monitor &a, const Monitor &b) {
        return double(a.width) * a.height / (a.scale * a.scale) > double(b.width) * b.height / (b.scale * b.scale);
    });
    QVariantList displays;
    for (const Monitor &monitor : found)
        displays << QVariantMap{{"name", monitor.name}, {"x", monitor.x}, {"y", monitor.y},
                                {"w", monitor.width / monitor.scale}, {"h", monitor.height / monitor.scale}};

    // Saved sets whose images are all still there.
    QVariantList sets;
    QFile store(m_paths.data + "/sets.json");
    if (store.open(QIODevice::ReadOnly))
        for (const QJsonValue &value : QJsonDocument::fromJson(store.readAll()).array()) {
            const QVariantMap set = value.toObject().toVariantMap();
            bool present = QFileInfo(QUrl(set.value("background").toString()).toLocalFile()).isFile();
            for (const QVariant &path : set.value("displays").toMap())
                present = present && QFileInfo(QUrl(path.toString()).toLocalFile()).isFile();
            if (present)
                sets << set;
        }

    // A map's keys come out sorted, so the active theme is named.
    return {{"active", active},
            {"themes", themes},
            {"sets", sets},
            {"images", images},
            {"origins", origins},
            {"displays", displays},
            {"font", "qrc:/assets/fonts/Bitcount.ttf"},
            {"original", "qrc:/assets/logo.png"}};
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
    for (const Copy &copy : copies)
        if (!QDir().mkpath(QFileInfo(copy.to).absolutePath()) || !QFile::copy(copy.from, copy.to)) {
            *error = tr("Could not save %1 as %2.").arg(copy.from, copy.to);
            return false;
        }
    return true;
}

QVariantMap DesktopBridge::saveSet(const QString &theme, const QString &name, const QVariantList &assignments) {
    auto failed = [](const QString &message) { return QVariantMap{{"ok", false}, {"message", message}}; };
    if (themeFolder(theme).isEmpty())
        return failed(tr("%1 is not an installed Omarchy theme. Nothing was saved.").arg(theme));
    Plan plan;
    QString error;
    if (!resolve(assignments, &plan, &error))
        return failed(error.replace("Nothing was changed.", "Nothing was saved."));

    // The background joins the theme's cycle: kept as it is when it already
    // belongs to the theme, otherwise copied in under the set's name.
    const QString userFolder = m_paths.userBackgrounds + "/" + theme;
    const QString ownFolder = themeFolder(theme) + "/backgrounds";
    const QString parent = QFileInfo(plan.main).absolutePath();
    QList<Copy> copies;
    QHash<QString, QString> shows;
    QString background;
    if (parent == canonical(userFolder) || parent == canonical(ownFolder)) {
        if (planVersions(plan, theme, plan.main, &copies, &shows, &error))
            background = plan.main;
        copies.clear();
        shows.clear();
    }
    if (background.isEmpty()) {
        QStringList existing;
        for (const QString &folder : {userFolder, ownFolder})
            for (const QString &file : QDir(folder).entryList(QDir::Files))
                existing << file;
        background = userFolder + "/" + QString::number(Library::nextNumber(existing)) + "-"
                     + Library::slugify(name) + "." + QFileInfo(plan.main).suffix();
        copies.append({plan.main, background});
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
    const QVariantMap set{{"name", name}, {"theme", theme}, {"background", files.first()}, {"displays", displays}};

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

    // Plan every copy before changing anything.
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
