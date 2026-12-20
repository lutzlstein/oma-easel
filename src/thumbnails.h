#pragma once

#include <QQuickAsyncImageProvider>
#include <QThreadPool>

// Small copies of the library's images, kept on disk so the library opens
// without decoding every full-size background again. Served to QML as
// image://thumb/<file URL>; the size asked for picks a bucket (thumbnails
// up to 400 px, stage views up to 1600 px). A copy is made once per file,
// size and modification time, as a JPEG in <cache>/thumbs, from a
// decoder already scaled down where the format allows.
class Thumbnails : public QQuickAsyncImageProvider {
public:
    explicit Thumbnails(const QString &cacheFolder);
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &requestedSize) override;

    // The cached copy of `path` for a bucket, made if it isn't there yet.
    // Returns its path, or "" when the image can't be read.
    static QString cached(const QString &folder, const QString &path, int bucket);
    static int bucketFor(const QSize &requested);

private:
    QString m_folder;
    QThreadPool m_pool;
};
