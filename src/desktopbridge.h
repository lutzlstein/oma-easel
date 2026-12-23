#pragma once

#include <functional>

#include <QFileSystemWatcher>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <optional>

#include "paths.h"
#include "screens.h"

class Settings;

// What the dashboard reads from the desktop, and the one thing it changes:
// the background each display shows.
//
// Applying a set makes the largest display's image the Omarchy background.
// Another display that should show a different image gets it as a version
// of that background, a copy in the theme's user background folder named
// for its shape (9x16/<background name>), which the Oma Easel renderer shows
// on screens of that shape. An existing different version is never replaced.
// Artwork from the library, or from another theme, is exported into the
// theme first, in the format chosen in Settings.
//
// Previewing shows a set on the desktop without saving anything. It lasts
// until Revert, Apply, a system theme change or the window closing; all but
// Apply put back what the desktop showed before. A marker file records that
// state, so a crash mid-preview is undone at the next launch.
class DesktopBridge : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool perScreen READ perScreen NOTIFY perScreenChanged)
    Q_PROPERTY(QString rendererMessage READ rendererMessage NOTIFY perScreenChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool previewing READ previewing NOTIFY previewingChanged)

public:
    struct Commands {
        QString hyprctl = "hyprctl";
        QString setBackground = "omarchy-theme-bg-set";
        QString setTheme = "omarchy-theme-set";
        QString shell = "omarchy-shell";
    };
    struct Options {
        Commands commands;
        // For tests: the monitors to use instead of asking Hyprland.
        std::optional<QList<Monitor>> monitors;
        // How long to wait for the renderer to show the new set.
        int verifyInterval = 300;
        int verifyAttempts = 12;
    };

    explicit DesktopBridge(const Paths &paths, QObject *parent = nullptr);
    DesktopBridge(const Paths &paths, const Options &options, QObject *parent = nullptr);

    // Themes, images, origins and displays, in the shape the dashboard
    // has always read them.
    QVariantMap collect() const;
    // One theme's backgrounds, and every saved set, for the bar widget's
    // panel: {current, theme, themeName, shown, themes, images, sets}, with
    // local paths and small copies ("thumb") ready to show. Unlike collect()
    // it isn't a launch: it records nothing. No theme means the current one.
    QVariantMap panel(const QString &theme = QString()) const;
    bool perScreen() const;
    QString rendererMessage() const { return m_rendererMessage; }
    // Installs or updates the bundled background renderer plugin and enables
    // it, off the GUI thread, then announces perScreenChanged once the
    // renderer answers. Called at launch.
    void startRenderer();
    bool busy() const { return m_busy; }
    bool previewing() const { return m_previewing; }
    // Export format, quality and extra folder come from here; without it,
    // the defaults.
    void setSettings(Settings *settings) { m_settings = settings; }
    // Puts back what the desktop showed before a preview that never ended,
    // such as one interrupted by a crash. Returns whether there was one.
    bool recover();
    ~DesktopBridge() override;

    // `assignments` lists {name, path} per display; a path may be a file
    // URL. Switches to `theme` first when it is not the current theme, and
    // saves versions in that theme. Finishes with applyFinished, also when
    // nothing was changed.
    Q_INVOKABLE void apply(const QVariantList &assignments, const QString &theme = QString());
    // Makes `path`, one of `theme`'s backgrounds, the desktop background,
    // switching to the theme first when needed. Each display shows its
    // version of it, as when Omarchy's background cycle reaches it. Copies
    // nothing. Finishes with applyFinished.
    void applyBackground(const QString &path, const QString &theme);
    // Applies a saved set to the displays connected now: as apply() does when
    // it has an image for each of them, else its background with versions.
    void applySet(const QString &theme, const QString &name);
    // Saves the set as one of the theme's backgrounds, with a version for
    // each other shape, so the theme's background cycle shows the whole set.
    // Returns {ok, message, set, files}; the set is also recorded for the
    // next start.
    // `main`, when given, names the display showing the set's main image
    // (a companion set's): the record keeps it as "main".
    Q_INVOKABLE QVariantMap saveSet(const QString &theme, const QString &name, const QVariantList &assignments,
                                    const QString &main = {});
    // Shows `assignments` on the desktop until revert() or apply(). Nothing
    // is copied into any theme. Finishes with previewFinished.
    Q_INVOKABLE void preview(const QVariantList &assignments);
    // Ends a preview and restores what the desktop showed before it.
    Q_INVOKABLE void revert();
    // Moves generated or imported artwork to the trash; anything else is
    // refused. Returns {ok, message}.
    // Whether Oma Easel made `image` and it is unchanged: only then may it
    // delete or rename it.
    Q_INVOKABLE bool owns(const QString &image) const;
    Q_INVOKABLE QVariantMap trash(const QString &image);
    // Moves a background that was added to a theme (not one it shipped
    // with) to the trash: an Oma Easel export with its master, record and
    // versions. Saved sets that show it go too. Returns {ok, message, sets
    // (the dropped sets, as {name, theme})}.
    Q_INVOKABLE QVariantMap deleteBackground(const QString &image);
    // Forgets a saved set; with `images`, its backgrounds go to the trash
    // too, as deleteBackground does, but none the theme shipped with.
    // Returns {ok, message, sets}.
    Q_INVOKABLE QVariantMap deleteSet(const QString &theme, const QString &name, bool images);
    // Gives an image a human name. A background added to a theme also takes
    // it as its file name ("7-golden-canyons.webp"), versions and master
    // included, unless it's on the desktop right now; library artwork keeps
    // its file and is exported under the name. Shipped backgrounds are
    // locked. Returns {ok, message, image (its URL now), name}.
    Q_INVOKABLE QVariantMap rename(const QString &image, const QString &name);
    Q_INVOKABLE void copyText(const QString &text) const;

private:
    // Drops saved sets that match; returns them as {name, theme}.
    QVariantList dropSets(const std::function<bool(const QJsonObject &)> &match) const;

signals:
    void perScreenChanged();
    void busyChanged();
    void applyFinished(bool ok, const QString &message);
    void previewingChanged();
    void previewFinished(bool ok, const QString &message);

private:
    struct Plan {
        QList<Monitor> displays;           // largest first
        QHash<QString, QString> wanted;    // display -> canonical image
        QHash<QString, QString> shapeOf;   // display -> shape key
        QHash<QString, QString> byShape;   // shape key -> image
        QHash<QString, QString> shapeOwner;
        QString main;
        QString mainShape;
    };
    struct Copy { QString from, to; };
    bool resolve(const QVariantList &assignments, Plan *plan, QString *error) const;
    QString themeFolder(const QString &theme) const;
    bool belongsTo(const QString &path, const QString &theme) const;
    // `path` as one of `theme`'s backgrounds: itself when it is one, an
    // earlier export of it, or else a new export named `name`.
    QString exportInto(const QString &theme, const QString &path, const QString &name, const Target &shape,
                       bool reuse, QString *error) const;
    QString backgroundLink() const;
    // The theme's own file for one in Omarchy's copy of the active theme,
    // which the next theme replaces; any other path, resolved.
    QString lastingPath(const QString &path) const;
    QVariantList presentSets() const;
    bool reduceMotion() const;
    QString markerPath() const { return m_paths.data + "/preview.json"; }
    void restore(const QJsonObject &before, bool background);
    void endPreview(bool background);
    void themeMaybeChanged();
    bool planVersions(const Plan &plan, const QString &theme, const QString &background, QList<Copy> *copies,
                      QHash<QString, QString> *shows, QString *error) const;
    bool copyAll(const QList<Copy> &copies, QString *error) const;
    QString finishedMessage(const QString &message) const;
    QList<Monitor> monitors() const;
    QHash<QString, QString> shown() const;
    bool run(const QString &command, const QStringList &arguments, QString *error, int timeout = 10000) const;
    void fail(const QString &message);
    void verify();

    Paths m_paths;
    Options m_options;
    bool m_busy = false;
    QHash<QString, QString> m_expected;   // display name -> canonical path
    int m_attempts = 0;
    QString m_appliedTheme;
    QTimer m_verify;
    Settings *m_settings = nullptr;
    bool m_previewing = false;
    QString m_rendererMessage;
    int m_rendererChecks = 0;
    QString m_previewTheme;
    QFileSystemWatcher m_themeWatcher;
};
