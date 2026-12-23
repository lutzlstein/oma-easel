#include "colormatch.h"

#include "generator.h"

#include <QColor>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QImageReader>
#include <QImageWriter>
#include <QSaveFile>
#include <algorithm>
#include <array>
#include <cmath>

namespace {
// sRGB (D65) to and from CIE Lab.
const std::array<double, 256> &linearTable() {
    static const std::array<double, 256> table = [] {
        std::array<double, 256> t{};
        for (int i = 0; i < 256; ++i) {
            const double c = i / 255.0;
            t[i] = c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
        }
        return t;
    }();
    return table;
}

double labF(double t) {
    return t > 216.0 / 24389.0 ? std::cbrt(t) : (24389.0 / 27.0 * t + 16.0) / 116.0;
}

double labFInverse(double t) {
    const double cube = t * t * t;
    return cube > 216.0 / 24389.0 ? cube : (116.0 * t - 16.0) / (24389.0 / 27.0);
}

void toLab(QRgb rgb, double lab[3]) {
    const auto &lin = linearTable();
    const double r = lin[qRed(rgb)], g = lin[qGreen(rgb)], b = lin[qBlue(rgb)];
    const double x = (0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.95047;
    const double y = 0.2126 * r + 0.7152 * g + 0.0722 * b;
    const double z = (0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.08883;
    const double fx = labF(x), fy = labF(y), fz = labF(z);
    lab[0] = 116.0 * fy - 16.0;
    lab[1] = 500.0 * (fx - fy);
    lab[2] = 200.0 * (fy - fz);
}

int toByte(double linear) {
    linear = std::clamp(linear, 0.0, 1.0);
    const double c = linear <= 0.0031308 ? 12.92 * linear : 1.055 * std::pow(linear, 1.0 / 2.4) - 0.055;
    return std::clamp(int(std::lround(c * 255.0)), 0, 255);
}

QRgb fromLab(const double lab[3], int alpha) {
    const double fy = (lab[0] + 16.0) / 116.0;
    const double fx = fy + lab[1] / 500.0;
    const double fz = fy - lab[2] / 200.0;
    const double x = labFInverse(fx) * 0.95047, y = labFInverse(fy), z = labFInverse(fz) * 1.08883;
    const double r = 3.2406 * x - 1.5372 * y - 0.4986 * z;
    const double g = -0.9689 * x + 1.8758 * y + 0.0415 * z;
    const double b = 0.0557 * x - 0.2040 * y + 1.0570 * z;
    return qRgba(toByte(r), toByte(g), toByte(b), alpha);
}

// A copy small enough to measure quickly.
QImage small(const QString &path) {
    QImageReader reader(path);
    const QSize size = reader.size();
    if (size.isValid() && size.width() * size.height() > 256 * 256)
        reader.setScaledSize(size.scaled(256, 256, Qt::KeepAspectRatio));
    QImage image = reader.read();
    return image.isNull() ? image : image.convertToFormat(QImage::Format_RGB32);
}
}

ColorMatch::Stats ColorMatch::measure(const QString &path) {
    Stats stats;
    const QImage image = small(path);
    if (image.isNull())
        return stats;
    double sum[3] = {0, 0, 0}, squares[3] = {0, 0, 0};
    const qint64 count = qint64(image.width()) * image.height();
    for (int y = 0; y < image.height(); ++y) {
        const QRgb *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            double lab[3];
            toLab(line[x], lab);
            for (int c = 0; c < 3; ++c) {
                sum[c] += lab[c];
                squares[c] += lab[c] * lab[c];
            }
        }
    }
    for (int c = 0; c < 3; ++c) {
        stats.mean[c] = sum[c] / count;
        stats.deviation[c] = std::sqrt(std::max(0.0, squares[c] / count - stats.mean[c] * stats.mean[c]));
    }
    stats.valid = count > 0;
    return stats;
}

bool ColorMatch::transfer(const QString &reference, const QString &target, double strength, QString *error) {
    const Stats want = measure(reference);
    const Stats have = measure(target);
    if (!want.valid || !have.valid) {
        if (error)
            *error = QObject::tr("Could not read %1 to match its colors.").arg(want.valid ? target : reference);
        return false;
    }
    strength = std::clamp(strength, 0.0, 1.0);
    double scale[3], shift[3];
    for (int c = 0; c < 3; ++c) {
        // A flat channel has no spread to match; keep it as it is.
        const double ratio = have.deviation[c] > 0.5 ? std::clamp(want.deviation[c] / have.deviation[c], 1 / 1.5, 1.5)
                                                     : 1.0;
        scale[c] = std::pow(ratio, strength);
        shift[c] = have.mean[c] + strength * (want.mean[c] - have.mean[c]);
    }

    QImageReader reader(target);
    const QByteArray format = reader.format();
    QImage image = reader.read();
    if (image.isNull()) {
        if (error)
            *error = QObject::tr("Could not read %1 to match its colors.").arg(target);
        return false;
    }
    image = image.convertToFormat(image.hasAlphaChannel() ? QImage::Format_ARGB32 : QImage::Format_RGB32);
    // Pixels of one color map alike; wallpapers repeat a lot of them.
    QHash<QRgb, QRgb> seen;
    for (int y = 0; y < image.height(); ++y) {
        QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const QRgb pixel = line[x] | 0xff000000;
            auto found = seen.constFind(pixel);
            QRgb mapped;
            if (found != seen.cend()) {
                mapped = found.value();
            } else {
                double lab[3];
                toLab(pixel, lab);
                for (int c = 0; c < 3; ++c)
                    lab[c] = (lab[c] - have.mean[c]) * scale[c] + shift[c];
                lab[0] = std::clamp(lab[0], 0.0, 100.0);
                mapped = fromLab(lab, 255);
                if (seen.size() < 1 << 20)
                    seen.insert(pixel, mapped);
            }
            line[x] = (mapped & 0x00ffffff) | (line[x] & 0xff000000);
        }
    }

    QSaveFile file(target);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = QObject::tr("Could not write %1.").arg(target);
        return false;
    }
    QImageWriter writer(&file, format.isEmpty() ? QFileInfo(target).suffix().toLatin1() : format);
    if (writer.format() == "png")
        writer.setQuality(Generator::PngQuality);
    if (!writer.write(image) || !file.commit()) {
        if (error)
            *error = QObject::tr("Could not write %1: %2").arg(target, writer.errorString());
        return false;
    }
    return true;
}

QStringList ColorMatch::dominant(const QString &path, int count) {
    QImage image = small(path);
    if (image.isNull())
        return {};
    image = image.scaled(64, 64, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    // Colors grouped into coarse boxes; each box reports its own average.
    struct Box {
        qint64 r = 0, g = 0, b = 0, n = 0;
    };
    QHash<int, Box> boxes;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x) {
            const QRgb p = image.pixel(x, y);
            Box &box = boxes[(qRed(p) / 43) * 36 + (qGreen(p) / 43) * 6 + qBlue(p) / 43];
            box.r += qRed(p);
            box.g += qGreen(p);
            box.b += qBlue(p);
            ++box.n;
        }
    QList<Box> sorted = boxes.values();
    std::sort(sorted.begin(), sorted.end(), [](const Box &a, const Box &b) { return a.n > b.n; });
    QStringList colors;
    for (const Box &box : sorted) {
        if (colors.size() >= count)
            break;
        colors << QColor(int(box.r / box.n), int(box.g / box.n), int(box.b / box.n)).name();
    }
    return colors;
}

QString ColorMatch::tone(const QString &path) {
    const Stats stats = measure(path);
    if (!stats.valid)
        return {};
    QStringList words;
    words << (stats.mean[0] < 30 ? "dark" : stats.mean[0] > 65 ? "light" : "mid-toned");
    const double chroma = std::hypot(stats.mean[1], stats.mean[2]);
    if (chroma < 4) {
        words << "neutral";
        return words.join(", ");
    }
    // Lab's b axis runs blue to yellow, a green to red.
    words << (stats.mean[2] < 0 ? "cool" : "warm");
    const double hue = std::atan2(stats.mean[2], stats.mean[1]) * 180.0 / M_PI;
    const QString name = hue < -135 ? "cyan" : hue < -75 ? "blue" : hue < -30 ? "violet-blue"
                       : hue < 20 ? "magenta-red" : hue < 70 ? "orange" : hue < 105 ? "yellow"
                       : hue < 150 ? "green" : "teal-green";
    words << (chroma < 12 ? "muted " + name : name);
    return words.join(", ");
}
