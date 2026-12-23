QT += core gui testlib dbus network qml quick quickcontrols2 concurrent
CONFIG += c++17 testcase
TARGET = oma_easel_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += ../src/paths.h ../src/themelibrary.h ../src/screens.h ../src/promptbuilder.h \
           ../src/generator.h ../src/codexgenerator.h ../src/library.h ../src/backends.h ../src/settings.h ../src/keystore.h ../src/apigenerators.h \
           ../src/portalfilepicker.h ../src/previewsession.h ../src/studio.h ../src/translator.h ../src/desktopbridge.h ../src/rendererplugin.h ../src/thumbnails.h ../src/colormatch.h ../src/ownership.h
SOURCES += oma_easel_tests.cpp ../src/paths.cpp ../src/themelibrary.cpp ../src/screens.cpp \
           ../src/promptbuilder.cpp ../src/generator.cpp ../src/codexgenerator.cpp ../src/library.cpp ../src/backends.cpp ../src/settings.cpp ../src/keystore.cpp ../src/apigenerators.cpp \
           ../src/portalfilepicker.cpp ../src/previewsession.cpp ../src/studio.cpp ../src/translator.cpp ../src/desktopbridge.cpp ../src/rendererplugin.cpp ../src/thumbnails.cpp ../src/colormatch.cpp ../src/ownership.cpp

RESOURCES += ../src/resources.qrc
