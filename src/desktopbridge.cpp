#include "desktopbridge.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSet>
#include <QUrl>
#include <algorithm>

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

    return {{"themes", themes},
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

bool DesktopBridge::run(const QString &command, const QStringList &arguments, QString *error) const {
    QProcess process;
    process.start(command, arguments);
    if (!process.waitForFinished(10000) || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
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

void DesktopBridge::apply(const QVariantList &assignments) {
    if (m_busy)
        return;

    QList<Monitor> displays = monitors();
    if (displays.isEmpty())
        return fail(tr("No connected displays were found. Nothing was changed."));
    QHash<QString, QString> wanted;
    for (const QVariant &value : assignments) {
        const QVariantMap entry = value.toMap();
        const QString raw = entry.value("path").toString();
        const QUrl url(raw);
        wanted.insert(entry.value("name").toString(), url.isLocalFile() ? url.toLocalFile() : raw);
    }
    for (const Monitor &monitor : displays) {
        const QString path = wanted.value(monitor.name);
        if (path.isEmpty())
            return fail(tr("Stage an image for %1 before applying. Nothing was changed.").arg(monitor.name));
        if (!QFileInfo(path).isFile())
            return fail(tr("%1 no longer exists. Nothing was changed.").arg(path));
        wanted.insert(monitor.name, canonical(path));
    }

    // The largest display's image becomes the background; the others show
    // versions of it.
    std::stable_sort(displays.begin(), displays.end(), [](const Monitor &a, const Monitor &b) {
        return double(a.width) * a.height > double(b.width) * b.height;
    });
    const QString main = wanted.value(displays.first().name);
    QSet<QString> distinct;
    for (const Monitor &monitor : displays)
        distinct.insert(wanted.value(monitor.name));
    const bool renderer = perScreen();
    if (distinct.size() > 1 && !renderer)
        return fail(tr("Showing a different image on each display needs the Oma Easel background renderer, "
                       "which is not running. Nothing was changed."));

    // One image per shape: the renderer picks a version by shape alone.
    QHash<QString, QString> shapeOf;
    for (const Target &shape : Screens::shapes(displays))
        for (const QString &name : shape.monitors)
            shapeOf.insert(name, shape.key());
    QHash<QString, QString> byShape;
    QHash<QString, QString> shapeOwner;
    for (const Monitor &monitor : displays) {
        const QString key = shapeOf.value(monitor.name);
        const QString path = wanted.value(monitor.name);
        if (byShape.contains(key) && byShape.value(key) != path)
            return fail(tr("%1 and %2 have the same shape, so they must show the same image. Nothing was changed.")
                            .arg(shapeOwner.value(key), monitor.name));
        byShape.insert(key, path);
        shapeOwner.insert(key, monitor.name);
    }

    // Plan every copy before changing anything.
    const QString slug = ThemeLibrary(m_paths).currentSlug();
    const QString base = QFileInfo(main).completeBaseName();
    const QString userFolder = m_paths.userBackgrounds + "/" + slug;
    const QString themeFolder = stateFolder(m_paths) + "/theme/backgrounds";
    struct Copy { QString from, to; };
    QList<Copy> copies;
    // What the renderer will show for each shape: the background, or the
    // version that holds the shape's image.
    QHash<QString, QString> shows;
    const QString mainShape = shapeOf.value(displays.first().name);
    for (auto it = byShape.begin(); it != byShape.end(); ++it) {
        const QString &path = it.value();
        if (it.key() == mainShape || path == main)
            continue;
        if (slug.isEmpty())
            return fail(tr("No Omarchy theme is in use, so there is nowhere to save versions. Nothing was changed."));
        const QString existingUser = fileNamed(userFolder + "/" + it.key(), base);
        const QString existingTheme = fileNamed(themeFolder + "/" + it.key(), base);
        if (!existingUser.isEmpty() && sameContents(existingUser, path)) {
            shows.insert(it.key(), canonical(existingUser));
            continue;
        }
        if (!existingTheme.isEmpty() && sameContents(existingTheme, path)) {
            shows.insert(it.key(), canonical(existingTheme));
            continue;
        }
        if (!existingUser.isEmpty())
            return fail(tr("%1 already has a %2 version of %3 (%4), and it is a different image. "
                           "Stage that version or remove it first. Nothing was changed.")
                            .arg(shapeOwner.value(it.key()), it.key(), shortName(main), existingUser));
        copies.append({path, userFolder + "/" + it.key() + "/" + base + "." + QFileInfo(path).suffix()});
        shows.insert(it.key(), copies.last().to);
    }

    m_busy = true;
    emit busyChanged();
    for (const Copy &copy : copies) {
        if (!QDir().mkpath(QFileInfo(copy.to).absolutePath()) || !QFile::copy(copy.from, copy.to))
            return fail(tr("Could not save %1 as %2. The background was not changed.").arg(copy.from, copy.to));
    }
    for (auto it = shows.begin(); it != shows.end(); ++it)
        it.value() = canonical(it.value());

    QString error;
    const auto &commands = m_options.commands;
    if (renderer && (!run(commands.shell, {"-q", "background", "clearScreens"}, &error)
                     || !run(commands.shell, {"-q", "background", "rescanVersions"}, &error)))
        return fail(error);
    if (!run(commands.setBackground, {main}, &error))
        return fail(error);
    // A replaced version keeps its path, so force a fresh decode.
    if (renderer && !run(commands.shell, {"-q", "background", "setInstant", main}, &error))
        return fail(error);

    if (!renderer) {
        m_busy = false;
        emit busyChanged();
        emit applyFinished(true, tr("Applied %1.").arg(shortName(main)));
        return;
    }
    m_expected.clear();
    for (const Monitor &monitor : displays)
        m_expected.insert(monitor.name, shows.value(shapeOf.value(monitor.name), main));
    m_attempts = 0;
    m_verify.start();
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
        emit applyFinished(true, tr("Applied to %n display(s).", nullptr, int(m_expected.size())));
        return;
    }
    wrong.sort();
    for (const QString &name : wrong) {
        QString ignored;
        run(m_options.commands.shell, {"-q", "background", "setScreen", name, m_expected.value(name)}, &ignored);
    }
    emit applyFinished(true, tr("Applied. %1 kept showing a saved version, so its image is set for this session only.")
                                 .arg(wrong.join(", ")));
}
