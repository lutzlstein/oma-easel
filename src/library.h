#pragma once

#include <QHash>
#include <QJsonObject>
#include <QStringList>
#include <optional>

#include "paths.h"
#include "screens.h"
#include "themelibrary.h"

// How kept backgrounds are written: format and quality, and an optional
// second folder (a theme repo, say) that gets a copy.
struct ExportOptions {
    QString format = "webp";
    int quality = 85;
    QString extraFolder;
};

// Where candidates, masters, and exported backgrounds live. A batch is one
// generation: a folder in the artwork library of candidate PNGs plus
// batch.json, the generation's record (prompt, references, lineage and a
// snapshot of the theme). Candidates are kept for good; exporting one copies
// it to a lossless master with a sidecar and writes a WebP into the theme's
// user backgrounds, which joins Omarchy's background cycle.
class Library {
public:
    struct Kept {
        QString master;
        QString sidecar;
        QString exported;
        QString extraCopy;
        QJsonObject toJson() const;
    };

    using ExportOptions = ::ExportOptions;

    explicit Library(const Paths &paths, const QString &magick = "magick");

    QString createBatch(const QString &themeSlug, const QJsonObject &info, QString *error) const;
    static QString candidatePath(const QString &batch, int index);
    static QJsonObject readBatch(const QString &batch);
    // Records which shape an imported candidate is for, by its own aspect.
    static void recordShape(const QString &candidate, const Target &target);
    // Copies images into a batch as PNG candidates, recording where each came
    // from and when. The originals are untouched.
    static QStringList importInto(const QString &batch, const QStringList &files, QString *error);
    // Moves batches from the old candidate cache into the artwork library,
    // once, and rewrites the paths recorded in Oma Easel's JSON to match.
    // A batch that can't be moved is copied and its cache copy left alone.
    // Returns how many batches came over.
    static int migrateCache(const Paths &paths);

    // With `variantOf`, the candidate is saved as that background's version
    // for another screen shape: same name, in a folder named for the shape
    // ("9x16/7-add-boat.webp"), replacing an earlier version. Omarchy's
    // background cycle only reads the top folder, so versions never show up
    // in it as backgrounds of their own.
    std::optional<Kept> keep(const QString &candidate, const ThemeInfo &theme, const Target &target,
                             const QString &name, QString *error, const ExportOptions &options = ExportOptions(),
                             const QString &variantOf = {}) const;

    // The shape a candidate was made for, from its batch; batches from before
    // shapes existed were all made for `fallback`.
    static Target targetFor(const QString &candidate, const Target &fallback);
    // Shape keys ("9x16") a background has versions for, among the theme's
    // user backgrounds.
    static QStringList variantsOf(const ThemeInfo &theme, const QString &background);

    // Backgrounds Oma Easel added to a theme: export path -> master path.
    QHash<QString, QString> addedBackgrounds(const QString &themeSlug) const;
    // Moves an added background, its master, and its sidecar to the trash.
    bool remove(const QString &exported, const QString &themeSlug, QString *error) const;

    // Names people gave images, by path, in names.json in the data folder.
    // An empty name forgets it; renaming moves a name to the new path.
    QString nameOf(const QString &path) const;
    QHash<QString, QString> names() const;
    bool setName(const QString &path, const QString &name) const;
    bool moveName(const QString &from, const QString &to) const;

    static QString slugify(const QString &text, int maxWords = 5);
    static int nextNumber(const QStringList &fileNames);

    // Writes `source` at `destination` in the target's size and format; never
    // over a file Oma Easel didn't make.
    bool exportImage(const QString &source, const QString &destination, const Target &target,
                     const ExportOptions &options, QString *error) const;

private:

    Paths m_paths;
    QString m_magick;
};
