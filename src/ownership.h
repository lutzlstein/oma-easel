#pragma once

#include <QDateTime>
#include <QHash>
#include <QString>
#include <QStringList>

// Oma Easel deletes, renames and overwrites only files it made. Every file it
// writes into the user's folders (candidates, imports, masters and their
// records, exports, versions and their extra copies) is claimed here when it
// is made, with its size and time; later, a file is Oma Easel's only if it is
// on this list and still the same size and time. Everything else, a theme's
// own backgrounds or a file the user put beside Oma Easel's, is left alone.
//
// Paths are resolved (symlinks, "..") before anything is checked, and the
// operations act on the resolved file. The list lives in
// <data>/owned.json; Oma Easel's own records there (sets.json, names.json)
// aren't on it, and are only ever rewritten in place.
class Ownership {
public:
    explicit Ownership(const QString &dataFolder);

    // Records files Oma Easel has just written. A missing file is skipped.
    void claim(const QString &path);
    void claim(const QStringList &paths);
    // Whether Oma Easel made `path` and it is unchanged since; otherwise
    // `why` says what is wrong, for the user.
    bool owns(const QString &path, QString *why = nullptr) const;
    // An owned file to the trash (or deleted where there is no trash). A
    // file that doesn't exist is fine; one that isn't Oma Easel's is refused.
    bool trash(const QString &path, QString *error);
    // An owned file deleted for good; for Oma Easel's own scratch copies.
    bool remove(const QString &path, QString *error);
    // An owned file renamed; refuses to replace anything at `to`.
    bool rename(const QString &from, const QString &to, QString *error);
    // Whether a file may be written at `path`: nothing is there, or what is
    // there is Oma Easel's.
    bool mayWrite(const QString &path, QString *why = nullptr) const;
    // Drops a file from the list, as when it is gone.
    void forget(const QString &path);

    // Files made before this list existed are claimed once, but only where
    // Oma Easel's own records prove it made them: a batch's candidates and
    // imports named in its batch.json, and a kept background's master, record
    // and export named in that record. Versions copied by Save set or Apply
    // before then have no record, so they stay the user's.
    void adoptRecorded(const QString &artworkFolder);

    static QString resolve(const QString &path);

private:
    struct Entry {
        qint64 size = -1;
        qint64 modified = 0;
    };
    QHash<QString, Entry> load() const;
    bool save(const QHash<QString, Entry> &entries) const;
    QString m_file;
};
