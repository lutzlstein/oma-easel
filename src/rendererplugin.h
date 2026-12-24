#pragma once

#include <QString>
#include <QStringList>

// The Omarchy shell plugin that ships with Oma Easel: the bar widget and the
// per-screen background renderer. The package puts a copy in
// /usr/share/oma-easel/plugin, or in share/oma-easel/plugin beside the app's
// bin/ when an app store unpacks it elsewhere; each launch makes sure the user's
// plugin folder holds that copy and that the plugin is enabled, so an update of
// the app updates the renderer too. A git checkout there, from `omarchy plugin
// add`, is only enabled: `omarchy plugin update` updates it.
class RendererPlugin {
public:
    static constexpr const char *id = "io.github.lutzlstein.oma-easel";

    struct Commands {
        QString omarchy = "omarchy";
        QString shell = "omarchy-shell";
    };
    struct Options {
        QString bundled;    // the shipped plugin folder; found when empty
        QString installed;  // ~/.config/omarchy/plugins/<id> when empty
        QString data;       // Oma Easel's data folder, for the list of files it made

        Commands commands;
    };

    struct Result {
        bool ready = false;    // installed and enabled
        bool updated = false;  // files were copied in
        bool enabled = false;  // had to be enabled now
        QString message;       // why it isn't ready
    };

    // Copies changed files in, then enables the plugin. Blocks on the omarchy
    // commands, so run it off the GUI thread.
    static Result ensure(const Options &options);
    static Result ensure();

    static QString bundledFolder();
    // The same, for an app that runs from applicationFolder.
    static QString bundledFolder(const QString &applicationFolder);
    static QString installedFolder();
    // The plugin's own files: the top-level files of the folder, without the
    // repository's tests, demo, and scripts.
    static QStringList files(const QString &folder);
};
