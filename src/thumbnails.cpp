#include "thumbnails.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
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
    if (QFileInfo::exists(copy))
        return copy;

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
