#pragma once

#include <QMap>
#include <QString>
#include <QStringList>

#include "screens.h"

// Turns the scene the user typed into a complete image prompt: style
// references, the theme's palette, and the shape of the user's screens.
namespace PromptBuilder {
// With a `change`, the single reference is a candidate being varied: keep it
// and change only what was asked, instead of using it as a style guide.
//
// With `recompose`, the single reference is a finished wallpaper for another
// screen: keep the scene and compose it again for this target's shape.
QString build(const QString &scene, const QMap<QString, QString> &colors, int referenceCount,
              const Target &target, const QString &change = {}, bool recompose = false);
// A companion in a set: the single reference is the set's main wallpaper,
// and `scene` is what this screen shows, painted to match it. `intent` is
// how it relates to the main, as in the Companion panel: "recompose" (the
// default), "extend", "view" or "complement". The colors are the main's,
// not the theme's (the main was already made in the theme's colors):
// `mainColors` its dominant colors as "#rrggbb", `mainTone` a few words.
QString buildCompanion(const QString &scene, const QStringList &mainColors, const QString &mainTone,
                       int referenceCount, const Target &target, const QString &intent = {});
QString aspectLabel(const Target &target);
}
