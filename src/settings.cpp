#include "settings.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <algorithm>

Settings::Settings(const QString &file, QObject *parent) : QObject(parent), m_file(file) {
    QFile input(file);
    if (!input.open(QIODevice::ReadOnly))
        return;
    const QJsonObject json = QJsonDocument::fromJson(input.readAll()).object();
    m_backend = json.value("backend").toString();
    m_openaiModel = json.value("openaiModel").toString(defaultOpenaiModel);
    m_geminiModel = json.value("geminiModel").toString(defaultGeminiModel);
    // Google shut these preview models down; a saved one would only fail.
    if (QStringList{"gemini-3.1-flash-image-preview", "gemini-3-pro-image-preview", "gemini-2.5-flash-image-preview"}
            .contains(m_geminiModel))
        m_geminiModel = defaultGeminiModel;
    m_exportFormat = json.value("exportFormat").toString("webp");
    m_exportQuality = std::clamp(json.value("exportQuality").toInt(85), 40, 100);
    m_exportFolder = json.value("exportFolder").toString();
    m_extraFolders = json.value("extraExportFolders").toObject().toVariantMap();
    for (const QJsonValue &value : json.value("skippedShapes").toArray())
        m_skippedShapes << value.toString();
    for (const QJsonValue &value : json.value("savedScreens").toArray()) {
        const QJsonObject screen = value.toObject();
        Monitor monitor;
        monitor.name = screen.value("name").toString().trimmed();
        monitor.width = screen.value("width").toInt();
        monitor.height = screen.value("height").toInt();
        if (!monitor.name.isEmpty() && monitor.width > 0 && monitor.height > 0)
            m_savedScreens << monitor;
    }
}

void Settings::saveScreen(const QString &name, int width, int height) {
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty() || width <= 0 || height <= 0)
        return;
    for (Monitor &screen : m_savedScreens)
        if (screen.name == trimmed) {
            screen.width = width;
            screen.height = height;
            save();
            return;
        }
    Monitor screen;
    screen.name = trimmed;
    screen.width = width;
    screen.height = height;
    m_savedScreens << screen;
    save();
}

bool Settings::forgetScreen(const QString &name) {
    for (int i = 0; i < m_savedScreens.size(); ++i)
        if (m_savedScreens.at(i).name == name.trimmed()) {
            m_savedScreens.removeAt(i);
            save();
            return true;
        }
    return false;
}

void Settings::setSkippedShapes(const QStringList &keys) {
    if (keys == m_skippedShapes)
        return;
    m_skippedShapes = keys;
    save();
}

QString Settings::extraExportFolder(const QString &themeSlug) const {
    return m_exportFolder.isEmpty() ? m_extraFolders.value(themeSlug).toString() : m_exportFolder;
}

void Settings::setBackend(const QString &backend) {
    if (backend == m_backend)
        return;
    m_backend = backend;
    save();
}

void Settings::setOpenaiModel(const QString &model) {
    const QString value = model.trimmed().isEmpty() ? QString(defaultOpenaiModel) : model.trimmed();
    if (value == m_openaiModel)
        return;
    m_openaiModel = value;
    save();
}

void Settings::setGeminiModel(const QString &model) {
    const QString value = model.trimmed().isEmpty() ? QString(defaultGeminiModel) : model.trimmed();
    if (value == m_geminiModel)
        return;
    m_geminiModel = value;
    save();
}

void Settings::setExportFormat(const QString &format) {
    if (!QStringList{"webp", "jpeg", "png"}.contains(format) || format == m_exportFormat)
        return;
    m_exportFormat = format;
    save();
}

void Settings::setExportQuality(int quality) {
    quality = std::clamp(quality, 40, 100);
    if (quality == m_exportQuality)
        return;
    m_exportQuality = quality;
    save();
}

void Settings::setExtraExportFolder(const QString &themeSlug, const QString &folder) {
    const QString value = folder.trimmed();
    if (value.isEmpty())
        m_extraFolders.remove(themeSlug);
    else
        m_extraFolders.insert(themeSlug, QDir::cleanPath(value.startsWith("~/") ? QDir::homePath() + value.mid(1) : value));
    save();
}

void Settings::setExportFolder(const QString &folder) {
    const QString value = folder.trimmed();
    const QString cleaned = value.isEmpty() ? QString()
                            : QDir::cleanPath(value.startsWith("~/") ? QDir::homePath() + value.mid(1) : value);
    if (cleaned == m_exportFolder)
        return;
    m_exportFolder = cleaned;
    save();
}

void Settings::save() {
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile output(m_file);
    if (output.open(QIODevice::WriteOnly)) {
        QJsonArray screens;
        for (const Monitor &screen : m_savedScreens)
            screens.append(QJsonObject{{"name", screen.name}, {"width", screen.width}, {"height", screen.height}});
        const QJsonObject json{{"backend", m_backend},
                               {"openaiModel", m_openaiModel},
                               {"geminiModel", m_geminiModel},
                               {"exportFormat", m_exportFormat},
                               {"exportQuality", m_exportQuality},
                               {"exportFolder", m_exportFolder},
                               {"extraExportFolders", QJsonObject::fromVariantMap(m_extraFolders)},
                               {"skippedShapes", QJsonArray::fromStringList(m_skippedShapes)},
                               {"savedScreens", screens}};
        output.write(QJsonDocument(json).toJson(QJsonDocument::Indented));
        output.commit();
    }
    emit changed();
}
