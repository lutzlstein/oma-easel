#include "generator.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QImage>
#include <QImageReader>
#include <QSaveFile>
#include <QtConcurrent/QtConcurrentRun>

namespace {
// Empty when `path` holds the image as a PNG, otherwise what went wrong.
QString writePng(QByteArray bytes, const QString &source, const QString &path,
                 const std::shared_ptr<std::atomic_bool> &cancelled) {
    const QString unreadable = source.isEmpty() ? QString("no image in the response")
                                                : "Could not copy the generated image from " + source;
    if (!source.isEmpty()) {
        QFile file(source);
        if (!file.open(QIODevice::ReadOnly))
            return unreadable;
        bytes = file.readAll();
    }
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    const bool png = reader.format() == "png";
    const QImage image = reader.read();
    if (image.isNull())
        return unreadable;
    if (*cancelled)
        return {};
    QDir().mkpath(QFileInfo(path).absolutePath());
    // Written beside the target and renamed, so the library never lists half
    // an image, nor one from a job that was cancelled meanwhile.
    QSaveFile out(path);
    const bool written = out.open(QIODevice::WriteOnly)
                         && (png ? out.write(bytes) == bytes.size() : image.save(&out, "PNG", Generator::PngQuality));
    if (*cancelled)
        return {};
    if (!written || !out.commit())
        return "Could not save the image to " + path;
    return {};
}
}

Generator::~Generator() {
    abandonSave();
}

void Generator::abandonSave() {
    if (m_abandoned)
        *m_abandoned = true;
}

void Generator::save(const QByteArray &bytes, const QString &source, const QString &outputPath,
                     const std::function<void(const QString &)> &done) {
    abandonSave();
    const auto abandoned = m_abandoned = std::make_shared<std::atomic_bool>(false);
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [watcher, abandoned, done] {
        watcher->deleteLater();
        if (!*abandoned)
            done(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run(writePng, bytes, source, outputPath, abandoned));
}
