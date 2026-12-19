#include "easel-bridge/src/lib.cxxqt.h"
#include <QCoreApplication>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QThread>
#include <QTimer>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    Composition composition;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("composition", &composition);
    QQmlComponent probe(&engine);
    probe.setData(R"(
        import QtQml
        QtObject {
            property int observed: composition.revision
            Component.onCompleted: {
                composition.stage(0, 42)
                composition.stage(1, 17)
                composition.apply()
                composition.stage(1, 99)
            }
            onObservedChanged: {
                if (observed !== 1) return
                const edited = composition.artwork(1) === 99
                composition.revert()
                Qt.exit(edited && composition.artwork(0) === 42 &&
                        composition.artwork(1) === 17 ? 0 : 1)
            }
        }
    )", QUrl());
    QObject::connect(&engine, &QQmlEngine::exit, &app, [&](int status) {
        app.exit(status);
    });
    QObject::connect(&composition, &Composition::revisionChanged, &app, [&] {
        if (QThread::currentThread() != app.thread())
            qFatal("Update delivered outside the Qt thread");
    }, Qt::DirectConnection);
    QScopedPointer<QObject> instance(probe.create());
    if (!instance) {
        qCritical() << probe.errors();
        return 2;
    }
    QTimer::singleShot(5000, &app, [&] { app.exit(3); });
    const int result = app.exec();
    if (!result)
        qInfo() << "QML / Rust snapshot and asynchronous notification passed";
    return result;
}
