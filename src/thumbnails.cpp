#include "thumbnails.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QDirIterator>
#include <QProcess>
#include <QStandardPaths>
#include <algorithm>
#include <QRunnable>
#include <QSaveFile>
#include <QUrl>

namespace {

class Response : public QQuickImageResponse, public QRunnable {
public:
    Response(const QString &folder, const QString &path, int bucket) : m_folder(folder), m_path(path), m_bucket(bucket) {
        setAutoDelete(false);
    }
    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }
    QString errorString() const override { return m_error; }
    void run() override {
        const QString copy = Thumbnails::cached(m_folder, m_path, m_bucket);
        if (copy.isEmpty() || !m_image.load(copy))
            m_error = "Could not read " + m_path;
        emit finished();
    }

private:
    QString m_folder, m_path, m_error;
    int m_bucket;
    QImage m_image;
};

}

Thumbnails::Thumbnails(const QString &cacheFolder)
    : QQuickAsyncImageProvider(), m_folder(cacheFolder + "/thumbs") {
    m_pool.setMaxThreadCount(qMax(2, QThread::idealThreadCount() / 2));
    const QString folder = m_folder;
    m_pool.start([folder] { prune(folder); });
}

bool Thumbnails::isVideo(const QString &path) {
    static const QStringList kinds{"mp4", "webm", "mkv", "mov", "m4v"};
    return kinds.contains(QFileInfo(path).suffix().toLower());
}

int Thumbnails::prune(const QString &folder, int maxAgeDays, qint64 maxBytes) {
    struct Copy {
        QString path;
        QDateTime used;
        qint64 size;
    };
    QList<Copy> copies;
    QDirIterator it(folder, {"*.jpg"}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QFileInfo info(it.next());
        copies.append({info.filePath(), info.lastModified(), info.size()});
    }
    std::sort(copies.begin(), copies.end(), [](const Copy &a, const Copy &b) { return a.used > b.used; });
    const QDateTime cutoff = QDateTime::currentDateTime().addDays(-maxAgeDays);
    qint64 total = 0;
    int removed = 0;
    for (const Copy &copy : copies) {
        total += copy.size;
        if ((copy.used < cutoff || total > maxBytes) && QFile::remove(copy.path))
            removed++;
    }
    return removed;
}

int Thumbnails::bucketFor(const QSize &requested) {
    const int longest = qMax(requested.width(), requested.height());
    return longest > 0 && longest <= 400 ? 400 : 1600;
}

QQuickImageResponse *Thumbnails::requestImageResponse(const QString &id, const QSize &requestedSize) {
    const QUrl url(id);
    auto *response = new Response(m_folder, url.isLocalFile() ? url.toLocalFile() : id, bucketFor(requestedSize));
    m_pool.start(response);
    return response;
}

QString Thumbnails::cached(const QString &folder, const QString &path, int bucket) {
    const QFileInfo info(path);
    if (!info.isFile())
        return {};
    // The file, its size and when it changed name the copy, so an edited
    // or replaced image gets a new one.
    const QByteArray key = QCryptographicHash::hash(
        (info.canonicalFilePath() + '|' + QString::number(info.size()) + '|'
         + QString::number(info.lastModified().toMSecsSinceEpoch()) + '|' + QString::number(bucket)).toUtf8(),
        QCryptographicHash::Sha1).toHex();
    const QString copy = folder + "/" + key.left(2) + "/" + key + ".jpg";
    if (QFileInfo::exists(copy)) {
        // Its date says when it was last used, for pruning.
        QFile used(copy);
        if (QFileInfo(copy).lastModified().daysTo(QDateTime::currentDateTime()) >= 1 && used.open(QIODevice::ReadWrite))
            used.setFileTime(QDateTime::currentDateTime(), QFileDevice::FileModificationTime);
        return copy;
    }
    // A video's copy is a frame a second in, scaled down by ffmpeg.
    if (isVideo(path)) {
        const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
        if (ffmpeg.isEmpty())
            return {};
        QDir().mkpath(QFileInfo(copy).absolutePath());
        QProcess process;
        process.start(ffmpeg, {"-v", "error", "-y", "-ss", "1", "-i", path, "-frames:v", "1", "-vf",
                               QString("scale='min(%1,iw)':'min(%1,ih)':force_original_aspect_ratio=decrease").arg(bucket),
                               "-q:v", "3", copy});
        if (!process.waitForFinished(20000) || process.exitCode() != 0 || !QFileInfo::exists(copy)) {
            // Shorter than a second: its first frame.
            process.start(ffmpeg, {"-v", "error", "-y", "-i", path, "-frames:v", "1", "-vf",
                                   QString("scale='min(%1,iw)':'min(%1,ih)':force_original_aspect_ratio=decrease").arg(bucket),
                                   "-q:v", "3", copy});
            if (!process.waitForFinished(20000) || process.exitCode() != 0 || !QFileInfo::exists(copy))
                return {};
        }
        return copy;
    }

    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize full = reader.size();
    if (full.isValid() && qMax(full.width(), full.height()) > bucket)
        reader.setScaledSize(full.scaled(bucket, bucket, Qt::KeepAspectRatio));
    QImage image = reader.read();
    if (image.isNull())
        return {};
    if (qMax(image.width(), image.height()) > bucket)
        image = image.scaled(bucket, bucket, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    // A small image isn't worth a copy.
    if (!full.isValid() || qMax(full.width(), full.height()) <= bucket)
        return path;
    QDir().mkpath(QFileInfo(copy).absolutePath());
    QSaveFile out(copy);
    if (!out.open(QIODevice::WriteOnly) || !image.convertToFormat(QImage::Format_RGB32).save(&out, "JPG", 88) || !out.commit())
        return path;
    return copy;
}
