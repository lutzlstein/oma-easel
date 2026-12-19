#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <optional>

#include "paths.h"
#include "screens.h"

// What the dashboard reads from the desktop, and the one thing it changes:
// the background each display shows.
//
// Applying a set makes the largest display's image the Omarchy background.
// Another display that should show a different image gets it as a version
// of that background, a copy in the theme's user background folder named
// for its shape (9x16/<background name>), which the Oma Easel renderer shows
// on screens of that shape. An existing different version is never replaced.
class DesktopBridge : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool perScreen READ perScreen CONSTANT)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)

public:
    struct Commands {
        QString hyprctl = "hyprctl";
        QString setBackground = "omarchy-theme-bg-set";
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
    bool perScreen() const;
    bool busy() const { return m_busy; }

    // `assignments` lists {name, path} per display; a path may be a file
    // URL. Finishes with applyFinished, also when nothing was changed.
    Q_INVOKABLE void apply(const QVariantList &assignments);

signals:
    void busyChanged();
    void applyFinished(bool ok, const QString &message);

private:
    QList<Monitor> monitors() const;
    QHash<QString, QString> shown() const;
    bool run(const QString &command, const QStringList &arguments, QString *error) const;
    void fail(const QString &message);
    void verify();

    Paths m_paths;
    Options m_options;
    bool m_busy = false;
    QHash<QString, QString> m_expected;   // display name -> canonical path
    int m_attempts = 0;
    QTimer m_verify;
};
