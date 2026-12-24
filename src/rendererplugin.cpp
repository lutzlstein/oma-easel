#include "rendererplugin.h"

#include "ownership.h"
#include "paths.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

namespace {
bool run(const QString &command, const QStringList &arguments, QByteArray *output = nullptr, int timeout = 15000) {
    QProcess process;
    process.start(command, arguments);
    if (!process.waitForFinished(timeout) || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        return false;
    if (output)
        *output = process.readAllStandardOutput();
    return true;
}

QByteArray contents(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

// Whether the shell lists the plugin as enabled; false when it isn't listed.
bool listedEnabled(const QString &omarchy, bool *listed) {
    QByteArray output;
    *listed = false;
    if (!run(omarchy, {"plugin", "list", "--json"}, &output))
        return false;
    for (const QJsonValue &value : QJsonDocument::fromJson(output).array()) {
        const QJsonObject plugin = value.toObject();
        if (plugin.value("id").toString() == RendererPlugin::id) {
            *listed = true;
            return plugin.value("enabled").toBool();
        }
    }
    return false;
}
}

QString RendererPlugin::bundledFolder() {
    return bundledFolder(QCoreApplication::applicationDirPath());
}

QString RendererPlugin::bundledFolder(const QString &applicationFolder) {
    const QString variable = qEnvironmentVariable("OMA_EASEL_PLUGIN_DIR");
    if (!variable.isEmpty())
        return variable;
    // A build from a clone runs build/oma-easel, beside the repository's plugin/.
    const QString clone = QDir(applicationFolder).filePath("../plugin");
    if (QFileInfo::exists(clone + "/manifest.json"))
        return QDir::cleanPath(clone);
    // An app store such as OmaStore unpacks the package's usr/ into a folder of
    // its own, so the plugin is in the share/ beside the app's bin/.
    const QString unpacked = QDir(applicationFolder).filePath("../share/oma-easel/plugin");
    if (QFileInfo::exists(unpacked + "/manifest.json"))
        return QDir::cleanPath(unpacked);
    return "/usr/share/oma-easel/plugin";
}

QString RendererPlugin::installedFolder() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/omarchy/plugins/" + id;
}

QStringList RendererPlugin::files(const QString &folder) {
    return QDir(folder).entryList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
}

RendererPlugin::Result RendererPlugin::ensure() {
    return ensure(Options());
}

RendererPlugin::Result RendererPlugin::ensure(const Options &options) {
    Result result;
    const QString bundled = options.bundled.isEmpty() ? bundledFolder() : options.bundled;
    const QString installed = options.installed.isEmpty() ? installedFolder() : options.installed;
    if (QStandardPaths::findExecutable(options.commands.omarchy).isEmpty() && !QFileInfo(options.commands.omarchy).isExecutable()) {
        result.message = QStringLiteral("Omarchy isn't installed, so the background renderer can't run.");
        return result;
    }
    const QStringList names = files(bundled);
    if (!names.contains("manifest.json")) {
        result.message = QStringLiteral("The background renderer isn't in %1.").arg(bundled);
        return result;
    }

    // `omarchy plugin add` makes a git checkout, which `omarchy plugin update`
    // keeps current; its files differ from the shipped ones, and are left alone.
    const bool checkout = QFileInfo::exists(installed + "/.git");
    if (!checkout)
        QDir().mkpath(installed);
    Ownership ownership(options.data.isEmpty() ? Paths::defaults().data : options.data);
    for (const QString &name : checkout ? QStringList() : names) {
        const QByteArray data = contents(bundled + "/" + name);
        const QString file = installed + "/" + name;
        // A copy just like the one Oma Easel ships is its install; it is
        // claimed, so a later version may replace it.
        if (QFileInfo::exists(file) && contents(file) == data) {
            if (!ownership.owns(file))
                ownership.claim(file);
            continue;
        }
        // Anything else there is replaced only if Oma Easel wrote it.
        QString why;
        if (!ownership.mayWrite(file, &why)) {
            result.message = QStringLiteral("%1 Move it out of %2 to let Oma Easel install the background renderer.")
                                 .arg(why, installed);
            return result;
        }
        QSaveFile out(file);
        if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() || !out.commit()) {
            result.message = QStringLiteral("Could not copy the background renderer to %1.").arg(installed);
            return result;
        }
        ownership.claim(file);
        result.updated = true;
    }

    bool listed = false;
    bool enabled = listedEnabled(options.commands.omarchy, &listed);
    if (result.updated || !listed) {
        run(options.commands.shell, {"shell", "rescanPlugins"});
        enabled = listedEnabled(options.commands.omarchy, &listed);
    }
    // An enabled plugin keeps running its old files; turning it off and on
    // again loads the new ones.
    if (result.updated && enabled)
        run(options.commands.omarchy, {"plugin", "disable", id});
    if (result.updated || !enabled) {
        if (!run(options.commands.omarchy, {"plugin", "enable", id})) {
            result.message = QStringLiteral("Could not enable the background renderer: omarchy plugin enable %1 failed.").arg(id);
            return result;
        }
        result.enabled = !enabled;
    }
    result.ready = true;
    return result;
}
