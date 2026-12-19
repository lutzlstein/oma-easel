#pragma once

#include <QString>

// Every location Oma Easel reads or writes, in one place so tests can point the
// whole app at a temporary directory instead of the user's home.
struct Paths {
    QString userThemes;        // ~/.config/omarchy/themes
    QString stockThemes;       // $OMARCHY_PATH/themes
    QString userBackgrounds;   // ~/.config/omarchy/backgrounds
    QString currentThemeName;  // ~/.local/state/omarchy/current/theme.name
    QString cache;             // ~/.cache/oma-easel, where candidates lived before the artwork library
    QString data;              // ~/.local/share/oma-easel, for kept lossless masters
    QString artwork;           // ~/.local/share/oma-easel/artwork, every generation kept for good
    QString codexImages;       // ~/.codex/generated_images
    QString settings;          // ~/.config/oma-easel/settings.json
    QString status;            // $XDG_RUNTIME_DIR/oma-easel/status.json, read by the companion plugin

    static Paths defaults();
    // Moves data from before the rename (~/.cache/easel, ~/.local/share/easel,
    // ~/.config/easel) to the oma-easel folders, once.
    static void migrateLegacy();
    static Paths underRoot(const QString &root);
};
