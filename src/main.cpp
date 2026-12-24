// Oma Easel: generates new background images for an installed Omarchy theme.

#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include <QUrl>

#include "cli.h"
#include "desktopbridge.h"
#include "thumbnails.h"
#include "library.h"
#include "paths.h"
#include "studio.h"
#include "settings.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    QStringList arguments;
    for (int i = 0; i < argc; ++i)
        arguments << QString::fromLocal8Bit(argv[i]);

    // Commands draw nothing, so they run without a display; QGuiApplication
    // is still needed because images are decoded with QImage. "dashboard"
    // is the window's old name.
    const bool command = Cli::handles(arguments) && arguments.at(1) != "dashboard";
    if (command)
        qputenv("QT_QPA_PLATFORM", "offscreen");

    QGuiApplication app(argc, argv);
    Paths::migrateLegacy();
    // Candidates used to live in the cache; they are permanent now.
    Library::migrateCache(Paths::defaults());
    // The working name lives here (and in the binary, package, and desktop
    // file names); the window reads it from Qt.application.displayName.
    app.setApplicationName("oma-easel");
    app.setApplicationDisplayName("Oma Easel");
    app.setApplicationVersion("0.5.2");

    if (command)
        return Cli::run(arguments, Paths::defaults());

    // Matches the window to oma-easel.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon.
    app.setDesktopFileName("oma-easel");
    app.setWindowIcon(QIcon::fromTheme("oma-easel"));
    // Basic is the plainest base; the dashboard restyles every control from
    // the theme's colors.
    QQuickStyle::setStyle("Basic");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Paths paths = Paths::defaults();
    Studio studio(paths);
    // "oma-easel open nord" starts on that theme instead of the current one.
    QString start;
    if (arguments.size() >= 3 && arguments.at(1) == "open") {
        studio.loadTheme(arguments.at(2));
        start = studio.themeSlug();
    }
    DesktopBridge desktop(paths);
    desktop.setSettings(qobject_cast<Settings *>(studio.settingsObject()));
    // A preview a crash interrupted ends before anything is read.
    desktop.recover();
    // The per-screen renderer ships with the app; make sure it's installed,
    // current, and running. Screenshot runs leave the desktop alone.
    if (qEnvironmentVariableIsEmpty("OMA_EASEL_SCREENSHOT"))
        desktop.startRenderer();

    QFile page(":/Dashboard.qml");
    if (!page.open(QIODevice::ReadOnly))
        return 1;
    QVariantMap collected = desktop.collect();
    if (!start.isEmpty())
        collected.insert("start", start);
    const QByteArray data = QJsonDocument(QJsonObject::fromVariantMap(collected)).toJson(QJsonDocument::Compact);
    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("desktop", &desktop);
    engine.rootContext()->setContextProperty("studio", &studio);
    // Small copies on disk, so the library doesn't decode every full image.
    engine.addImageProvider("thumb", new Thumbnails(paths.cache));
    engine.rootContext()->setContextProperty("thumbnails", true);
    engine.loadData(page.readAll().replace("/*LOCAL_DATA*/ {}", data), QUrl("qrc:/Dashboard.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    // For READMEs and checking the look without touching the desktop: with
    // OMA_EASEL_SCREENSHOT=<file> (and QT_QPA_PLATFORM=offscreen), save the
    // window once it has drawn and quit. OMA_EASEL_SCREENSHOT_SIZE=<w>x<h>
    // sets its size first.
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    const QString screenshot = qEnvironmentVariable("OMA_EASEL_SCREENSHOT");
    const QStringList shotSize = qEnvironmentVariable("OMA_EASEL_SCREENSHOT_SIZE").split('x');
    if (!screenshot.isEmpty() && window && shotSize.size() == 2)
        window->resize(shotSize.at(0).toInt(), shotSize.at(1).toInt());
    if (!screenshot.isEmpty())
        QTimer::singleShot(2500, &app, [&] {
            if (window)
                window->grabWindow().save(screenshot);
            app.quit();
        });

    return app.exec();
}
