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
#include "library.h"
#include "paths.h"
#include "studio.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    QStringList arguments;
    for (int i = 0; i < argc; ++i)
        arguments << QString::fromLocal8Bit(argv[i]);

    // Commands draw nothing, so they run without a display; QGuiApplication
    // is still needed because images are decoded with QImage.
    const bool dashboard = arguments.size() >= 2 && arguments.at(1) == "dashboard";
    const bool command = !dashboard && Cli::handles(arguments);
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
    app.setApplicationVersion("0.3.0");

    if (command)
        return Cli::run(arguments, Paths::defaults());

    // Matches the window to oma-easel.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon.
    app.setDesktopFileName("oma-easel");
    app.setWindowIcon(QIcon::fromTheme("oma-easel"));
    // Basic is the plainest base; every control Oma Easel shows is restyled from
    // the shell's tokens in src/ui/.
    QQuickStyle::setStyle("Basic");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    // The dashboard reads the desktop once and changes only backgrounds, so it
    // runs without the studio and its status file.
    if (dashboard) {
        QQuickWindow::setDefaultAlphaBuffer(true);
        DesktopBridge desktop(Paths::defaults());
        QFile page(":/Dashboard.qml");
        if (!page.open(QIODevice::ReadOnly))
            return 1;
        const QByteArray data = QJsonDocument(QJsonObject::fromVariantMap(desktop.collect())).toJson(QJsonDocument::Compact);
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("desktop", &desktop);
        engine.loadData(page.readAll().replace("/*LOCAL_DATA*/ {}", data), QUrl("qrc:/Dashboard.qml"));
        if (engine.rootObjects().isEmpty())
            return 1;
        return app.exec();
    }

    Theme theme;
    Studio studio(Paths::defaults());
    // "oma-easel open nord" starts on that theme instead of the current one.
    if (arguments.size() >= 3)
        studio.loadTheme(arguments.at(2));

    // Glassy windows draw a see-through background, which needs an alpha
    // channel on every window's surface.
    QQuickWindow::setDefaultAlphaBuffer(true);
    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("studio", &studio);
    // The footer's attribution links here.
    // OMA_EASEL_SCREENSHOT_OPEN names a surface to open for the screenshot.
    engine.rootContext()->setContextProperty("screenshotOpen", qEnvironmentVariable("OMA_EASEL_SCREENSHOT_OPEN"));
    engine.rootContext()->setContextProperty("appAuthor", QStringLiteral("lutzlstein"));
    engine.rootContext()->setContextProperty("appRepository", QStringLiteral("https://github.com/lutzlstein/oma-easel"));
    engine.rootContext()->setContextProperty("appSupport", QStringLiteral("https://ko-fi.com/lutzlstein"));
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    // For READMEs and checking the look without touching the desktop: with
    // OMA_EASEL_SCREENSHOT=<file> (and QT_QPA_PLATFORM=offscreen), save the
    // window once it has drawn and quit.
    const QString screenshot = qEnvironmentVariable("OMA_EASEL_SCREENSHOT");
    auto *screenshotWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    const QString surface = qEnvironmentVariable("OMA_EASEL_SCREENSHOT_OPEN");
    if (surface == "history" || surface == "displays")
        screenshotWindow = engine.rootObjects().first()->findChild<QQuickWindow *>("backgroundsWindow");
    // OMA_EASEL_SCREENSHOT_SIZE=<w>x<h> checks a tiled window's size.
    const QStringList shotSize = qEnvironmentVariable("OMA_EASEL_SCREENSHOT_SIZE").split('x');
    if (!screenshot.isEmpty() && shotSize.size() == 2)
        if (screenshotWindow)
            screenshotWindow->resize(shotSize.at(0).toInt(), shotSize.at(1).toInt());
    if (!screenshot.isEmpty())
        QTimer::singleShot(2500, &app, [&] {
            if (screenshotWindow)
                screenshotWindow->grabWindow().save(screenshot);
            app.quit();
        });

    return app.exec();
}
