#pragma once

#include <QByteArray>
#include <QObject>
#include <QStringList>
#include <atomic>
#include <functional>
#include <memory>

// One image generation job. Each backend (Codex now, the OpenAI API later)
// implements start() and reports exactly one of finished() or failed().
class Generator : public QObject {
    Q_OBJECT

public:
    struct Request {
        QString prompt;
        QStringList references;  // image files attached as style references
        QString outputPath;      // where the finished PNG should land
    };

    // Lossless either way: Qt's default compression takes over five seconds on
    // a 17-megapixel image, this one under a second for a file about a tenth
    // larger.
    static constexpr int PngQuality = 70;

    using QObject::QObject;
    ~Generator() override;
    virtual QString name() const = 0;
    virtual void start(const Request &request) = 0;
    virtual void cancel() = 0;

signals:
    void finished(const QString &outputPath);
    void failed(const QString &error);

protected:
    // Checks a finished image, from `source` or else `bytes`, and writes it to
    // `outputPath` as PNG on another thread: a large one would freeze the
    // window. `done` then gets the error, or an empty string; it isn't called
    // once the save is abandoned.
    void save(const QByteArray &bytes, const QString &source, const QString &outputPath,
              const std::function<void(const QString &)> &done);
    void abandonSave();

private:
    std::shared_ptr<std::atomic_bool> m_abandoned;
};
