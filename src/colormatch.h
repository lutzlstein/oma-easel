#pragma once

#include <QString>
#include <QStringList>

// Keeps a companion in the same tint as its set's main image: image models
// drift in white balance and brightness even with the main attached, so the
// companion's colors are moved toward the main's once it is made.
namespace ColorMatch {
// The colors of `path` in CIE Lab, summarized: the mean and spread of each
// channel, measured on a small copy.
struct Stats {
    double mean[3] = {0, 0, 0};
    double deviation[3] = {0, 0, 0};
    bool valid = false;
};
Stats measure(const QString &path);

// Moves `target`'s colors toward `reference`'s (Reinhard's transfer in Lab):
// each channel's mean and spread are shifted by `strength` (0..1) of the
// way, spreads by no more than a factor of 1.5 either way. Rewrites
// `target` in place, in its own format.
bool transfer(const QString &reference, const QString &target, double strength, QString *error);

// The `count` colors that cover most of `path`, most common first, as
// "#rrggbb"; for telling a model what the main image looks like.
QStringList dominant(const QString &path, int count);

// "dark, cool blue", "light, warm, muted": the overall tone in a few words.
QString tone(const QString &path);
}
