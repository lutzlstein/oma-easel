#pragma once

#include <QQuickAsyncImageProvider>
#include <QThreadPool>

// Small copies of the library's images, kept on disk so the library opens
// without decoding every full-size background again. Served to QML as
// image://thumb/<file URL>; the size asked for picks a bucket (thumbnails
// up to 400 px, stage views up to 1600 px). A copy is made once per file,
// size and modification time, as a JPEG in <cache>/thumbs, from a
// decoder already scaled down where the format allows. A video's copy is
// a frame from it, by ffmpeg. Copies unused for 30 days are pruned, and
// the oldest go first when the cache passes 512 MB.
class Thumbnails : public QQuickAsyncImageProvider {
public:
    explicit Thumbnails(const QString &cacheFolder);
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

    // The cached copy of `path` for a bucket, made if it isn't there yet.
    // Returns its path, or "" when the image can't be read.
    static QString cached(const QString &folder, const QString &path, int bucket);
    static int bucketFor(const QSize &requested);
    static bool isVideo(const QString &path);
    // Removes copies not used for `maxAgeDays`, then the least recently
    // used until the folder fits `maxBytes`. Returns how many went.
    static int prune(const QString &folder, int maxAgeDays = 30, qint64 maxBytes = 512LL << 20);

private:
    QString m_folder;
    QThreadPool m_pool;
};
