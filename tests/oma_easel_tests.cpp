#include <QDir>
#include <QFile>
#include <QBuffer>
#include <QImage>
#include <QImageReader>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJSValue>
#include <QQmlExpression>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QtTest>

#include "apigenerators.h"
#include "backends.h"
#include "keystore.h"
#include "settings.h"
#include "codexgenerator.h"
#include "colormatch.h"
#include "desktopbridge.h"
#include "library.h"
#include "promptbuilder.h"
#include "rendererplugin.h"
#include "screens.h"
#include "thumbnails.h"
#include "ownership.h"
#include "studio.h"
#include "themelibrary.h"

class OmaEaselTests : public QObject {
    Q_OBJECT

private slots:
    void namesFollowOmarchy()
    {
        QCOMPARE(ThemeLibrary::displayName("tokyo-night"), QString("Tokyo Night"));
        QCOMPARE(ThemeLibrary::slugFor("Tokyo Night"), QString("tokyo-night"));
        QCOMPARE(ThemeLibrary::slugFor("tokyo-night"), QString("tokyo-night"));
    }

    void readsColors()
    {
        QTemporaryDir dir;
        write(dir.filePath("colors.toml"), "# comment\naccent = \"#7AA2F7\"\nbackground='#1a1b26'\nmode = \"dark\"\n");
        const auto colors = ThemeLibrary::readColors(dir.filePath("colors.toml"));
        QCOMPARE(colors.value("accent"), QString("#7aa2f7"));
        QCOMPARE(colors.value("background"), QString("#1a1b26"));
        QVERIFY(!colors.contains("mode"));
    }

    void userThemeOverlaysStock()
    {
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#111111\"\n");
        write(paths.stockThemes + "/nord/backgrounds/1-fjord.png", "x");
        write(paths.stockThemes + "/nord/backgrounds/2-snow.png", "x");
        write(paths.userThemes + "/nord/colors.toml", "accent = \"#222222\"\n");
        write(paths.userThemes + "/nord/backgrounds/2-snow.png", "x");
        write(paths.userBackgrounds + "/nord/3-aurora.webp", "x");
        write(paths.userBackgrounds + "/nord/notes.txt", "x");
        write(paths.userThemes + "/mine/colors.toml", "accent = \"#333333\"\n");
        write(paths.currentThemeName, "nord\n");

        const ThemeLibrary library(paths);
        QCOMPARE(library.slugs(), QStringList({"mine", "nord"}));
        QCOMPARE(library.currentSlug(), QString("nord"));

        const auto theme = library.load("Nord");
        QVERIFY(theme);
        QCOMPARE(theme->colors.value("accent"), QString("#222222"));
        QCOMPARE(theme->backgrounds.size(), 3);
        QVERIFY(theme->backgrounds.at(0).endsWith("/backgrounds/nord/3-aurora.webp"));
        QVERIFY(theme->backgrounds.contains(paths.userThemes + "/nord/backgrounds/2-snow.png"));
        QVERIFY(!library.load("missing"));
    }

    void rotatedMonitorsSwap()
    {
        const auto monitors = Screens::parse(R"([
            {"name":"DP-2","width":2560,"height":1440,"transform":1},
            {"name":"DP-3","width":3440,"height":1440,"transform":0}])");
        QCOMPARE(monitors.size(), 2);
        QCOMPARE(monitors.at(0).width, 1440);
        QCOMPARE(monitors.at(0).height, 2560);
    }

    void targetCoversLandscapeMonitors()
    {
        const Target ultrawide = Screens::target({{"DP-3", 3440, 1440}, {"DP-2", 2560, 1440}});
        QCOMPARE(ultrawide.width, 3440);
        QCOMPARE(ultrawide.height, 1440);
        QVERIFY(ultrawide.cropped.isEmpty());

        const Target mixed = Screens::target({{"DP-3", 3440, 1440}, {"DP-2", 1440, 2560}});
        QCOMPARE(mixed.width, 3440);
        QCOMPARE(mixed.cropped, QStringList({"DP-2"}));

        const Target taller = Screens::target({{"A", 1920, 1080}, {"B", 2560, 1600}});
        QCOMPARE(taller.width, 2846);
        QCOMPARE(taller.height, 1600);

        const Target none = Screens::target({});
        QCOMPARE(none.width, 3840);
        QCOMPARE(none.height, 2160);
    }

    void shapesGroupMonitorsByAspect()
    {
        const QList<Target> mixed = Screens::shapes({{"DP-2", 1440, 2560}, {"DP-3", 3440, 1440}});
        QCOMPARE(mixed.size(), 2);
        QCOMPARE(mixed.at(0).key(), QString("21x9"));
        QCOMPARE(mixed.at(0).monitors, QStringList({"DP-3"}));
        QCOMPARE(mixed.at(0).cropped, QStringList({"DP-2"}));
        QCOMPARE(mixed.at(1).key(), QString("9x16"));
        QCOMPARE(mixed.at(1).width, 1440);
        QCOMPARE(mixed.at(1).height, 2560);
        QVERIFY(mixed.at(1).portrait());

        // Close shapes share one: 16:9 and 16:10 are both made at 16:10.
        const QList<Target> close = Screens::shapes({{"A", 1920, 1080}, {"B", 2560, 1600}});
        QCOMPARE(close.size(), 1);
        QCOMPARE(close.first().monitors.size(), 2);

        QCOMPARE(Screens::shapes({}).size(), 1);
        QCOMPARE(Target::fromJson(mixed.at(1).toJson()).key(), QString("9x16"));
    }

    void savedScreensAddShapesButNeverTheMainOne()
    {
        // A laptop and a 16:9 monitor connected; another computer's monitors
        // and a phone's two panels saved. The ultrawide is the largest screen
        // of all, but a connected monitor still sets the main shape.
        const QList<Target> shapes = Screens::shapes(
            {{"eDP-2", 2560, 1600}, {"HDMI-A-1", 2560, 1440}},
            {{"tv", 3840, 2160}, {"desk-wide", 3440, 1440}, {"desk-portrait", 1440, 2560},
             {"phone", 1224, 2992}, {"phone-cover", 1080, 1272}});
        QStringList keys;
        for (const Target &shape : shapes)
            keys << shape.key();
        QCOMPARE(keys, QStringList({"16x9", "21x9", "9x16", "9x21", "4x5"}));
        // A saved screen close to a connected one shares its shape and sizes it.
        QCOMPARE(shapes.first().monitors, QStringList({"eDP-2", "HDMI-A-1", "tv"}));
        QCOMPARE(shapes.first().width, 3840);
        QCOMPARE(shapes.at(3).monitors, QStringList({"phone"}));
        QCOMPARE(shapes.at(3).width, 1224);
        QCOMPARE(shapes.at(3).height, 2992);
        QVERIFY(shapes.first().cropped.contains("phone-cover"));

        // Without saved screens nothing changes; without monitors the
        // largest saved screen leads.
        QCOMPARE(Screens::shapes({{"A", 1920, 1080}}, {}).size(), 1);
        QCOMPARE(Screens::shapes({}, {{"phone", 1224, 2992}}).first().key(), QString("9x21"));
        // A malformed saved screen is ignored.
        QCOMPARE(Screens::shapes({{"A", 1920, 1080}}, {{"broken", 0, 100}}).size(), 1);
    }

    void parsesScreenSizes()
    {
        QCOMPARE(*Screens::parseSize("1440x2560"), QSize(1440, 2560));
        QCOMPARE(*Screens::parseSize(" 3440X1440 "), QSize(3440, 1440));
        for (const char *bad : {"", "1440", "1440x", "x2560", "1440x2560x3", "-1x100", "10x10", "ax b", "99999x100"})
            QVERIFY2(!Screens::parseSize(bad), bad);
    }

    void studioMakesVersionsForSavedScreens()
    {
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#81a1c1\"\n");
        write(paths.currentThemeName, "nord\n");
        {
            Settings settings(paths.settings);
            settings.saveScreen("phone", 1224, 2992);
        }
        Studio::Options options;
        options.detectBackends = false;
        options.backend = "manual";
        options.monitors = {{"DP-3", 3440, 1440}};
        options.preview.shell = "true";
        Studio studio(paths, options);

        // The phone gets a shape to generate for, but it is no display to
        // preview on or apply to.
        QStringList keys;
        for (const QVariant &shape : studio.displays())
            keys << shape.toMap().value("key").toString();
        QCOMPARE(keys, QStringList({"21x9", "9x21"}));
        QCOMPARE(studio.monitors().size(), 1);
        QCOMPARE(studio.monitors().first().toMap().value("name").toString(), QString("DP-3"));
    }

    void portraitPromptsAndCompanions()
    {
        const Target portrait{1440, 2560, {}};
        const QString prompt = PromptBuilder::build("harbor", {}, 0, portrait);
        QVERIFY(prompt.contains("Tall portrait composition at 9:16 (1440x2560)"));
        const QString companion = PromptBuilder::build("harbor", {}, 1, portrait, "ignored", true);
        QVERIFY(companion.contains("Paint the same scene again for a tall portrait screen"));
        QVERIFY(!companion.contains("ignored"));
        // A companion in a set paints its own scene to match the main.
        const QString matched = PromptBuilder::buildCompanion("a lighthouse", {"#16242d", "#8bc9eb"}, "dark, cool, muted blue", 1, portrait);
        QVERIFY(matched.contains("main wallpaper of a matching set"));
        QVERIFY(matched.contains("companion for a tall portrait screen"));
        QVERIFY(matched.contains("Scene: a lighthouse"));
        QVERIFY(matched.contains("(1440x2560)"));
        QVERIFY(matched.contains("composed again for this frame"));
        // Its colors are the main's, not the theme's.
        QVERIFY(matched.contains("main wallpaper's exact colors"));
        QVERIFY(matched.contains("overall tone is dark, cool, muted blue"));
        QVERIFY(matched.contains("#16242d, #8bc9eb"));
        QVERIFY(!matched.contains("theme colors"));
        // The Companion panel's relationships say how it relates to the main.
        QVERIFY(PromptBuilder::buildCompanion("a lighthouse", {}, {}, 1, portrait, "extend").contains("beyond its edges"));
        QVERIFY(PromptBuilder::buildCompanion("a lighthouse", {}, {}, 1, portrait, "view").contains("another viewpoint"));
        const QString complement = PromptBuilder::buildCompanion("a lighthouse", {}, {}, 1, portrait, "complement");
        QVERIFY(complement.contains("complements the main wallpaper"));
        QVERIFY(!complement.contains("composed again"));
    }

    void generatesForEachShapeAndKeepsVersions()
    {
        if (QStandardPaths::findExecutable("magick").isEmpty())
            QSKIP("ImageMagick is not installed.");
        QTemporaryDir dir;
        qputenv("XDG_DATA_HOME", dir.filePath("data-home").toUtf8());
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#81a1c1\"\n");
        write(paths.currentThemeName, "nord\n");
        QImage image(60, 60, QImage::Format_RGB32);
        image.fill(Qt::green);
        QVERIFY(image.save(dir.filePath("fixture.png")));
        const QString codex = dir.filePath("fake-codex");
        write(codex, "#!/bin/sh\n"
                     "while [ $# -gt 0 ]; do [ \"$1\" = --output-last-message ] && out=\"$2\"; shift; done\n"
                     "dest='" + paths.codexImages.toUtf8() + "'/run-$$/image.png\n"
                     "mkdir -p \"$(dirname \"$dest\")\" && cp '" + dir.filePath("fixture.png").toUtf8() + "' \"$dest\"\n"
                     "echo \"$dest\" > \"$out\"\n");
        QVERIFY(QFile::setPermissions(codex, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        Target wide{120, 50, {}, {"DP-3"}};
        Target tall{50, 90, {}, {"DP-2"}};
        Studio::Options options;
        options.detectBackends = false;
        options.backend = "codex";
        options.codex = codex;
        options.shapes = {wide, tall};
        options.preview.shell = "true";
        Studio studio(paths, options);
        QCOMPARE(studio.displays().size(), 2);
        QCOMPARE(studio.enabledDisplays(), 2);

        // One grid per shape, each with its own prompt.
        studio.setScene("green hills");
        studio.setCount(2);
        studio.generate();
        QCOMPARE(studio.candidates().size(), 4);
        QTRY_VERIFY_WITH_TIMEOUT(!studio.busy(), 10000);
        const QVariantList sections = studio.sections();
        QCOMPARE(sections.size(), 2);
        QCOMPARE(sections.at(0).toMap().value("key").toString(), QString("21x9"));
        QCOMPARE(sections.at(1).toMap().value("indices").toList(), QVariantList({2, 3}));
        QVERIFY(studio.candidates().at(2).toMap().value("variant").toBool());
        const QString batch = QFileInfo(studio.candidates().at(0).toMap().value("path").toString()).absolutePath();
        const QJsonObject info = Library::readBatch(batch);
        QVERIFY(info.value("shapes").toArray().at(1).toObject().value("prompt").toString().contains("Tall portrait"));

        // Keeping the portrait candidate pairs it with the one main image kept.
        studio.keep(0);
        const QString main = studio.candidates().at(0).toMap().value("keptAs").toString();
        QVERIFY(main.endsWith("/nord/1-green-hills.webp"));
        studio.keep(2);
        const QString version = studio.candidates().at(2).toMap().value("keptAs").toString();
        QCOMPARE(version, paths.userBackgrounds + "/nord/9x16/1-green-hills.webp");
        QCOMPARE(QImage(version).size(), QSize(50, 90));
        QCOMPARE(studio.backgrounds().first().toMap().value("variants").toStringList(), QStringList({"9x16"}));
        // Versions stay out of the theme's own list, and so out of Omarchy's cycle.
        QCOMPARE(studio.backgrounds().size(), 1);

        // With two main images kept, the window has to ask.
        studio.keep(1);
        QSignalSpy asked(&studio, &Studio::pairNeeded);
        studio.keep(3);
        QCOMPARE(asked.size(), 1);
        studio.keepVariant(3, main);
        QCOMPARE(studio.candidates().at(3).toMap().value("state").toString(), QString("kept"));

        // A companion recomposes one candidate for the other shapes, and its
        // results pair with that candidate's background.
        studio.companion(0);
        QCOMPARE(studio.candidates().size(), 2);
        QVERIFY(studio.candidates().at(0).toMap().value("variant").toBool());
        QTRY_VERIFY_WITH_TIMEOUT(!studio.busy(), 10000);
        const QString companionBatch = QFileInfo(studio.candidates().at(0).toMap().value("path").toString()).absolutePath();
        QVERIFY(Library::readBatch(companionBatch).value("prompt").toString().contains("Paint the same scene again"));
        studio.keep(0);
        QCOMPARE(studio.candidates().at(0).toMap().value("keptAs").toString(), version);

        // Only one shape on: generating makes just that grid. The last shape
        // can't be turned off.
        studio.toggleDisplay("9x16");
        QCOMPARE(studio.enabledDisplays(), 1);
        studio.toggleDisplay("21x9");
        QCOMPARE(studio.enabledDisplays(), 1);

        // Removing a background takes its versions with it.
        studio.removeBackground(main);
        QVERIFY(!QFileInfo::exists(version));
        qunsetenv("XDG_DATA_HOME");
    }

    void companionsForStoredBackgrounds()
    {
        if (QStandardPaths::findExecutable("magick").isEmpty())
            QSKIP("ImageMagick is not installed.");
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#81a1c1\"\n");
        write(paths.currentThemeName, "nord\n");
        // One background already fits the wide screen; one fits neither.
        QDir().mkpath(paths.stockThemes + "/nord/backgrounds");
        QImage wideImage(240, 100, QImage::Format_RGB32), plainImage(160, 90, QImage::Format_RGB32);
        wideImage.fill(Qt::blue);
        plainImage.fill(Qt::gray);
        const QString wideBackground = paths.stockThemes + "/nord/backgrounds/1-fjord.png";
        const QString plainBackground = paths.stockThemes + "/nord/backgrounds/2-plain.png";
        QVERIFY(wideImage.save(wideBackground));
        QVERIFY(plainImage.save(plainBackground));
        QImage fixture(60, 60, QImage::Format_RGB32);
        fixture.fill(Qt::green);
        QVERIFY(fixture.save(dir.filePath("fixture.png")));
        const QString codex = dir.filePath("fake-codex");
        write(codex, "#!/bin/sh\n"
                     "while [ $# -gt 0 ]; do [ \"$1\" = --output-last-message ] && out=\"$2\"; shift; done\n"
                     "dest='" + paths.codexImages.toUtf8() + "'/run-$$/image.png\n"
                     "mkdir -p \"$(dirname \"$dest\")\" && cp '" + dir.filePath("fixture.png").toUtf8() + "' \"$dest\"\n"
                     "echo \"$dest\" > \"$out\"\n");
        QVERIFY(QFile::setPermissions(codex, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        Studio::Options options;
        options.detectBackends = false;
        options.backend = "codex";
        options.codex = codex;
        options.shapes = {Target{120, 50, {}, {"DP-3"}}, Target{50, 90, {}, {"DP-2"}}};
        options.preview.shell = "true";
        Studio studio(paths, options);

        QCOMPARE(studio.companionPlan(wideBackground), QString("DP-2 9:16"));
        QCOMPARE(studio.companionPlan(plainBackground), QString("DP-3 21:9 · DP-2 9:16"));

        // Only the screen the image doesn't fit gets candidates, and keeping
        // one saves it as that background's version.
        studio.setCount(2);
        studio.companionForBackground(wideBackground);
        QCOMPARE(studio.candidates().size(), 2);
        QVERIFY(studio.candidates().at(0).toMap().value("variant").toBool());
        QTRY_VERIFY_WITH_TIMEOUT(!studio.busy(), 10000);
        studio.keep(1);
        QCOMPARE(studio.candidates().at(1).toMap().value("keptAs").toString(),
                 paths.userBackgrounds + "/nord/9x16/1-fjord.webp");
        QCOMPARE(studio.backgrounds().first().toMap().value("variants").toStringList(), QStringList({"9x16"}));

        studio.companionForBackground(plainBackground);
        QCOMPARE(studio.candidates().size(), 4);
        QTRY_VERIFY_WITH_TIMEOUT(!studio.busy(), 10000);
    }

    void promptCarriesSceneColorsAndShape()
    {
        const Target target = Screens::target({{"DP-3", 3440, 1440}});
        const QString prompt = PromptBuilder::build("  misty harbor at dawn ",
                                                    {{"background", "#0b0701"}, {"accent", "#eac018"}}, 2, target);
        QVERIFY(prompt.contains("Scene: misty harbor at dawn"));
        QVERIFY(prompt.contains("background #0b0701, accent #eac018"));
        QVERIFY(prompt.contains("The 2 attached images are style references"));
        QVERIFY(prompt.contains("21:9 (3440x1440)"));
        QVERIFY(!PromptBuilder::build("x", {}, 0, target).contains("reference"));
    }

    void codexArgumentsKeepThePromptLast()
    {
        const QStringList arguments = CodexGenerator::arguments({"paint", {"/a.png", "/b.png"}, "/out.png"},
                                                                "/work", "/work/last.txt");
        QCOMPARE(arguments.first(), QString("exec"));
        QCOMPARE(arguments.count("--image"), 2);
        QCOMPARE(arguments.at(arguments.size() - 2), QString("--"));
        QVERIFY(arguments.last().endsWith("paint"));
    }

    void findsCodexImagePath()
    {
        const QString root = "/home/u/.codex/generated_images";
        QCOMPARE(CodexGenerator::findImagePath(root + "/abc/exec-1.png\n", root), root + "/abc/exec-1.png");
        QCOMPARE(CodexGenerator::findImagePath("Saved to `" + root + "/abc/exec-2.png`.", root),
                 root + "/abc/exec-2.png");
        QCOMPARE(CodexGenerator::findImagePath("/tmp/generated_images/x.png", root), QString());
        QCOMPARE(CodexGenerator::findImagePath("no image", root), QString());
    }

    void namesAndNumbers()
    {
        QCOMPARE(Library::slugify("Misty harbor at dawn, fishing boats!"), QString("misty-harbor-dawn-fishing-boats"));
        QCOMPARE(Library::slugify("!!!"), QString("background"));
        QCOMPARE(Library::slugify("a quiet mountain lake at dusk with a boat"), QString("quiet-mountain-lake-dusk-boat"));
        QCOMPARE(Library::slugify("the end"), QString("end"));
        QCOMPARE(Library::slugify("of the"), QString("of-the"));
        QCOMPARE(Library::nextNumber({"1-a.webp", "/x/3-b.png", "c.jpg"}), 4);
        QCOMPARE(Library::nextNumber({"a.jpg", "b.jpg"}), 3);
        QCOMPARE(Library::nextNumber({}), 1);
    }

    void detectsCodexLogin()
    {
        QTemporaryDir dir;
        const QString loggedIn = dir.filePath("codex-in"), loggedOut = dir.filePath("codex-out");
        write(loggedIn, "#!/bin/sh\necho 'Logged in using ChatGPT'\n");
        write(loggedOut, "#!/bin/sh\necho 'Not logged in'\nexit 1\n");
        for (const QString &script : {loggedIn, loggedOut})
            QVERIFY(QFile::setPermissions(script, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        QVERIFY(Backends::codex(loggedIn).available);
        QCOMPARE(Backends::codex(loggedIn).detail, QString("Logged in using ChatGPT"));
        QVERIFY(!Backends::codex(loggedOut).available);
        QVERIFY(!Backends::codex(dir.filePath("missing")).available);
    }

    void fallsBackToManual()
    {
        QCOMPARE(Backends::preferred({{"codex", false, ""}, {"openai", false, ""}, Backends::manual()}), QString("manual"));
        QCOMPARE(Backends::preferred({{"codex", true, ""}, Backends::manual()}), QString("codex"));
        const QString steps = Backends::manualSteps("nord", 2);
        QVERIFY(steps.contains("Attach the 2 reference image(s)"));
        QVERIFY(steps.contains("oma-easel import <file> --theme nord"));
        QVERIFY(!Backends::manualSteps("nord", 0).contains("Attach"));
    }

    void importsImagesAsCandidates()
    {
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        QImage image(64, 32, QImage::Format_RGB32);
        image.fill(Qt::darkGreen);
        QVERIFY(image.save(dir.filePath("download.jpg")));
        write(dir.filePath("notes.txt"), "not an image");

        QString error;
        const QString batch = Library(paths).createBatch("nord", {{"backend", "manual"}}, &error);
        const QStringList imported = Library::importInto(batch, {dir.filePath("download.jpg")}, &error);
        QCOMPARE(imported, QStringList({Library::candidatePath(batch, 0)}));
        QCOMPARE(QImage(imported.first()).size(), QSize(64, 32));
        QVERIFY(QFileInfo::exists(dir.filePath("download.jpg")));
        // The copy lives in the artwork library and remembers its source.
        QVERIFY(batch.startsWith(paths.artwork + "/nord/"));
        const QJsonObject source = Library::readBatch(batch).value("imports").toObject().value("candidate-1.png").toObject();
        QCOMPARE(source.value("source").toString(), dir.filePath("download.jpg"));
        QVERIFY(!source.value("importedAt").toString().isEmpty());

        // A second import continues the numbering; a non-image is refused.
        QCOMPARE(Library::importInto(batch, {dir.filePath("download.jpg")}, &error).first(), Library::candidatePath(batch, 1));
        QVERIFY(Library::importInto(batch, {dir.filePath("notes.txt")}, &error).isEmpty());
        QVERIFY(error.contains("notes.txt"));
    }

    void migratesCacheBatchesOnce()
    {
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        const QString old = paths.cache + "/nord/20260101-120000-000";
        write(old + "/batch.json", QJsonDocument(QJsonObject{{"scene", "lake"}, {"references", QJsonArray{old + "/candidate-1.png"}}}).toJson());
        QImage image(64, 32, QImage::Format_RGB32);
        image.fill(Qt::darkBlue);
        QVERIFY(image.save(old + "/candidate-1.png"));
        // A kept master records the candidate it came from; Qt's own caches
        // sit beside the batches and stay.
        write(paths.data + "/nord/1-lake.json", QJsonDocument(QJsonObject{{"candidate", old + "/candidate-1.png"}}).toJson());
        write(paths.cache + "/qmlcache/x.qmlc", "cache");

        QCOMPARE(Library::migrateCache(paths), 1);
        const QString now = paths.artwork + "/nord/20260101-120000-000";
        QCOMPARE(QImage(now + "/candidate-1.png").size(), QSize(64, 32));
        QVERIFY(!QFileInfo::exists(old));
        QVERIFY(QFileInfo::exists(paths.cache + "/qmlcache/x.qmlc"));
        QCOMPARE(Library::readBatch(now).value("references").toArray().first().toString(), now + "/candidate-1.png");
        QFile sidecar(paths.data + "/nord/1-lake.json");
        QVERIFY(sidecar.open(QIODevice::ReadOnly));
        QCOMPARE(QJsonDocument::fromJson(sidecar.readAll()).object().value("candidate").toString(), now + "/candidate-1.png");

        // Only once: a batch that appears in the cache later stays there.
        write(paths.cache + "/nord/later/batch.json", "{}");
        QCOMPARE(Library::migrateCache(paths), 0);
        QVERIFY(QFileInfo::exists(paths.cache + "/nord/later/batch.json"));
    }

    void studioManualFlow()
    {
        if (QStandardPaths::findExecutable("magick").isEmpty())
            QSKIP("ImageMagick is not installed.");
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "background = \"#2e3440\"\naccent = \"#81a1c1\"\n");
        write(paths.stockThemes + "/nord/backgrounds/1-fjord.png", "x");
        write(paths.currentThemeName, "nord\n");
        Studio::Options options;
        options.detectBackends = false;  // manual, without asking Codex
        options.target = Target{120, 50, {}};
        Studio studio(paths, options);
        QCOMPARE(studio.themeSlug(), QString("nord"));
        QVERIFY(studio.manual());

        // An empty scene is refused; a real one yields the prompt and steps.
        studio.generate();
        QVERIFY(studio.manualPrompt().isEmpty());
        studio.setScene("Frozen fjord");
        studio.toggleReference(paths.stockThemes + "/nord/backgrounds/1-fjord.png");
        studio.generate();
        QVERIFY(studio.manualPrompt().contains("Scene: Frozen fjord"));
        QVERIFY(studio.manualPrompt().contains("The attached image is a style reference"));
        QVERIFY(studio.manualSteps().contains("Attach the 1 reference"));

        // Import, keep, then the kept image shows among the theme's backgrounds.
        QImage image(240, 100, QImage::Format_RGB32);
        image.fill(Qt::darkCyan);
        QVERIFY(image.save(dir.filePath("made-elsewhere.png")));
        QVERIFY(image.save(dir.filePath("second.png")));
        studio.importFiles({dir.filePath("made-elsewhere.png"), dir.filePath("second.png")});
        QCOMPARE(studio.candidates().size(), 2);
        QCOMPARE(studio.unkept(), 2);
        studio.keep(0);
        QCOMPARE(studio.candidates().at(0).toMap().value("state").toString(), QString("kept"));
        QCOMPARE(studio.unkept(), 1);
        QCOMPARE(studio.backgrounds().size(), 2);
        QVERIFY(QFileInfo::exists(paths.userBackgrounds + "/nord/2-frozen-fjord.webp"));

        // Discard drops the candidate; vary makes the kept one the only reference.
        studio.discard(1);
        QCOMPARE(studio.candidates().size(), 1);
        studio.vary(0);
        QCOMPARE(studio.references().size(), 1);
        QVERIFY(studio.references().first().endsWith("candidate-1.png"));
    }

    void emptyWorkspaceSkipsBusyOnes()
    {
        QCOMPARE(PreviewSession::emptyWorkspace(R"([{"id":1,"windows":2},{"id":2,"windows":0},{"id":3,"windows":1}])"), 2);
        QCOMPARE(PreviewSession::emptyWorkspace(R"([{"id":1,"windows":1},{"id":2,"windows":1},{"id":-98,"windows":1}])"), 3);
        QCOMPARE(PreviewSession::emptyWorkspace("[]"), 1);
    }

    void previewKeepsOrRestores_data()
    {
        QTest::addColumn<QByteArray>("answer");
        QTest::addColumn<bool>("keep");
        QTest::newRow("keep") << QByteArray("k") << true;
        QTest::newRow("exit") << QByteArray("x") << false;
    }

    void previewKeepsOrRestores()
    {
        if (QStandardPaths::findExecutable("magick").isEmpty())
            QSKIP("ImageMagick is not installed.");
        QFETCH(QByteArray, answer);
        QFETCH(bool, keep);
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#81a1c1\"\n");
        write(paths.currentThemeName, "nord\n");
        write(dir.filePath("previous.png"), "x");
        QVERIFY(QFile::link(dir.filePath("previous.png"), dir.filePath("background")));

        // Fakes for everything that would touch the desktop: the background
        // setter and hyprctl log their calls, and the "terminal" runs the
        // prompt script without gum and answers it.
        const QString setLog = dir.filePath("set.log"), hyprLog = dir.filePath("hypr.log");
        auto script = [&](const QString &name, const QByteArray &body) {
            write(dir.filePath(name), "#!/bin/sh\n" + body);
            QVERIFY(QFile::setPermissions(dir.filePath(name), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        };
        script("bg-set", "echo \"$1\" >> '" + setLog.toUtf8() + "'\n");
        script("hyprctl", "echo \"$*\" >> '" + hyprLog.toUtf8() + "'\necho '[]'\n");
        script("terminal", "echo " + answer + " | PATH=/nonexistent /bin/bash \"$5\"\n");

        Studio::Options options;
        options.detectBackends = false;
        options.target = Target{120, 50, {}};
        options.preview = {dir.filePath("hyprctl"), dir.filePath("bg-set"), dir.filePath("terminal"), dir.filePath("background")};
        Studio studio(paths, options);
        QImage image(60, 25, QImage::Format_RGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(dir.filePath("candidate.png")));
        studio.setScene("red sky");
        studio.importFiles({dir.filePath("candidate.png")});
        studio.preview(0);
        QCOMPARE(studio.previewing(), 0);
        QTRY_COMPARE(studio.previewing(), -1);

        auto lines = [](const QString &path) {
            QFile file(path);
            return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).trimmed().split('\n') : QStringList();
        };
        QTRY_COMPARE(lines(setLog).size(), 2);
        const QStringList sets = lines(setLog);
        QVERIFY(sets.at(0).endsWith("candidate-1.png"));
        if (keep) {
            QCOMPARE(studio.candidates().at(0).toMap().value("state").toString(), QString("kept"));
            QVERIFY(sets.at(1).endsWith("1-red-sky.webp"));
        } else {
            QCOMPARE(studio.candidates().at(0).toMap().value("state").toString(), QString("ready"));
            QCOMPARE(sets.at(1), dir.filePath("previous.png"));
        }
        QVERIFY(lines(hyprLog).join('\n').contains("hl.dsp.focus({ workspace = \"1\" })"));
    }

    // A version is previewed on its own monitor beside the background it
    // pairs with; keeping it sets that background, so each screen shows its
    // own shape of the pair.
    void previewShowsVersionOnItsScreen()
    {
        if (QStandardPaths::findExecutable("magick").isEmpty())
            QSKIP("ImageMagick is not installed.");
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#81a1c1\"\n");
        write(paths.currentThemeName, "nord\n");
        QDir().mkpath(paths.stockThemes + "/nord/backgrounds");
        QImage wide(240, 100, QImage::Format_RGB32);
        wide.fill(Qt::blue);
        const QString background = paths.stockThemes + "/nord/backgrounds/1-fjord.png";
        QVERIFY(wide.save(background));
        write(dir.filePath("previous.png"), "x");
        QVERIFY(QFile::link(dir.filePath("previous.png"), dir.filePath("background")));

        const QString setLog = dir.filePath("set.log"), shellLog = dir.filePath("shell.log");
        auto script = [&](const QString &name, const QByteArray &body) {
            write(dir.filePath(name), "#!/bin/sh\n" + body);
            QVERIFY(QFile::setPermissions(dir.filePath(name), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        };
        script("bg-set", "echo \"$1\" >> '" + setLog.toUtf8() + "'\n");
        script("hyprctl", "echo '[]'\n");
        script("terminal", "echo k | PATH=/nonexistent /bin/bash \"$5\"\n");
        // A renderer that shows versions per screen answers `background shown`.
        script("shell", "echo \"$*\" >> '" + shellLog.toUtf8() + "'\n"
                        "[ \"$2\" = shown ] && printf 'DP-2\\tx\\nDP-3\\ty\\n'\nexit 0\n");

        Studio::Options options;
        options.detectBackends = false;
        options.shapes = {Target{120, 50, {}, {"DP-3"}}, Target{50, 90, {}, {"DP-2"}}};
        options.preview = {dir.filePath("hyprctl"), dir.filePath("bg-set"), dir.filePath("terminal"),
                           dir.filePath("background"), dir.filePath("shell")};
        Studio studio(paths, options);
        QImage tall(50, 90, QImage::Format_RGB32);
        tall.fill(Qt::red);
        QVERIFY(tall.save(dir.filePath("tall.png")));
        studio.setScene("fjord");
        studio.importFiles({dir.filePath("tall.png")});
        QVERIFY(studio.candidates().at(0).toMap().value("variant").toBool());

        // Nothing pairs automatically here, so preview leaves the desktop's
        // background alone and puts the candidate on DP-2 only; keeping asks.
        QSignalSpy asked(&studio, &Studio::pairNeeded);
        studio.preview(0);
        QTRY_COMPARE(studio.previewing(), -1);
        QCOMPARE(asked.size(), 1);
        auto lines = [](const QString &path) {
            QFile file(path);
            return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).trimmed().split('\n') : QStringList();
        };
        QTRY_VERIFY(lines(shellLog).join('\n').contains("clearScreens"));
        QVERIFY(lines(shellLog).join('\n').contains("-q background setScreen DP-2 " + studio.candidates().at(0).toMap().value("path").toString()));
        QTRY_COMPARE(lines(setLog), QStringList({dir.filePath("previous.png")}));

        // Once paired, previewing again and keeping sets the pair.
        studio.keepVariant(0, background);
        QTRY_VERIFY(lines(shellLog).join('\n').contains("rescanVersions"));
        studio.preview(0);
        QTRY_COMPARE(studio.previewing(), -1);
        QTRY_VERIFY(lines(setLog).contains(background));
        QCOMPARE(lines(setLog).last(), background);
    }

    void appliesHistoryPairsToDisplays()
    {
        if (QStandardPaths::findExecutable("magick").isEmpty())
            QSKIP("ImageMagick is not installed.");
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#81a1c1\"\n");
        write(paths.stockThemes + "/other/colors.toml", "accent = \"#ffffff\"\n");
        write(paths.currentThemeName, "nord\n");
        Target wide{120, 50, {}, {"DP-3", "HDMI-A-1"}}, tall{50, 90, {}, {"DP-2"}};
        const QString batch = paths.artwork + "/other/01-main";
        write(batch + "/batch.json", QJsonDocument(QJsonObject{{"scene", "green hills"}, {"target", wide.toJson()}}).toJson());
        const QString main = Library::candidatePath(batch, 0);
        QImage landscape(240, 100, QImage::Format_RGB32), portrait(50, 90, QImage::Format_RGB32);
        landscape.fill(Qt::blue);
        portrait.fill(Qt::yellow);
        QVERIFY(landscape.save(main));
        const QString companions = paths.artwork + "/other/02-companions";
        write(companions + "/batch.json", QJsonDocument(QJsonObject{{"scene", "green hills"}, {"target", tall.toJson()},
                                                                         {"companionOf", main}}).toJson());
        const QString companion = Library::candidatePath(companions, 0);
        QVERIFY(portrait.save(companion));
        const QString unrelated = paths.stockThemes + "/nord/backgrounds/1-stock.png";
        QDir().mkpath(QFileInfo(unrelated).absolutePath());
        QVERIFY(landscape.save(unrelated));
        QVERIFY(QFile::link(unrelated, dir.filePath("background")));
        const QString commandLog = dir.filePath("commands.log");
        auto script = [&](const QString &name, const QByteArray &body) {
            write(dir.filePath(name), "#!/bin/sh\n" + body);
            QVERIFY(QFile::setPermissions(dir.filePath(name), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        };
        // The fake renderer reads the real saved set, just as the desktop does.
        script("bg-set", "echo set >> '" + commandLog.toUtf8() + "'\n"
                         "ln -sfn \"$1\" '" + dir.filePath("background").toUtf8() + "'\n");
        script("shell", "echo \"$*\" >> '" + commandLog.toUtf8() + "'\n"
                        "if [ \"$2\" = shown ]; then\n"
                        "  base=$(readlink '" + dir.filePath("background").toUtf8() + "')\n"
                        "  version='" + paths.userBackgrounds.toUtf8() + "/nord/9x16/'$(basename \"$base\")\n"
                        "  [ -f \"$version\" ] || version=$base\n"
                        "  printf 'DP-3\\t%s\\nHDMI-A-1\\t%s\\nDP-2\\t%s\\n' \"$base\" \"$base\" \"$version\"\n"
                        "fi\nexit 0\n");
        Studio::Options options;
        options.detectBackends = false;
        options.monitors = {{"DP-3", 120, 50}, {"HDMI-A-1", 120, 50}, {"DP-2", 50, 90}};
        options.shapes = {wide, tall};
        options.preview = {"true", dir.filePath("bg-set"), "true", dir.filePath("background"), dir.filePath("shell")};
        Studio studio(paths, options);
        studio.loadTheme("other");
        studio.openBatch(batch);
        QCOMPARE(studio.backgroundHistory().size(), 2); // Stock backgrounds are excluded.
        const auto plan = studio.displayPlan(main);
        QCOMPARE(plan.value("DP-3").toString(), main);
        QCOMPARE(plan.value("HDMI-A-1").toString(), main);
        QCOMPARE(plan.value("DP-2").toString(), companion);
        QCOMPARE(studio.displayPlan(companion), plan);
        QCOMPARE(studio.backgroundHistory().first().toMap().value("companionOf").toString(), main);

        // Missing choices and conflicting same-shape choices change nothing.
        auto invalid = plan;
        invalid.remove("DP-2");
        studio.applyDisplayPlan(invalid);
        QVERIFY(studio.message().contains("Choose a history image"));
        invalid = plan;
        invalid.insert("HDMI-A-1", companion);
        studio.applyDisplayPlan(invalid);
        QVERIFY(studio.message().contains("same shape"));
        QVERIFY(!QFileInfo::exists(paths.userBackgrounds + "/nord"));

        studio.applyDisplayPlan(plan);
        QTRY_VERIFY(!studio.applyingBackgrounds());
        QCOMPARE(studio.message(), QString("Background and companions applied to every display."));
        QCOMPARE(studio.candidates().first().toMap().value("state").toString(), QString("kept"));
        const QString exported = paths.userBackgrounds + "/nord/2-green-hills.webp";
        const QString version = paths.userBackgrounds + "/nord/9x16/2-green-hills.webp";
        QCOMPARE(QFileInfo(dir.filePath("background")).symLinkTarget(), exported);
        QCOMPARE(QImage(exported).size(), QSize(120, 50));
        QCOMPARE(QImage(version).size(), QSize(50, 90));
        QVERIFY(!QFileInfo::exists(paths.userBackgrounds + "/other"));
        const auto monitors = studio.monitors();
        QCOMPARE(monitors.at(2).toMap().value("shown").toString(), version);
        QFile log(commandLog);
        QVERIFY(log.open(QIODevice::ReadOnly));
        const auto commands = log.readAll();
        QVERIFY(commands.indexOf("clearScreens") < commands.indexOf("rescanVersions"));
        QVERIFY(commands.indexOf("rescanVersions") < commands.indexOf("set\n"));
        QVERIFY(commands.indexOf("setInstant") > commands.indexOf("set\n"));

        // Applying again reuses saved exports and restores manual links.
        studio.applyDisplayPlan(plan);
        QTRY_VERIFY(!studio.applyingBackgrounds());
        QCOMPARE(QDir(paths.userBackgrounds + "/nord").entryList({"*.webp"}, QDir::Files).size(), 1);
        const QString alternative = Library::candidatePath(companions, 1);
        QVERIFY(portrait.save(alternative));
        studio.reloadHistory();
        QCOMPARE(studio.displayPlan(main).value("DP-2").toString(), companion); // Kept companion wins.
        auto changed = plan;
        changed.insert("DP-2", alternative);
        studio.applyDisplayPlan(changed);
        QTRY_VERIFY(!studio.applyingBackgrounds());
        QCOMPARE(studio.displayPlan(main).value("DP-2").toString(), alternative);
        Studio reopened(paths, options);
        reopened.loadTheme("other");
        QCOMPARE(reopened.displayPlan(main).value("DP-2").toString(), alternative);

        // A renderer command failure never reports a successful apply.
        script("shell", "[ \"$2\" = shown ] && printf 'DP-3\\tx\\nHDMI-A-1\\ty\\nDP-2\\tz\\n'\nexit 1\n");
        studio.applyDisplayPlan(changed);
        QVERIFY(studio.message().startsWith("Could not apply backgrounds:"));
        QVERIFY(!studio.applyingBackgrounds());

        script("shell", "[ \"$2\" = shown ] && printf 'DP-3\\tx\\nHDMI-A-1\\ty\\nDP-2\\tz\\n'\nexit 0\n");
        studio.applyDisplayPlan(changed);
        QTRY_VERIFY_WITH_TIMEOUT(!studio.applyingBackgrounds(), 7000);
        QVERIFY(studio.message().contains("did not confirm"));
        QVERIFY(studio.message().contains("DP-2"));
    }

    void historyPairAmbiguityAndRendererFallback()
    {
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#81a1c1\"\n");
        write(paths.currentThemeName, "nord\n");
        Target wide{120, 50, {}, {"DP-3"}}, tall{50, 90, {}, {"DP-2"}};
        const QString batch = paths.artwork + "/nord/01";
        write(batch + "/batch.json", QJsonDocument(QJsonObject{{"target", wide.toJson()}}).toJson());
        QImage image(120, 50, QImage::Format_RGB32);
        image.fill(Qt::blue);
        const QString main = Library::candidatePath(batch, 0);
        QVERIFY(image.save(main));
        const QString companions = paths.artwork + "/nord/02";
        write(companions + "/batch.json", QJsonDocument(QJsonObject{{"target", tall.toJson()}, {"companionOf", main}}).toJson());
        const QString first = Library::candidatePath(companions, 0);
        QVERIFY(image.save(first));
        QVERIFY(image.save(Library::candidatePath(companions, 1)));
        Studio::Options options;
        options.detectBackends = false;
        options.shapes = {wide, tall};
        options.monitors = {{"DP-3", 120, 50}, {"DP-2", 50, 90}};
        options.preview.shell = "true";
        options.preview.setBackground = "false";
        options.preview.currentBackgroundLink = dir.filePath("background");
        Studio studio(paths, options);
        auto plan = studio.displayPlan(main);
        QVERIFY(plan.value("DP-2").toString().isEmpty());
        plan.insert("DP-2", first);
        studio.applyDisplayPlan(plan);
        QVERIFY(studio.message().contains("per-screen renderer is required"));
        QVERIFY(!QFileInfo::exists(paths.userBackgrounds + "/nord"));
        QVERIFY(!studio.applyingBackgrounds());
    }

    void historyRemembersBatchesAndPrompts()
    {
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#81a1c1\"\n");
        write(paths.currentThemeName, "nord\n");
        Studio::Options options;
        options.detectBackends = false;
        options.target = Target{120, 50, {}};
        Studio studio(paths, options);
        QImage image(60, 25, QImage::Format_RGB32);
        image.fill(Qt::blue);
        QVERIFY(image.save(dir.filePath("a.png")));

        studio.setScene("blue lake");
        studio.importFiles({dir.filePath("a.png")});
        QCOMPARE(studio.history().size(), 1);
        const QVariantMap batch = studio.history().first().toMap();
        QCOMPARE(batch.value("scene").toString(), QString("blue lake"));
        const QString candidate = batch.value("candidates").toList().first().toMap().value("path").toString();

        // A candidate can be a reference, and reopening the batch restores its scene.
        studio.toggleReference(candidate);
        QCOMPARE(studio.extraReferences().size(), 1);
        studio.setScene("something else");
        studio.openBatch(batch.value("batch").toString());
        QCOMPARE(studio.scene(), QString("blue lake"));
        QCOMPARE(studio.batchScene(), QString("blue lake"));
        QVERIFY(studio.candidates().first().toMap().value("reference").toBool());
    }

    void variationPromptKeepsTheCandidate()
    {
        const Target target{3440, 1440, {}};
        const QString varied = PromptBuilder::build("lake", {}, 1, target, "warmer light");
        QVERIFY(varied.contains("starting point"));
        QVERIFY(varied.contains("change only this: warmer light."));
        QVERIFY(!varied.contains("style reference only"));
        QVERIFY(PromptBuilder::build("lake", {}, 1, target).contains("style reference only"));
    }

    void generationOutlivesThemeSwitch()
    {
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#81a1c1\"\n");
        write(paths.stockThemes + "/gruvbox/colors.toml", "accent = \"#d79921\"\n");
        write(paths.currentThemeName, "nord\n");
        QImage image(60, 25, QImage::Format_RGB32);
        image.fill(Qt::green);
        QVERIFY(image.save(dir.filePath("fixture.png")));

        // A fake codex: waits a moment, "generates" by copying a fixture into
        // the image folder, and replies with the path like the real one.
        const QString codex = dir.filePath("fake-codex");
        write(codex, "#!/bin/sh\n"
                     "while [ $# -gt 0 ]; do [ \"$1\" = --output-last-message ] && out=\"$2\"; shift; done\n"
                     "sleep 1\n"
                     "dest='" + paths.codexImages.toUtf8() + "'/run-$$/image.png\n"
                     "mkdir -p \"$(dirname \"$dest\")\" && cp '" + dir.filePath("fixture.png").toUtf8() + "' \"$dest\"\n"
                     "echo \"$dest\" > \"$out\"\n");
        QVERIFY(QFile::setPermissions(codex, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        Studio::Options options;
        options.detectBackends = false;
        options.backend = "codex";
        options.codex = codex;
        options.target = Target{120, 50, {}};
        Studio studio(paths, options);
        studio.setScene("green hills");
        studio.setCount(2);
        studio.generate();
        QVERIFY(studio.busy());
        QCOMPARE(studio.activity().size(), 1);
        // The status file the companion plugin reads says what's running.
        {
            QFile status(paths.status);
            QVERIFY(status.open(QIODevice::ReadOnly));
            const QJsonObject json = QJsonDocument::fromJson(status.readAll()).object();
            QCOMPARE(json.value("generating").toInt(), 2);
            QCOMPARE(json.value("batches").toArray().first().toObject().value("theme").toString(), QString("nord"));
        }
        // The field clears once the run starts; the batch keeps the scene.
        QVERIFY(studio.scene().isEmpty());
        QCOMPARE(studio.batchScene(), QString("green hills"));

        // Switching away leaves the jobs running; they still land in nord's history.
        studio.loadTheme("gruvbox");
        QVERIFY(studio.anyRunning());
        QVERIFY(studio.candidates().isEmpty());
        QCOMPARE(studio.activity().first().toMap().value("theme").toString(), QString("nord"));
        QTRY_VERIFY_WITH_TIMEOUT(!studio.anyRunning(), 10000);

        studio.loadTheme("nord");
        QCOMPARE(studio.history().size(), 1);
        QCOMPARE(studio.history().first().toMap().value("candidates").toList().size(), 2);
        QCOMPARE(studio.history().first().toMap().value("scene").toString(), QString("green hills"));
    }

    // Saving a 4K-class image takes seconds, which used to stop the window
    // long enough for the desktop to offer to terminate it.
    void savingLargeImagesKeepsTheWindowResponsive()
    {
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#81a1c1\"\n");
        write(paths.currentThemeName, "nord\n");
        QImage image(5504, 3072, QImage::Format_RGB32);
        quint32 noise = 1;
        for (int y = 0; y < image.height(); ++y) {
            QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                noise = noise * 1664525 + 1013904223;
                line[x] = qRgb((x / 24 + (noise >> 29)) & 255, (y / 16 + (noise >> 28)) & 255, (x + y) / 40 & 255);
            }
        }
        QVERIFY(image.save(dir.filePath("fixture.jpg"), "JPG", 92));
        const QString codex = dir.filePath("fake-codex");
        write(codex, "#!/bin/sh\n"
                     "while [ $# -gt 0 ]; do [ \"$1\" = --output-last-message ] && out=\"$2\"; shift; done\n"
                     "dest='" + paths.codexImages.toUtf8() + "'/run-$$/image.jpg\n"
                     "mkdir -p \"$(dirname \"$dest\")\" && cp '" + dir.filePath("fixture.jpg").toUtf8() + "' \"$dest\"\n"
                     "echo \"$dest\" > \"$out\"\n");
        QVERIFY(QFile::setPermissions(codex, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        Studio::Options options;
        options.detectBackends = false;
        options.backend = "codex";
        options.codex = codex;
        options.target = Target{5504, 3072, {}};
        Studio studio(paths, options);
        studio.setScene("green hills");
        studio.setCount(2);

        QElapsedTimer since;
        qint64 longest = 0;
        QTimer heartbeat;
        connect(&heartbeat, &QTimer::timeout, this, [&] { longest = qMax(longest, since.restart()); });
        since.start();
        heartbeat.start(10);
        studio.generate();
        QTRY_VERIFY_WITH_TIMEOUT(!studio.anyRunning(), 30000);
        longest = qMax(longest, since.elapsed());
        QVERIFY2(longest < 500, qPrintable(QString("The window stopped for %1 ms.").arg(longest)));

        QCOMPARE(studio.candidates().size(), 2);
        for (const QVariant &candidate : studio.candidates()) {
            QCOMPARE(candidate.toMap().value("state").toString(), QString("ready"));
            QImageReader made(candidate.toMap().value("path").toString());
            QCOMPARE(made.format(), QByteArray("png"));
            QCOMPARE(made.size(), image.size());
        }

        // Cancelled while an image is being saved: nothing lands in the library.
        studio.setScene("cancelled hills");
        studio.setCount(1);
        studio.generate();
        const QString path = studio.candidates().first().toMap().value("path").toString();
        QTRY_VERIFY_WITH_TIMEOUT(QThreadPool::globalInstance()->activeThreadCount() > 0, 10000);
        studio.cancel();
        QVERIFY(QThreadPool::globalInstance()->waitForDone(30000));
        QTest::qWait(50);
        QVERIFY(!QFileInfo::exists(path));
        QCOMPARE(studio.candidates().first().toMap().value("state").toString(), QString("failed"));
    }

    // The same for an image that arrives from a provider's API.
    void savingAnApiImageKeepsTheWindowResponsive()
    {
        struct Fake : ApiGenerator {
            using ApiGenerator::ApiGenerator;
            QString name() const override { return "fake"; }
            void start(const Request &request) override {
                m_output = request.outputPath;
                QNetworkRequest http{QUrl(request.prompt)};
                http.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
                send(http, QByteArray("{}"));
            }
            QByteArray imageFrom(const QJsonObject &, QString *) const override { return image; }
            QByteArray image;
        };
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        connect(&server, &QTcpServer::newConnection, this, [&server] {
            QTcpSocket *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [socket] {
                if (socket->readAll().contains("{}")) {
                    socket->write("HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\n{}");
                    socket->disconnectFromHost();
                }
            });
        });
        const QString url = QString("http://127.0.0.1:%1/").arg(server.serverPort());

        QTemporaryDir dir;
        QImage large(5504, 3072, QImage::Format_RGB32);
        for (int y = 0; y < large.height(); ++y)
            for (int x = 0; x < large.width(); ++x)
                reinterpret_cast<QRgb *>(large.scanLine(y))[x] = qRgb(x * y >> 7 & 255, x / 9 & 255, y / 5 & 255);
        QByteArray jpeg, png;
        QBuffer asJpeg(&jpeg), asPng(&png);
        QVERIFY(asJpeg.open(QIODevice::WriteOnly) && large.save(&asJpeg, "JPG", 90));
        QVERIFY(asPng.open(QIODevice::WriteOnly) && large.scaled(64, 32).save(&asPng, "PNG"));

        QElapsedTimer since;
        qint64 longest = 0;
        QTimer heartbeat;
        connect(&heartbeat, &QTimer::timeout, this, [&] { longest = qMax(longest, since.restart()); });
        auto run = [&](const QByteArray &image, const QString &path) {
            Fake generator("key", "model", Target{});
            generator.image = image;
            QSignalSpy finished(&generator, &Generator::finished), failed(&generator, &Generator::failed);
            generator.start({url, {}, path});
            for (int i = 0; i < 1500 && finished.isEmpty() && failed.isEmpty(); ++i)
                QTest::qWait(10);
            return failed.isEmpty() ? QString::number(finished.size()) : failed.first().first().toString();
        };
        since.start();
        heartbeat.start(10);
        QCOMPARE(run(jpeg, dir.filePath("a/large.png")), QString("1"));
        QVERIFY2(longest < 500, qPrintable(QString("The window stopped for %1 ms.").arg(longest)));
        QCOMPARE(QImageReader(dir.filePath("a/large.png")).format(), QByteArray("png"));
        // A PNG is kept as it came.
        QCOMPARE(run(png, dir.filePath("small.png")), QString("1"));
        QFile kept(dir.filePath("small.png"));
        QVERIFY(kept.open(QIODevice::ReadOnly));
        QCOMPARE(kept.readAll(), png);
        QCOMPARE(run("not an image", dir.filePath("bad.png")), QString("fake: no image in the response"));
        QVERIFY(!QFileInfo::exists(dir.filePath("bad.png")));
    }

    void removesOnlyWhatEaselAdded()
    {
        if (QStandardPaths::findExecutable("magick").isEmpty())
            QSKIP("ImageMagick is not installed.");
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#81a1c1\"\n");
        write(paths.stockThemes + "/nord/backgrounds/1-fjord.png", "x");
        write(paths.currentThemeName, "nord\n");
        write(dir.filePath("previous.png"), "x");
        const QString setLog = dir.filePath("set.log");
        write(dir.filePath("bg-set"), "#!/bin/sh\necho \"$1\" >> '" + setLog.toUtf8() + "'\n");
        QVERIFY(QFile::setPermissions(dir.filePath("bg-set"), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        Studio::Options options;
        options.detectBackends = false;
        options.target = Target{120, 50, {}};
        options.preview.setBackground = dir.filePath("bg-set");
        options.preview.currentBackgroundLink = dir.filePath("background");
        Studio studio(paths, options);
        QImage image(60, 25, QImage::Format_RGB32);
        image.fill(Qt::yellow);
        QVERIFY(image.save(dir.filePath("c.png")));
        studio.setScene("sunny field");
        studio.importFiles({dir.filePath("c.png")});
        studio.keep(0);
        const QString exported = studio.candidates().first().toMap().value("keptAs").toString();
        QVERIFY(QFileInfo::exists(exported));
        QVERIFY(QFile::link(exported, dir.filePath("background")));

        // The stock background can't be removed; the added one can.
        studio.removeBackground(paths.stockThemes + "/nord/backgrounds/1-fjord.png");
        QVERIFY(QFileInfo::exists(paths.stockThemes + "/nord/backgrounds/1-fjord.png"));
        QVERIFY(studio.message().contains("wasn't added by Oma Easel"));
        QVERIFY(studio.backgrounds().first().toMap().value("added").toBool());

        studio.removeBackground(exported);
        QVERIFY(!QFileInfo::exists(exported));
        QVERIFY(QDir(paths.data + "/nord").entryList(QDir::Files).isEmpty());
        QCOMPARE(studio.backgrounds().size(), 1);
        QCOMPARE(studio.candidates().first().toMap().value("state").toString(), QString("ready"));
        // It was on the desktop, so the desktop moved to the remaining background.
        QTRY_VERIFY(QFileInfo(setLog).size() > 0);
        QFile log(setLog);
        QVERIFY(log.open(QIODevice::ReadOnly));
        QVERIFY(QString::fromUtf8(log.readAll()).trimmed().endsWith("1-fjord.png"));
    }

    void openaiSizesFollowTheRules()
    {
        QCOMPARE(OpenAIGenerator::sizeFor(Target{3440, 1440, {}}), QSize(3440, 1440));
        // Too wide, too big, too small: each is brought inside the limits.
        const QSize wide = OpenAIGenerator::sizeFor(Target{5120, 1440, {}});
        QVERIFY(double(wide.width()) / wide.height() <= 3.0);
        QVERIFY(wide.width() % 16 == 0 && wide.height() % 16 == 0);
        const QSize big = OpenAIGenerator::sizeFor(Target{7680, 4320, {}});
        QVERIFY(big.width() <= 3840 && big.width() * big.height() <= 8294400);
        const QSize small = OpenAIGenerator::sizeFor(Target{640, 360, {}});
        QVERIFY(small.width() * small.height() >= 655360 - 2 * 16 * 1200);
    }

    void apiResponsesDecode()
    {
        QImage image(8, 4, QImage::Format_RGB32);
        image.fill(Qt::magenta);
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "PNG");
        const QString b64 = QString::fromLatin1(png.toBase64());

        QString error;
        const QJsonObject openai{{"data", QJsonArray{QJsonObject{{"b64_json", b64}}}}};
        QCOMPARE(QImage::fromData(OpenAIGenerator::decode(openai, &error)).size(), QSize(8, 4));
        const QJsonObject gemini{{"candidates", QJsonArray{QJsonObject{{"content", QJsonObject{{"parts", QJsonArray{
            QJsonObject{{"text", "here you go"}}, QJsonObject{{"inlineData", QJsonObject{{"mimeType", "image/png"}, {"data", b64}}}}}}}}}}}};
        QCOMPARE(QImage::fromData(GeminiGenerator::decode(gemini, &error)).size(), QSize(8, 4));
        QVERIFY(GeminiGenerator::decode(QJsonObject{{"promptFeedback", QJsonObject{{"blockReason", "SAFETY"}}}}, &error).isEmpty());
        QVERIFY(error.contains("SAFETY"));
    }

    void geminiRequestAsksForImageOnly()
    {
        QTemporaryDir dir;
        QImage image(4, 4, QImage::Format_RGB32);
        image.fill(Qt::black);
        QVERIFY(image.save(dir.filePath("ref.png")));
        const QJsonObject body = GeminiGenerator::body("a lake", {dir.filePath("ref.png")}, Target{3440, 1440, {}});
        const QJsonObject config = body.value("generationConfig").toObject();
        QCOMPARE(config.value("responseModalities").toArray(), QJsonArray{"IMAGE"});
        QCOMPARE(config.value("imageConfig").toObject().value("aspectRatio").toString(), QString("21:9"));
        const QJsonArray parts = body.value("contents").toArray().first().toObject().value("parts").toArray();
        QCOMPARE(parts.size(), 2);
        QCOMPARE(parts.at(1).toObject().value("inline_data").toObject().value("mime_type").toString(), QString("image/png"));
    }

    void geminiAsksOnlyForRatiosItTakes()
    {
        QCOMPARE(GeminiGenerator::aspectRatio(Target{3440, 1440, {}}), QString("21:9"));
        QCOMPARE(GeminiGenerator::aspectRatio(Target{5120, 1440, {}}), QString("21:9"));
        QCOMPARE(GeminiGenerator::aspectRatio(Target{2560, 1600, {}}), QString("3:2"));
        QCOMPARE(GeminiGenerator::aspectRatio(Target{2256, 1504, {}}), QString("3:2"));
        QCOMPARE(GeminiGenerator::aspectRatio(Target{1080, 2400, {}}), QString("9:16"));
        QCOMPARE(GeminiGenerator::aspectRatio(Target{1600, 2560, {}}), QString("2:3"));
    }

    void bundledPluginIsFoundBesideTheApp()
    {
        const QByteArray variable = qgetenv("OMA_EASEL_PLUGIN_DIR");
        const bool wasSet = qEnvironmentVariableIsSet("OMA_EASEL_PLUGIN_DIR");
        qunsetenv("OMA_EASEL_PLUGIN_DIR");
        const auto restore = qScopeGuard([&] {
            if (wasSet)
                qputenv("OMA_EASEL_PLUGIN_DIR", variable);
        });
        QTemporaryDir dir;
        const QString bin = dir.filePath("usr/bin");
        const QString unpacked = dir.filePath("usr/share/oma-easel/plugin"), clone = dir.filePath("usr/plugin");
        for (const QString &folder : {bin, unpacked, clone})
            QVERIFY(QDir().mkpath(folder));

        // Neither folder holds the plugin: the installed package's copy.
        QCOMPARE(RendererPlugin::bundledFolder(bin), QString("/usr/share/oma-easel/plugin"));
        // A package unpacked by an app store: the copy in its own share/.
        write(unpacked + "/manifest.json", "{}");
        QCOMPARE(RendererPlugin::bundledFolder(bin), unpacked);
        // A clone's plugin/ still comes first.
        write(clone + "/manifest.json", "{}");
        QCOMPARE(RendererPlugin::bundledFolder(bin), clone);
    }

    void rendererPluginIsInstalledUpdatedAndEnabled()
    {
        QTemporaryDir dir;
        const QString bundled = dir.filePath("bundled"), installed = dir.filePath("installed");
        const QString log = dir.filePath("log"), state = dir.filePath("enabled");
        QDir().mkpath(bundled + "/tests");
        write(bundled + "/manifest.json", "{}");
        write(bundled + "/Background.qml", "v1");
        write(bundled + "/tests/run", "not copied");
        // A fake omarchy: lists the plugin once it's installed, enabled when
        // the state file says so, and logs every call.
        write(dir.filePath("omarchy"),
              "#!/bin/sh\necho \"$*\" >> '" + log.toUtf8() + "'\n"
              "case \"$1 $2\" in\n"
              "  'plugin list') if [ -f '" + installed.toUtf8() + "/manifest.json' ]; then\n"
              "      [ -f '" + state.toUtf8() + "' ] && e=true || e=false\n"
              "      echo \"[{\\\"id\\\":\\\"io.github.lutzlstein.oma-easel\\\",\\\"enabled\\\":$e}]\"\n"
              "    else echo '[]'; fi ;;\n"
              "  'plugin enable') touch '" + state.toUtf8() + "' ;;\n"
              "  'plugin disable') rm -f '" + state.toUtf8() + "' ;;\n"
              "esac\n");
        write(dir.filePath("omarchy-shell"), "#!/bin/sh\necho \"shell $*\" >> '" + log.toUtf8() + "'\n");
        for (const QString &tool : {"omarchy", "omarchy-shell"})
            QVERIFY(QFile::setPermissions(dir.filePath(tool), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        RendererPlugin::Options options;
        options.bundled = bundled;
        options.installed = installed;
        options.data = dir.filePath("data");
        options.commands = {dir.filePath("omarchy"), dir.filePath("omarchy-shell")};
        auto calls = [&] {
            QFile file(log);
            file.open(QIODevice::ReadOnly);
            const QString text = QString::fromUtf8(file.readAll());
            file.remove();
            return text;
        };

        // First launch: copies the plugin's files, has the shell find it, enables it.
        RendererPlugin::Result result = RendererPlugin::ensure(options);
        QVERIFY2(result.ready, qPrintable(result.message));
        QVERIFY(result.updated && result.enabled);
        QVERIFY(QFile::exists(installed + "/Background.qml"));
        QVERIFY(!QFile::exists(installed + "/tests/run"));
        QString text = calls();
        QVERIFY(text.contains("shell shell rescanPlugins"));
        QVERIFY(text.contains("plugin enable io.github.lutzlstein.oma-easel"));

        // Nothing changed: only a look at the plugin list.
        result = RendererPlugin::ensure(options);
        QVERIFY(result.ready && !result.updated && !result.enabled);
        QCOMPARE(calls().trimmed(), QString("plugin list --json"));

        // An update reloads the running plugin with its new files.
        write(bundled + "/Background.qml", "v2");
        result = RendererPlugin::ensure(options);
        QVERIFY(result.ready && result.updated && !result.enabled);
        QFile updated(installed + "/Background.qml");
        QVERIFY(updated.open(QIODevice::ReadOnly));
        QCOMPARE(updated.readAll(), QByteArray("v2"));
        text = calls();
        QVERIFY(text.indexOf("plugin disable") < text.indexOf("plugin enable"));
        QVERIFY(text.contains("plugin disable"));

        // Turned off since: turned back on.
        QFile::remove(state);
        result = RendererPlugin::ensure(options);
        QVERIFY(result.ready && result.enabled && !result.updated);

        // A checkout from `omarchy plugin add` keeps its own files.
        QVERIFY(QDir().mkpath(installed + "/.git"));
        write(installed + "/Background.qml", "from git");
        QFile::remove(state);
        result = RendererPlugin::ensure(options);
        QVERIFY2(result.ready, qPrintable(result.message));
        QVERIFY(result.enabled && !result.updated);
        QFile checkout(installed + "/Background.qml");
        QVERIFY(checkout.open(QIODevice::ReadOnly));
        QCOMPARE(checkout.readAll(), QByteArray("from git"));

        // No omarchy: not ready, and says why.
        options.commands.omarchy = dir.filePath("missing");
        result = RendererPlugin::ensure(options);
        QVERIFY(!result.ready);
        QVERIFY(result.message.contains("Omarchy"));
    }

    void retiredGeminiModelFallsBackToDefault()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath("settings.json");
        write(file, R"({"geminiModel": "gemini-3.1-flash-image-preview"})");
        QCOMPARE(Settings(file).geminiModel(), QString(Settings::defaultGeminiModel));
        write(file, R"({"geminiModel": "my-own-model"})");
        QCOMPARE(Settings(file).geminiModel(), QString("my-own-model"));
    }

    void settingsPersist()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath("oma-easel/settings.json");
        {
            Settings settings(file);
            QCOMPARE(settings.openaiModel(), QString(Settings::defaultOpenaiModel));
            settings.setBackend("gemini");
            settings.setGeminiModel("  some-image-model ");
            settings.setExportFormat("jpeg");
            settings.setExportQuality(130);
            settings.setExtraExportFolder("nord", dir.filePath("repo/backgrounds"));
            settings.setExportFormat("gif");  // not a choice; ignored
        }
        Settings again(file);
        QCOMPARE(again.backend(), QString("gemini"));
        QCOMPARE(again.geminiModel(), QString("some-image-model"));
        QCOMPARE(again.exportFormat(), QString("jpeg"));
        QCOMPARE(again.exportQuality(), 100);
        QCOMPARE(again.extraExportFolder("nord"), dir.filePath("repo/backgrounds"));

        // Saved screens keep their order; saving a name again resizes it.
        again.saveScreen("phone", 1080, 2400);
        again.saveScreen(" desk-portrait ", 1440, 2560);
        again.saveScreen("phone", 1224, 2992);
        again.saveScreen("", 100, 100);  // no name; ignored
        {
            Settings reread(file);
            QCOMPARE(reread.savedScreens().size(), 2);
            QCOMPARE(reread.savedScreens().at(0).name, QString("phone"));
            QCOMPARE(reread.savedScreens().at(0).width, 1224);
            QCOMPARE(reread.savedScreens().at(1).name, QString("desk-portrait"));
            QVERIFY(reread.forgetScreen("phone"));
            QVERIFY(!reread.forgetScreen("phone"));
        }
        QCOMPARE(Settings(file).savedScreens().size(), 1);
        again.setGeminiModel("");
        QCOMPARE(again.geminiModel(), QString(Settings::defaultGeminiModel));
    }

    void keysComeFromEnvironmentOrKeyring()
    {
        QTemporaryDir dir;
        // A fake secret-tool that keeps one secret in a file.
        const QString store = dir.filePath("secret");
        write(dir.filePath("secret-tool"),
              "#!/bin/sh\ncase \"$1\" in\n  store) cat > '" + store.toUtf8() + "' ;;\n"
              "  lookup) [ -f '" + store.toUtf8() + "' ] && cat '" + store.toUtf8() + "' || exit 1 ;;\n"
              "  clear) rm -f '" + store.toUtf8() + "' ;;\nesac\n");
        QVERIFY(QFile::setPermissions(dir.filePath("secret-tool"), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        qputenv("OMA_EASEL_SECRET_TOOL", dir.filePath("secret-tool").toUtf8());
        const QByteArray previous = qgetenv("GEMINI_API_KEY");
        qunsetenv("GEMINI_API_KEY");

        QVERIFY(!Backends::gemini().available);
        QString error;
        QVERIFY(KeyStore::set("gemini", "  test-key \n", &error));
        QCOMPARE(KeyStore::get("gemini"), QString("test-key"));
        QVERIFY(Backends::gemini().available);
        qputenv("GEMINI_API_KEY", "from-env");
        QCOMPARE(KeyStore::get("gemini"), QString("from-env"));
        QVERIFY(Backends::gemini().detail.contains("GEMINI_API_KEY"));
        qunsetenv("GEMINI_API_KEY");
        QVERIFY(KeyStore::clear("gemini", &error));
        QVERIFY(KeyStore::get("gemini").isEmpty());

        if (!previous.isEmpty())
            qputenv("GEMINI_API_KEY", previous);
        qunsetenv("OMA_EASEL_SECRET_TOOL");
    }

    void exportsJpegAndCopiesToExtraFolder()
    {
        if (QStandardPaths::findExecutable("magick").isEmpty())
            QSKIP("ImageMagick is not installed.");
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#111111\"\n");
        const auto theme = ThemeLibrary(paths).load("nord");
        const Library library(paths);
        QString error;
        const QString batch = library.createBatch("nord", {{"scene", "snow"}, {"theme", "nord"}}, &error);
        QImage image(240, 100, QImage::Format_RGB32);
        image.fill(Qt::white);
        QVERIFY(image.save(Library::candidatePath(batch, 0)));

        const ExportOptions options{"jpeg", 90, dir.filePath("repo/backgrounds")};
        const auto kept = library.keep(Library::candidatePath(batch, 0), *theme, Target{120, 50, {}}, {}, &error, options);
        QVERIFY2(kept, qPrintable(error));
        QVERIFY(kept->exported.endsWith("1-snow.jpg"));
        QCOMPARE(QImageReader(kept->exported).format(), QByteArray("jpeg"));
        QCOMPARE(kept->extraCopy, dir.filePath("repo/backgrounds/1-snow.jpg"));
        QVERIFY(QFileInfo::exists(kept->extraCopy));
    }

    void keepStoresMasterAndExport()
    {
        if (QStandardPaths::findExecutable("magick").isEmpty())
            QSKIP("ImageMagick is not installed.");
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#111111\"\n");
        write(paths.stockThemes + "/nord/backgrounds/1-fjord.png", "x");
        const auto theme = ThemeLibrary(paths).load("nord");
        QVERIFY(theme);

        const Library library(paths);
        QString error;
        const QString batch = library.createBatch("nord", {{"scene", "Quiet fjord at night"}, {"theme", "nord"}}, &error);
        QVERIFY2(!batch.isEmpty(), qPrintable(error));
        QImage image(240, 100, QImage::Format_RGB32);
        image.fill(QColor("#334455"));
        QVERIFY(image.save(Library::candidatePath(batch, 0)));

        const Target target{120, 50, {}};
        const auto kept = library.keep(Library::candidatePath(batch, 0), *theme, target, {}, &error);
        QVERIFY2(kept, qPrintable(error));
        QCOMPARE(QFileInfo(kept->master).fileName(), QString("2-quiet-fjord-night.png"));
        QCOMPARE(QFileInfo(kept->exported).fileName(), QString("2-quiet-fjord-night.webp"));
        QCOMPARE(QFileInfo(kept->exported).absolutePath(), paths.userBackgrounds + "/nord");
        QCOMPARE(QImage(kept->exported).size(), QSize(120, 50));
        QVERIFY(QFileInfo(kept->sidecar).isFile());
        QVERIFY(!QFileInfo::exists(kept->exported + ".partial"));

        // A second keep of the same candidate takes the next number.
        const auto again = library.keep(Library::candidatePath(batch, 0), *ThemeLibrary(paths).load("nord"),
                                        target, "second", &error);
        QVERIFY2(again, qPrintable(error));
        QCOMPARE(QFileInfo(again->master).fileName(), QString("3-second.png"));
    }

    void renamesCarryTheFileAlong()
    {
        if (QStandardPaths::findExecutable("magick").isEmpty())
            QSKIP("ImageMagick is not installed.");
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#111111\"\n");
        write(paths.stockThemes + "/nord/backgrounds/1-fjord.png", "x");
        write(paths.currentThemeName, "nord\n");
        const Library library(paths);
        QString error;
        const QString batch = library.createBatch("nord", {{"scene", "Quiet fjord"}, {"backend", "codex"}}, &error);
        QImage image(240, 100, QImage::Format_RGB32);
        image.fill(QColor("#334455"));
        QVERIFY(image.save(Library::candidatePath(batch, 0)));
        DesktopBridge::Options bridge;
        bridge.commands = {"true", "true", "true", "false"};
        bridge.monitors = QList<Monitor>{{"DP-3", 120, 50}};
        DesktopBridge desktop(paths, bridge);

        // Library artwork keeps its file; the name goes with it into a theme.
        const QString candidate = QFileInfo(Library::candidatePath(batch, 0)).canonicalFilePath();
        QVariantMap result = desktop.rename(QUrl::fromLocalFile(candidate).toString(), "Golden Canyons at Dusk");
        QVERIFY(result.value("ok").toBool());
        QCOMPARE(QUrl(result.value("image").toString()).toLocalFile(), candidate);
        const auto kept = library.keep(candidate, *ThemeLibrary(paths).load("nord"), Target{120, 50, {}}, {}, &error);
        QVERIFY2(kept, qPrintable(error));
        QCOMPARE(QFileInfo(kept->exported).fileName(), QString("2-golden-canyons-dusk.webp"));
        QCOMPARE(library.nameOf(kept->exported), QString("Golden Canyons at Dusk"));
        // A version Save set copied in, and a file of the user's that shares
        // the name in another shape's folder.
        write(paths.userBackgrounds + "/nord/9x16/2-golden-canyons-dusk.png", "x");
        Ownership(paths.data).claim(paths.userBackgrounds + "/nord/9x16/2-golden-canyons-dusk.png");
        write(paths.userBackgrounds + "/nord/4x3/2-golden-canyons-dusk.png", "mine");
        write(paths.data + "/sets.json", "[{\"background\": \"" + QUrl::fromLocalFile(QFileInfo(kept->exported).canonicalFilePath()).toString().toUtf8() + "\"}]");

        // A theme background is renamed on disk with its version and master.
        const QString exported = QFileInfo(kept->exported).canonicalFilePath();
        result = desktop.rename(QUrl::fromLocalFile(exported).toString(), "Canyon Morning");
        QVERIFY(result.value("ok").toBool());
        const QString renamed = paths.userBackgrounds + "/nord/2-canyon-morning.webp";
        QCOMPARE(QFileInfo(QUrl(result.value("image").toString()).toLocalFile()).fileName(), QString("2-canyon-morning.webp"));
        QVERIFY(QFileInfo::exists(renamed));
        QVERIFY(!QFileInfo::exists(exported));
        QVERIFY(QFileInfo::exists(paths.userBackgrounds + "/nord/9x16/2-canyon-morning.png"));
        // The user's file keeps its name.
        QVERIFY(QFileInfo::exists(paths.userBackgrounds + "/nord/4x3/2-golden-canyons-dusk.png"));
        QVERIFY(!QFileInfo::exists(paths.userBackgrounds + "/nord/4x3/2-canyon-morning.png"));
        QVERIFY(QFileInfo::exists(paths.data + "/nord/2-canyon-morning.png"));
        QFile record(paths.data + "/nord/2-canyon-morning.json");
        QVERIFY(record.open(QIODevice::ReadOnly));
        QVERIFY(QJsonDocument::fromJson(record.readAll()).object().value("exported").toString().endsWith("/2-canyon-morning.webp"));
        QFile sets(paths.data + "/sets.json");
        QVERIFY(sets.open(QIODevice::ReadOnly));
        QVERIFY(sets.readAll().contains("2-canyon-morning.webp"));
        const QVariantMap data = desktop.collect();
        QCOMPARE(data.value("names").toMap().value(QUrl::fromLocalFile(QFileInfo(renamed).canonicalFilePath()).toString()).toString(),
                 QString("Canyon Morning"));
        QVERIFY(data.value("makers").toMap().contains(QUrl::fromLocalFile(QFileInfo(renamed).canonicalFilePath()).toString()));

        // What the theme shipped with is locked.
        result = desktop.rename(QUrl::fromLocalFile(QFileInfo(paths.stockThemes + "/nord/backgrounds/1-fjord.png").canonicalFilePath()).toString(), "Mine");
        QVERIFY(!result.value("ok").toBool());
        QVERIFY(QFileInfo::exists(paths.stockThemes + "/nord/backgrounds/1-fjord.png"));
    }

    void dashboardShowsImportsAndGenerations()
    {
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#81a1c1\"\n");
        write(paths.currentThemeName, "nord\n");
        QImage image(120, 50, QImage::Format_RGB32);
        image.fill(Qt::blue);
        QDir().mkpath(paths.stockThemes + "/nord/backgrounds");
        QVERIFY(image.save(paths.stockThemes + "/nord/backgrounds/1-lake.png"));
        QVERIFY(image.save(dir.filePath("download.png")));
        // A generation from before this launch is in the library.
        QString error;
        const QString earlier = Library(paths).createBatch("nord", {{"scene", "Misty harbor"}, {"backend", "codex"}}, &error);
        QVERIFY(image.save(Library::candidatePath(earlier, 0)));
        Ownership(paths.data).claim(Library::candidatePath(earlier, 0));

        Studio::Options options;
        options.detectBackends = false;
        options.backend = "manual";
        options.monitors = {{"DP-3", 120, 50}};
        options.preview.shell = "true";
        Studio studio(paths, options);
        DesktopBridge::Options bridge;
        bridge.commands = {"true", "true", "true", "false"};
        bridge.monitors = QList<Monitor>{{"DP-3", 120, 50}};
        DesktopBridge desktop(paths, bridge);
        const QVariantMap data = desktop.collect();
        QCOMPARE(data.value("kinds").toStringList(), QStringList({"shipped", "generated"}));
        // Each launch notes when it started, for the next one's "Last session".
        QVERIFY(data.value("previousLaunch").toString().isEmpty());
        QVERIFY(!desktop.collect().value("previousLaunch").toString().isEmpty());
        // The generation is credited to Oma Easel; the theme's own isn't.
        const QVariantMap makers = data.value("makers").toMap();
        QCOMPARE(makers.size(), 1);
        QCOMPARE(makers.value(data.value("images").toStringList().at(1)).toMap().value("backend").toString(), QString("codex"));

        QFile page(":/Dashboard.qml");
        QVERIFY(page.open(QIODevice::ReadOnly));
        QQuickStyle::setStyle("Basic");
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("desktop", &desktop);
        engine.rootContext()->setContextProperty("studio", &studio);
        engine.loadData(page.readAll().replace("/*LOCAL_DATA*/ {}", QJsonDocument(QJsonObject::fromVariantMap(data)).toJson()),
                        QUrl("qrc:/Dashboard.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        QObject *window = engine.rootObjects().first();
        QVERIFY(window->property("making").toBool());
        // It opens on the Theme tab, the shipped background first.
        QCOMPARE(window->property("filter").toInt(), 1);
        QCOMPARE(window->property("library").toList().value(0).toInt(), 0);
        QVariant credited;
        QVERIFY(QMetaObject::invokeMethod(window, "byEasel", Q_RETURN_ARG(QVariant, credited), Q_ARG(QVariant, 1)));
        QVERIFY(credited.toBool());
        QVERIFY(QMetaObject::invokeMethod(window, "byEasel", Q_RETURN_ARG(QVariant, credited), Q_ARG(QVariant, 0)));
        QVERIFY(!credited.toBool());
        // Image Details names it, shows its file and credits Oma Easel.
        window->setProperty("selected", 1);
        window->setProperty("inspect", true);
        QVariant named;
        QVERIFY(QMetaObject::invokeMethod(window, "label", Q_RETURN_ARG(QVariant, named), Q_ARG(QVariant, 1)));
        QCOMPARE(named.toString(), QString("Misty harbor · 1"));

        // A library thumbnail dragged onto a display is staged there.
        auto *quick = qobject_cast<QQuickWindow *>(window);
        QVERIFY(quick);
        quick->resize(1360, 880);
        quick->show();
        QVERIFY(QTest::qWaitForWindowExposed(quick));
        QQuickItem *nameField = nullptr;
        QTRY_VERIFY((nameField = findItem(quick->contentItem(), "image-name")) && nameField->isVisible());
        QCOMPARE(nameField->property("text").toString(), QString("Misty harbor · 1"));
        QCOMPARE(findItem(quick->contentItem(), "image-file")->property("text").toString(), QString("candidate-1.png"));
        QVERIFY(findItem(quick->contentItem(), "attribution")->isVisible());
        window->setProperty("inspect", false);
        // "+ Selected" and the Details star change the lists, not the
        // buttons' own checked state.
        for (const auto &[name, list] : {std::pair{"add-selected-reference", "refs"}, std::pair{"details-star", "favorites"}}) {
            QQuickItem *button = findItem(quick->contentItem(), name);
            QVERIFY(button);
            QTRY_VERIFY(button->isVisible() && button->width() > 0);
            QVERIFY(QMetaObject::invokeMethod(button, "click"));
            QTRY_COMPARE(window->property(list).toList(), (QVariantList{1}));
            QVERIFY(QMetaObject::invokeMethod(button, "click"));
            QTRY_COMPARE(window->property(list).toList(), QVariantList{});
        }

        // Tab leaves the scene box, and keeps going to the Images buttons.
        {
            QQuickItem *sceneField = findItem(quick->contentItem(), "sceneField");
            QVERIFY(sceneField);
            sceneField->forceActiveFocus();
            QTRY_VERIFY(sceneField->hasActiveFocus());
            QTest::keyClick(quick, Qt::Key_Tab);
            QVERIFY(!sceneField->hasActiveFocus());
            QCOMPARE(sceneField->property("text").toString(), QString());
            QTest::keyClick(quick, Qt::Key_Backtab, Qt::ShiftModifier);
            QVERIFY(sceneField->hasActiveFocus());
            QQuickItem *two = findItem(quick->contentItem(), "count-2");
            QVERIFY(two);
            for (int presses = 0; presses < 20 && !two->hasActiveFocus(); ++presses)
                QTest::keyClick(quick, Qt::Key_Tab);
            QVERIFY(two->hasActiveFocus());
            QTest::keyClick(quick, Qt::Key_Space);
            QTRY_COMPARE(window->property("count").toInt(), 2);
            window->setProperty("count", 1);
        }
        window->setProperty("filter", 0);
        // Even from the Image view: dragging brings the displays back.
        window->setProperty("view", 1);
        // On All the generation sits under its theme, among the orphans:
        // generated, and never saved to a theme in a set.
        QVariant orphan;
        QVERIFY(QMetaObject::invokeMethod(window, "orphaned", Q_RETURN_ARG(QVariant, orphan), Q_ARG(QVariant, 1)));
        QVERIFY(orphan.toBool());
        QCOMPARE(window->property("orphans").toList(), (QVariantList{1}));
        // Oma Easel's images are grouped by how long ago they were made;
        // this one is from before this launch, with no session before it.
        QVariant made;
        QVERIFY(QMetaObject::invokeMethod(window, "age", Q_RETURN_ARG(QVariant, made), Q_ARG(QVariant, 1)));
        QCOMPARE(made.toMap().value("label").toString(), QString("Today"));
        const QVariantList sections = window->property("groups").toList().value(0).toMap().value("sections").toList();
        QCOMPARE(sections.size(), 2);
        QCOMPARE(sections.at(0).toMap().value("title").toString(), QString("Original"));
        QCOMPARE(sections.at(1).toMap().value("orphans").toList(), (QVariantList{1}));
        // Ctrl+click picks one, Shift+click the run up to it; Trash then acts
        // on the picks, and only the generation can go.
        QVERIFY(QMetaObject::invokeMethod(window, "pick", Q_ARG(QVariant, 0), Q_ARG(QVariant, int(Qt::ControlModifier))));
        QVERIFY(QMetaObject::invokeMethod(window, "pick", Q_ARG(QVariant, 1), Q_ARG(QVariant, int(Qt::ShiftModifier))));
        QCOMPARE(window->property("picked").toList(), (QVariantList{0, 1}));
        QCOMPARE(window->property("trashTargets").toList(), (QVariantList{0, 1}));
        QVERIFY(window->property("canTrashTargets").toBool());
        QVERIFY(QMetaObject::invokeMethod(window, "pick", Q_ARG(QVariant, 1), Q_ARG(QVariant, int(Qt::ControlModifier))));
        QCOMPARE(window->property("picked").toList(), (QVariantList{0}));
        QVERIFY(!window->property("canTrashTargets").toBool());
        window->setProperty("picked", QVariantList{});
        QVERIFY(QMetaObject::invokeMethod(window, "reveal", Q_ARG(QVariant, 1)));
        QQuickItem *thumb = nullptr;
        QTRY_VERIFY((thumb = findItem(quick->contentItem(), "thumb-1")) && thumb->width() > 0);
        auto *display = findItem(quick->contentItem(), "display-0");
        QVERIFY(display);
        QTest::qWait(50);
        const QPoint from = thumb->mapToScene(QPointF(thumb->width() / 2, thumb->height() / 2)).toPoint();
        const QPoint to = display->mapToScene(QPointF(display->width() / 2, display->height() / 2)).toPoint();
        QTest::mousePress(quick, Qt::LeftButton, Qt::NoModifier, from);
        for (int step = 1; step <= 20; ++step)
            QTest::mouseMove(quick, from + (to - from) * step / 20, 10);
        QTest::mouseRelease(quick, Qt::LeftButton, Qt::NoModifier, to, 10);
        QTRY_COMPARE(window->property("staged").toList().value(0).toInt(), 1);
        // Staged, it is in play and leaves the orphans' row.
        QTRY_COMPARE(window->property("orphans").toList(), QVariantList{});
        QVERIFY(QMetaObject::invokeMethod(window, "reveal", Q_ARG(QVariant, 1)));
        QTRY_VERIFY((thumb = findItem(quick->contentItem(), "thumb-1")) && thumb->width() > 0);
        // The thumbnail itself stays in its cell.
        QCOMPARE(thumb->x(), 4.0);

        // Dropped on the references, it becomes one.
        {
            auto *zone = findItem(quick->contentItem(), "reference-drop");
            QVERIFY(zone);
            QTest::qWait(50);
            const QPoint start = thumb->mapToScene(QPointF(thumb->width() / 2, thumb->height() / 2)).toPoint();
            const QPoint end = zone->mapToScene(QPointF(zone->width() / 2, zone->height() / 2)).toPoint();
            QTest::mousePress(quick, Qt::LeftButton, Qt::NoModifier, start);
            for (int step = 1; step <= 20; ++step)
                QTest::mouseMove(quick, start + (end - start) * step / 20, 10);
            QTest::mouseRelease(quick, Qt::LeftButton, Qt::NoModifier, end, 10);
            QTRY_COMPARE(window->property("refs").toList(), (QVariantList{1}));
        }

        // An import is copied into the library and shows as a result.
        studio.importFiles({dir.filePath("download.png")});
        const QVariantList cells = window->property("cells").toList();
        QCOMPARE(cells.size(), 1);
        const int art = cells.first().toMap().value("art").toInt();
        QCOMPARE(art, 2);
        const QStringList pics = window->property("pics").toStringList();
        QVERIFY(pics.at(art).contains("/artwork/nord/"));
        QVariant kind;
        QMetaObject::invokeMethod(window, "kind", Q_RETURN_ARG(QVariant, kind), Q_ARG(QVariant, art));
        QCOMPARE(kind.toString(), QString("imported"));
        QVERIFY(QFileInfo::exists(dir.filePath("download.png")));

        // Compare is the latest batch: it opens once there is one, and the
        // wipe pairs two of its results.
        QVERIFY(window->property("hasBatch").toBool());
        QVERIFY(QMetaObject::invokeMethod(window, "showCompare"));
        QCOMPARE(window->property("view").toInt(), 3);
        studio.importFiles({dir.filePath("download.png")});
        QCOMPARE(window->property("results").toList().size(), 2);
        window->setProperty("wipe", true);
        QVERIFY(window->property("wiping").toBool());
        QVERIFY(window->property("wipeOther").toInt() != window->property("selected").toInt());

        // The library folds down by hand, and back.
        QVERIFY(!window->property("libraryHidden").toBool());
        QVERIFY(QMetaObject::invokeMethod(window, "toggleLibrary"));
        QVERIFY(window->property("libraryHidden").toBool());
        QVERIFY(!findItem(quick->contentItem(), "thumb-1") || !findItem(quick->contentItem(), "thumb-1")->isVisible());
        QVERIFY(QMetaObject::invokeMethod(window, "toggleLibrary"));
        QVERIFY(!window->property("libraryHidden").toBool());
        // While a batch generates it hides itself.
        const QVariant before = window->property("cells");
        window->setProperty("cells", QVariantList{QVariantMap{{"art", -1}, {"state", "pending"}}});
        window->setProperty("view", 3);
        window->setProperty("keepLibrary", false);
        QVERIFY(window->property("libraryAutoHidden").toBool());
        QVERIFY(window->property("libraryHidden").toBool());
        window->setProperty("cells", before);
        QVERIFY(!window->property("libraryHidden").toBool());

        // Without an image model, Generate hands over a prompt.
        window->setProperty("count", 2);
        QObject *scene = window->findChild<QObject *>("sceneField");
        QVERIFY(scene);
        scene->setProperty("text", "Northern lights over a fjord");
        QVERIFY(QMetaObject::invokeMethod(window, "generate"));
        QVERIFY(studio.manualPrompt().contains("Northern lights over a fjord"));
        QCOMPARE(studio.count(), 2);
        // Files from the file manager become references too.
        const int refsBefore = window->property("refs").toList().size();
        QVERIFY(QMetaObject::invokeMethod(window, "addReferenceFiles",
                                          Q_ARG(QVariant, QVariantList{QUrl::fromLocalFile(dir.filePath("download.png")).toString()})));
        QCOMPARE(window->property("refs").toList().size(), refsBefore + 1);
    }

    void thumbnailsAreCachedSmall()
    {
        QTemporaryDir dir;
        QImage big(3440, 1440, QImage::Format_RGB32), small(200, 100, QImage::Format_RGB32);
        big.fill(Qt::darkCyan);
        small.fill(Qt::red);
        QVERIFY(big.save(dir.filePath("big.png")));
        QVERIFY(small.save(dir.filePath("small.png")));
        const QString folder = dir.filePath("thumbs");
        // A big image gets a small copy, made once.
        const QString copy = Thumbnails::cached(folder, dir.filePath("big.png"), 400);
        QVERIFY(copy.startsWith(folder));
        QCOMPARE(QImage(copy).size(), QSize(400, 167));
        QCOMPARE(Thumbnails::cached(folder, dir.filePath("big.png"), 400), copy);
        // A small one is used as it is; a missing one has none.
        QCOMPARE(Thumbnails::cached(folder, dir.filePath("small.png"), 400), dir.filePath("small.png"));
        QVERIFY(Thumbnails::cached(folder, dir.filePath("gone.png"), 400).isEmpty());
        QCOMPARE(Thumbnails::bucketFor(QSize(360, 0)), 400);
        QCOMPARE(Thumbnails::bucketFor(QSize(1500, 0)), 1600);

        // Copies unused for 30 days go; recent ones stay.
        {
            QFile old(copy);
            QVERIFY(old.open(QIODevice::ReadWrite));
            QVERIFY(old.setFileTime(QDateTime::currentDateTime().addDays(-40), QFileDevice::FileModificationTime));
        }
        QCOMPARE(Thumbnails::prune(folder), 1);
        QVERIFY(!QFileInfo::exists(copy));
        const QString again = Thumbnails::cached(folder, dir.filePath("big.png"), 400);
        QCOMPARE(Thumbnails::prune(folder), 0);
        // Past the size cap, the least recently used go first.
        QCOMPARE(Thumbnails::prune(folder, 30, 1), 1);
        QVERIFY(!QFileInfo::exists(again));

        // A video's copy is one of its frames.
        const QString ffmpeg = QStandardPaths::findExecutable("ffmpeg");
        if (!ffmpeg.isEmpty()) {
            QProcess make;
            make.start(ffmpeg, {"-v", "error", "-f", "lavfi", "-i", "color=c=blue:s=1280x720:d=2", "-pix_fmt", "yuv420p", dir.filePath("motion.mp4")});
            QVERIFY(make.waitForFinished(30000) && make.exitCode() == 0);
            QVERIFY(Thumbnails::isVideo(dir.filePath("motion.mp4")));
            const QString frame = Thumbnails::cached(folder, dir.filePath("motion.mp4"), 400);
            QVERIFY(frame.startsWith(folder));
            QCOMPARE(QImage(frame).size(), QSize(400, 225));
        }
    }

    void setsAndTheirBackgroundsAreDeleted()
    {
        QTemporaryDir dir;
        qputenv("XDG_DATA_HOME", dir.filePath("data-home").toUtf8());
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#81a1c1\"\n");
        write(paths.currentThemeName, "nord\n");
        QImage image(120, 50, QImage::Format_RGB32);
        image.fill(Qt::blue);
        QDir().mkpath(paths.stockThemes + "/nord/backgrounds");
        QDir().mkpath(paths.userBackgrounds + "/nord");
        const QString shipped = paths.stockThemes + "/nord/backgrounds/1-lake.png";
        const QString added = paths.userBackgrounds + "/nord/2-dune.png";
        QVERIFY(image.save(shipped));
        QVERIFY(image.save(added));
        // Copied in by Oma Easel (Save set), so it may go.
        Ownership(paths.data).claim(added);
        const QString url = QUrl::fromLocalFile(QFileInfo(added).canonicalFilePath()).toString();
        auto saveSets = [&] {
            QJsonArray records;
            for (const QString &name : {"Dune", "Other"})
                records.append(QJsonObject{{"name", name}, {"theme", "nord"}, {"background", url},
                                           {"displays", QJsonObject{{"DP-3", url}}}});
            write(paths.data + "/sets.json", QJsonDocument(records).toJson());
        };
        auto setNames = [&] {
            QFile store(paths.data + "/sets.json");
            store.open(QIODevice::ReadOnly);
            QStringList names;
            for (const QJsonValue &v : QJsonDocument::fromJson(store.readAll()).array())
                names << v.toObject().value("name").toString();
            return names;
        };
        DesktopBridge::Options bridge;
        bridge.commands = {"true", "true", "true", "false"};
        bridge.monitors = QList<Monitor>{{"DP-3", 120, 50}};
        DesktopBridge desktop(paths, bridge);
        saveSets();

        // Forgetting a set leaves its images.
        QVariantMap result = desktop.deleteSet("nord", "Dune", false);
        QVERIFY(result.value("ok").toBool());
        QCOMPARE(setNames(), QStringList{"Other"});
        QVERIFY(QFileInfo::exists(added));
        // With its images, they go too, and so does every set showing them.
        saveSets();
        result = desktop.deleteSet("nord", "Dune", true);
        QVERIFY(result.value("ok").toBool());
        QVERIFY(!QFileInfo::exists(added));
        QCOMPARE(setNames(), QStringList{});
        QCOMPARE(result.value("sets").toList().size(), 2);
        // A background shipped with the theme is never deleted.
        QVERIFY(!desktop.deleteBackground(QUrl::fromLocalFile(shipped).toString()).value("ok").toBool());
        QVERIFY(QFileInfo::exists(shipped));
        // A file the user put there by hand stays, and so do its sets.
        QVERIFY(image.save(added));
        saveSets();
        result = desktop.deleteSet("nord", "Dune", true);
        QVERIFY(result.value("ok").toBool());
        QVERIFY(QFileInfo::exists(added));
        QCOMPARE(setNames(), QStringList{"Other"});
        result = desktop.deleteBackground(url);
        QVERIFY(!result.value("ok").toBool());
        QVERIFY(result.value("message").toString().contains("wasn't made by Oma Easel"));
        QVERIFY(QFileInfo::exists(added));
        QCOMPARE(setNames(), QStringList{"Other"});
        // Deleting a background drops the sets that show it.
        Ownership(paths.data).claim(added);
        saveSets();
        result = desktop.deleteBackground(url);
        QVERIFY(result.value("ok").toBool());
        QVERIFY(!QFileInfo::exists(added));
        QCOMPARE(setNames(), QStringList{});
        qunsetenv("XDG_DATA_HOME");
    }

    // The bug: the active theme's backgrounds were listed from Omarchy's copy
    // of it in the state folder, which the next theme replaces; after a
    // switch they were all "missing", and the theme showed 0 images.
    void activeThemeBackgroundsOutliveASwitch()
    {
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        const QString state = QFileInfo(paths.currentThemeName).absolutePath();
        QImage image(120, 50, QImage::Format_RGB32);
        image.fill(Qt::darkCyan);
        for (const QString &theme : {"lumon", "nord"}) {
            write(paths.stockThemes + "/" + theme + "/colors.toml", "accent = \"#81a1c1\"\n");
            QDir().mkpath(paths.stockThemes + "/" + theme + "/backgrounds");
            for (const QString &name : {"01-a.png", "02-b.png"})
                QVERIFY(image.save(paths.stockThemes + "/" + theme + "/backgrounds/" + theme + "-" + name));
        }
        // What omarchy-theme-set leaves: a copy of the theme and a link to
        // one of its backgrounds.
        auto setTheme = [&](const QString &theme) {
            QDir(state + "/theme").removeRecursively();
            QDir().mkpath(state + "/theme/backgrounds");
            QFile::copy(paths.stockThemes + "/" + theme + "/colors.toml", state + "/theme/colors.toml");
            for (const QString &name : QDir(paths.stockThemes + "/" + theme + "/backgrounds").entryList(QDir::Files))
                QFile::copy(paths.stockThemes + "/" + theme + "/backgrounds/" + name, state + "/theme/backgrounds/" + name);
            QFile::remove(state + "/background");
            QFile::link(state + "/theme/backgrounds/" + theme + "-01-a.png", state + "/background");
            write(paths.currentThemeName, theme.toUtf8() + "\n");
        };
        setTheme("lumon");
        DesktopBridge::Options bridge;
        bridge.commands = {"true", "true", "true", "false"};
        bridge.monitors = QList<Monitor>{{"DP-3", 120, 50}};
        DesktopBridge desktop(paths, bridge);
        const QVariantMap data = desktop.collect();
        const QStringList images = data.value("images").toStringList();
        const QStringList origins = data.value("origins").toStringList();
        QStringList lumon;
        for (int i = 0; i < images.size(); ++i)
            if (origins.at(i) == "lumon")
                lumon << QUrl(images.at(i)).toLocalFile();
        QCOMPARE(lumon.size(), 2);
        for (const QString &path : lumon)
            QVERIFY2(path.startsWith(QFileInfo(paths.stockThemes).canonicalFilePath() + "/lumon/backgrounds/"), qPrintable(path));

        // Switching theme replaces the copy; lumon's images are all still there.
        setTheme("nord");
        for (const QString &path : lumon)
            QVERIFY2(QFileInfo(path).isFile(), qPrintable(path));
        QVERIFY(QFileInfo(paths.stockThemes + "/lumon/backgrounds/lumon-01-a.png").isFile());
    }

    // Oma Easel touches only files on its list, as they were made.
    void onlyFilesOmaEaselMadeCanGo()
    {
        QTemporaryDir dir;
        qputenv("XDG_DATA_HOME", dir.filePath("data-home").toUtf8());
        const QString data = dir.filePath("data");
        const QString folder = dir.filePath("backgrounds");
        QDir().mkpath(folder);
        Ownership ownership(data);
        auto file = [&](const QString &name, const QByteArray &bytes = "x") {
            write(folder + "/" + name, bytes);
            return folder + "/" + name;
        };
        const QString mine = file("mine.png"), made = file("made.png");
        ownership.claim(made);
        QString why;

        // Not on the list: every operation refuses and the file stays.
        QVERIFY(!ownership.owns(mine, &why));
        QVERIFY(why.contains("wasn't made by Oma Easel"));
        QVERIFY(!ownership.trash(mine, &why));
        QVERIFY(!ownership.remove(mine, &why));
        QVERIFY(!ownership.rename(mine, folder + "/moved.png", &why));
        QVERIFY(!ownership.mayWrite(mine, &why));
        QVERIFY(QFileInfo::exists(mine) && !QFileInfo::exists(folder + "/moved.png"));
        // A file of the user's is never replaced by a rename either.
        QVERIFY(!ownership.rename(made, mine, &why));
        QCOMPARE(QFile(mine).size(), qint64(1));
        QVERIFY(QFileInfo::exists(made));

        // A symlink to someone else's file, or a path that climbs out with
        // "..", is judged by the file it reaches.
        const QString outside = dir.filePath("elsewhere.png");
        write(outside, "theirs");
        QVERIFY(QFile::link(outside, folder + "/link.png"));
        ownership.claim(folder + "/link.png");  // claims what it points at
        write(outside, "theirs, edited");       // then the user changes it
        QVERIFY(!ownership.trash(folder + "/link.png", &why));
        QVERIFY(why.contains("changed"));
        QVERIFY(QFileInfo::exists(outside));
        const QString other = dir.filePath("other.png");
        write(other, "theirs");
        QVERIFY(QFile::link(other, folder + "/sneaky.png"));
        QVERIFY(!ownership.trash(folder + "/sneaky.png", &why));
        QVERIFY(!ownership.trash(folder + "/../other.png", &why));
        QVERIFY(QFileInfo::exists(other));
        // A symlink planted where Oma Easel would write is not written through.
        QVERIFY(!ownership.mayWrite(folder + "/sneaky.png", &why));

        // Changed since Oma Easel made it: the user's now.
        const QString edited = file("edited.png");
        ownership.claim(edited);
        QTest::qWait(20);
        write(edited, "edited by hand");
        QVERIFY(!ownership.owns(edited, &why));
        QVERIFY(!ownership.trash(edited, &why));
        QVERIFY(QFileInfo::exists(edited));

        // What Oma Easel made can be renamed and deleted.
        QVERIFY(ownership.owns(made));
        QVERIFY(ownership.rename(made, folder + "/renamed.png", &why));
        QVERIFY(ownership.owns(folder + "/renamed.png"));
        QVERIFY(!ownership.owns(made));
        QVERIFY(ownership.trash(folder + "/renamed.png", &why));
        QVERIFY(!QFileInfo::exists(folder + "/renamed.png"));
        const QString scratch = file("scratch.png");
        ownership.claim(scratch);
        QVERIFY(ownership.remove(scratch, &why));
        QVERIFY(!QFileInfo::exists(scratch));
        // Gone from the list too: a new file by that name is the user's.
        write(scratch, "x");
        QVERIFY(!ownership.owns(scratch));
        qunsetenv("XDG_DATA_HOME");
    }

    // The app's own deletes go through the list: library trash, theme
    // backgrounds, versions replaced by a new one, and exports.
    void appDeletesOnlyWhatItMade()
    {
        if (QStandardPaths::findExecutable("magick").isEmpty())
            QSKIP("ImageMagick is not installed.");
        QTemporaryDir dir;
        qputenv("XDG_DATA_HOME", dir.filePath("data-home").toUtf8());
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#81a1c1\"\n");
        write(paths.currentThemeName, "nord\n");
        QImage image(120, 50, QImage::Format_RGB32);
        image.fill(Qt::darkGreen);
        QDir().mkpath(paths.stockThemes + "/nord/backgrounds");
        QVERIFY(image.save(paths.stockThemes + "/nord/backgrounds/1-lake.png"));
        DesktopBridge::Options bridge;
        bridge.commands = {"true", "true", "true", "false"};
        bridge.monitors = QList<Monitor>{{"DP-3", 120, 50}};
        DesktopBridge desktop(paths, bridge);
        const Library library(paths);
        QString error;
        auto url = [](const QString &path) { return QUrl::fromLocalFile(QFileInfo(path).canonicalFilePath()).toString(); };

        // A file the user dropped in the artwork folder isn't trashed.
        const QString batch = library.createBatch("nord", {{"scene", "Fjord"}, {"backend", "codex"}}, &error);
        QVERIFY(image.save(batch + "/dropped.png"));
        QVariantMap result = desktop.trash(url(batch + "/dropped.png"));
        QVERIFY(!result.value("ok").toBool());
        QVERIFY(QFileInfo::exists(batch + "/dropped.png"));
        // A candidate Oma Easel generated is.
        QVERIFY(image.save(Library::candidatePath(batch, 0)));
        Ownership(paths.data).claim(Library::candidatePath(batch, 0));
        QVERIFY(desktop.owns(url(Library::candidatePath(batch, 0))));
        QVERIFY(desktop.trash(url(Library::candidatePath(batch, 0))).value("ok").toBool());
        QVERIFY(!QFileInfo::exists(Library::candidatePath(batch, 0)));

        // Keeping one claims its master, record and export.
        QVERIFY(image.save(Library::candidatePath(batch, 1)));
        Ownership(paths.data).claim(Library::candidatePath(batch, 1));
        const auto theme = ThemeLibrary(paths).load("nord");
        const auto kept = library.keep(Library::candidatePath(batch, 1), *theme, Target{120, 50, {}}, "Dune", &error);
        QVERIFY2(kept, qPrintable(error));
        for (const QString &path : {kept->master, kept->sidecar, kept->exported})
            QVERIFY2(Ownership(paths.data).owns(path), qPrintable(path));
        // A background the user put in the theme's folder can't be deleted.
        QVERIFY(image.save(paths.userBackgrounds + "/nord/9-by-hand.png"));
        result = desktop.deleteBackground(url(paths.userBackgrounds + "/nord/9-by-hand.png"));
        QVERIFY(!result.value("ok").toBool());
        QVERIFY(QFileInfo::exists(paths.userBackgrounds + "/nord/9-by-hand.png"));
        // Nor renamed on disk; only the name Oma Easel shows changes.
        result = desktop.rename(url(paths.userBackgrounds + "/nord/9-by-hand.png"), "Lovely");
        QVERIFY(result.value("ok").toBool());
        QVERIFY(QFileInfo::exists(paths.userBackgrounds + "/nord/9-by-hand.png"));
        QVERIFY(!QFileInfo::exists(paths.userBackgrounds + "/nord/9-lovely.png"));

        // A new version doesn't replace a file of the user's at its path.
        QDir().mkpath(paths.userBackgrounds + "/nord/9x16");
        const QString base = QFileInfo(kept->exported).completeBaseName();
        const QString theirs = paths.userBackgrounds + "/nord/9x16/" + base + ".png";
        write(theirs, "theirs");
        QVERIFY(!library.keep(Library::candidatePath(batch, 1), *theme, Target{50, 90, {}}, {}, &error, {}, kept->exported));
        QCOMPARE(QFile(theirs).size(), qint64(6));
        // Without it in the way, the version is made, and a later one
        // replaces it.
        QFile::remove(theirs);
        auto version = library.keep(Library::candidatePath(batch, 1), *theme, Target{50, 90, {}}, {}, &error, {}, kept->exported);
        QVERIFY2(version, qPrintable(error));
        version = library.keep(Library::candidatePath(batch, 1), *theme, Target{50, 90, {}}, {}, &error, {}, kept->exported);
        QVERIFY2(version, qPrintable(error));
        QVERIFY(QFileInfo::exists(version->exported));

        // Exporting never writes over a file that isn't Oma Easel's.
        const QString foreign = paths.userBackgrounds + "/nord/foreign.webp";
        write(foreign, "theirs");
        QVERIFY(!library.exportImage(kept->master, foreign, Target{120, 50, {}}, {}, &error));
        QCOMPARE(QFile(foreign).size(), qint64(6));

        // Deleting the kept background takes what Oma Easel made with it,
        // and leaves a file of the user's beside it.
        QDir().mkpath(paths.userBackgrounds + "/nord/4x3");
        QVERIFY(image.save(paths.userBackgrounds + "/nord/4x3/" + base + ".png"));
        result = desktop.deleteBackground(url(kept->exported));
        QVERIFY2(result.value("ok").toBool(), qPrintable(result.value("message").toString()));
        QVERIFY(!QFileInfo::exists(kept->exported) && !QFileInfo::exists(kept->master) && !QFileInfo::exists(version->exported));
        QVERIFY(QFileInfo::exists(paths.userBackgrounds + "/nord/4x3/" + base + ".png"));
        QVERIFY(QFileInfo::exists(paths.userBackgrounds + "/nord/9-by-hand.png"));
        QVERIFY(QFileInfo::exists(paths.stockThemes + "/nord/backgrounds/1-lake.png"));
        qunsetenv("XDG_DATA_HOME");
    }

    // The renderer's install runs on its own thread while the library
    // claims its files; neither loses the other's.
    void claimsFromTwoThreadsAreAllKept()
    {
        QTemporaryDir dir;
        QStringList left, right;
        for (int i = 0; i < 40; ++i) {
            left << dir.filePath(QString("l%1.png").arg(i));
            right << dir.filePath(QString("r%1.png").arg(i));
            write(left.last(), "x");
            write(right.last(), "x");
        }
        const QString data = dir.filePath("data");
        QThread *thread = QThread::create([&] {
            for (const QString &file : right)
                Ownership(data).claim(file);
        });
        thread->start();
        for (const QString &file : left)
            Ownership(data).claim(file);
        thread->wait();
        delete thread;
        for (const QString &file : left + right)
            QVERIFY2(Ownership(data).owns(file), qPrintable(file));
    }

    // Files from before the list are claimed only where Oma Easel's own
    // records prove it made them.
    void olderFilesAreClaimedOnlyWithProof()
    {
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        const QString now = QDateTime::currentDateTime().addSecs(-5).toString(Qt::ISODate);
        // An older generation, with no candidate list, and a candidate made after it.
        const QString batch = paths.artwork + "/nord/20260101-000000-000";
        write(batch + "/batch.json", QJsonDocument(QJsonObject{{"backend", "codex"}, {"createdAt", now}}).toJson());
        write(batch + "/candidate-1.png", "x");
        write(batch + "/notes.png", "x");
        // A batch without a generation record proves nothing.
        const QString loose = paths.artwork + "/nord/20260101-000001-000";
        write(loose + "/batch.json", "{}");
        write(loose + "/candidate-1.png", "x");
        // A kept background's record names its export.
        write(paths.data + "/nord/2-dune.png", "m");
        write(paths.userBackgrounds + "/nord/2-dune.webp", "e");
        write(paths.data + "/nord/2-dune.json",
              QJsonDocument(QJsonObject{{"candidate", batch + "/candidate-1.png"}, {"keptAt", now},
                                        {"exported", paths.userBackgrounds + "/nord/2-dune.webp"}}).toJson());
        // A version Save set copied in before the list: no record.
        write(paths.userBackgrounds + "/nord/9x16/2-dune.png", "v");
        write(paths.userBackgrounds + "/nord/3-by-hand.png", "u");

        Ownership ownership(paths.data);
        ownership.adoptRecorded(paths.artwork);
        QVERIFY(ownership.owns(batch + "/candidate-1.png"));
        QVERIFY(ownership.owns(paths.data + "/nord/2-dune.png"));
        QVERIFY(ownership.owns(paths.data + "/nord/2-dune.json"));
        QVERIFY(ownership.owns(paths.userBackgrounds + "/nord/2-dune.webp"));
        QVERIFY(!ownership.owns(batch + "/notes.png"));
        QVERIFY(!ownership.owns(loose + "/candidate-1.png"));
        QVERIFY(!ownership.owns(paths.userBackgrounds + "/nord/9x16/2-dune.png"));
        QVERIFY(!ownership.owns(paths.userBackgrounds + "/nord/3-by-hand.png"));
        // Once only: a file appearing later isn't adopted.
        write(loose + "/candidate-2.png", "x");
        write(paths.artwork + "/nord/20260101-000002-000/batch.json",
              QJsonDocument(QJsonObject{{"backend", "codex"}, {"createdAt", now}}).toJson());
        write(paths.artwork + "/nord/20260101-000002-000/candidate-1.png", "x");
        ownership.adoptRecorded(paths.artwork);
        QVERIFY(!ownership.owns(paths.artwork + "/nord/20260101-000002-000/candidate-1.png"));
    }

    // Small draft groups share a line only where their headers fit: no
    // header runs under the next. Selecting is the check on a thumbnail;
    // the bar then offers the orphans, Clear, and says what is locked.
    void libraryHeadersNeverOverlapAndChecksSelect()
    {
        QTemporaryDir dir;
        qputenv("XDG_DATA_HOME", dir.filePath("data-home").toUtf8());
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#81a1c1\"\n");
        write(paths.currentThemeName, "nord\n");
        QImage image(120, 50, QImage::Format_RGB32);
        image.fill(Qt::darkRed);
        QDir().mkpath(paths.stockThemes + "/nord/backgrounds");
        QVERIFY(image.save(paths.stockThemes + "/nord/backgrounds/1-lake.png"));
        // One-image drafts, each from a different week; the last one isn't
        // on Oma Easel's list, so it is locked.
        const QDateTime now = QDateTime::currentDateTime();
        QStringList drafts;
        for (int weeks : {2, 6, 10, 14, 19, 25}) {
            const QString batch = paths.artwork + "/nord/" + now.addDays(-7 * weeks).toString("yyyyMMdd-HHmmss-zzz");
            write(batch + "/batch.json", QJsonDocument(QJsonObject{{"backend", "codex"}, {"scene", "Week " + QString::number(weeks)},
                                                                   {"createdAt", now.addDays(-7 * weeks).toString(Qt::ISODate)}}).toJson());
            QVERIFY(image.save(batch + "/candidate-1.png"));
            if (weeks != 25)
                Ownership(paths.data).claim(batch + "/candidate-1.png");
            drafts << QFileInfo(batch + "/candidate-1.png").canonicalFilePath();
        }
        write(paths.data + "/owned.json", [&] {
            QFile f(paths.data + "/owned.json");
            f.open(QIODevice::ReadOnly);
            QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
            o.insert("adopted", true);  // the locked one stays unproven
            return QJsonDocument(o).toJson();
        }());
        Studio::Options options;
        options.detectBackends = false;
        options.backend = "manual";
        options.monitors = {{"DP-3", 120, 50}};
        options.preview.shell = "true";
        Studio studio(paths, options);
        DesktopBridge::Options bridge;
        bridge.commands = {"true", "true", "true", "false"};
        bridge.monitors = QList<Monitor>{{"DP-3", 120, 50}};
        DesktopBridge desktop(paths, bridge);
        const QVariantMap data = desktop.collect();
        const QStringList images = data.value("images").toStringList();
        auto indexOf = [&](const QString &path) { return images.indexOf(QUrl::fromLocalFile(path).toString()); };

        QFile page(":/Dashboard.qml");
        QVERIFY(page.open(QIODevice::ReadOnly));
        QQuickStyle::setStyle("Basic");
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("desktop", &desktop);
        engine.rootContext()->setContextProperty("studio", &studio);
        engine.loadData(page.readAll().replace("/*LOCAL_DATA*/ {}", QJsonDocument(QJsonObject::fromVariantMap(data)).toJson()),
                        QUrl("qrc:/Dashboard.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        QObject *window = engine.rootObjects().first();
        auto *quick = qobject_cast<QQuickWindow *>(window);
        quick->resize(1360, 880);
        quick->show();
        QVERIFY(QTest::qWaitForWindowExposed(quick));

        // No header Select button any more.
        QVERIFY(!findItem(quick->contentItem(), "select-orphans"));
        std::function<void(QQuickItem *, QList<QQuickItem *> &)> headers = [&](QQuickItem *item, QList<QQuickItem *> &found) {
            if (item->objectName().startsWith("section-") && item->isVisible())
                found << item;
            for (QQuickItem *child : item->childItems())
                headers(child, found);
        };
        // The library expanded, so every group is laid out.
        window->setProperty("expanded", true);
        window->setProperty("page", 2);
        for (int filter : {1, 0}) {
            window->setProperty("filter", filter);
            for (int width : {700, 1000, 1360, 2200}) {
                quick->resize(width, 1200);
                QTest::qWait(150);
                QList<QQuickItem *> found;
                headers(quick->contentItem(), found);
                QVERIFY2(found.size() >= 6, qPrintable(QString::number(found.size())));
                QList<QRectF> boxes;
                for (QQuickItem *header : found) {
                    // Everything in it fits it,
                    QVERIFY2(header->implicitWidth() <= header->width() + 1,
                             qPrintable(QString("%1 at %2: %3 > %4").arg(header->objectName()).arg(width)
                                            .arg(header->implicitWidth()).arg(header->width())));
                    // with no label cut short,
                    for (QQuickItem *label : header->childItems())
                        QVERIFY2(!label->isVisible() || !label->property("truncated").toBool(),
                                 qPrintable(QString("%1 at %2: %3").arg(header->objectName()).arg(width)
                                                .arg(label->property("text").toString())));
                    boxes << header->mapRectToScene(QRectF(0, 0, header->width(), header->height()));
                }
                // and no two meet.
                for (int a = 0; a < boxes.size(); ++a)
                    for (int b = a + 1; b < boxes.size(); ++b)
                        QVERIFY2(!boxes[a].intersects(boxes[b]),
                                 qPrintable(QString("%1 and %2 at %3").arg(found[a]->objectName(), found[b]->objectName()).arg(width)));
            }
        }

        // The check on a thumbnail picks that image, and only that.
        window->setProperty("filter", 1);
        quick->resize(1360, 880);
        QTest::qWait(150);
        const int first = indexOf(drafts.at(0)), locked = indexOf(drafts.at(5));
        QVERIFY(first >= 0 && locked >= 0);
        const int selectedBefore = window->property("selected").toInt();
        QQuickItem *bar = findItem(quick->contentItem(), "clear-picked");
        QVERIFY(bar && !bar->isVisible());
        auto clickCheck = [&](int index) {
            QQuickItem *check = findItem(quick->contentItem(), "pick-" + QString::number(index));
            QVERIFY(check);
            // It shows on hover.
            const QPointF tile = check->parentItem()->mapToScene(QPointF(30, 40));
            QTest::mouseMove(quick, tile.toPoint());
            QTRY_VERIFY(check->isVisible());
            const QPoint at = check->mapToScene(QPointF(check->width() / 2, check->height() / 2)).toPoint();
            QTest::mouseClick(quick, Qt::LeftButton, Qt::NoModifier, at);
        };
        clickCheck(first);
        QTRY_COMPARE(window->property("picked").toList(), (QVariantList{first}));
        QCOMPARE(window->property("selected").toInt(), selectedBefore);
        QVERIFY(findItem(quick->contentItem(), "clear-picked")->isVisible());
        QVERIFY(findItem(quick->contentItem(), "library-trash")->property("enabled").toBool());
        QVERIFY(!findItem(quick->contentItem(), "picked-locked")->isVisible());
        // While picking, every check shows.
        QVERIFY(findItem(quick->contentItem(), "pick-" + QString::number(indexOf(drafts.at(3))))->isVisible());
        // The locked one can be picked; the bar says it won't be deleted.
        clickCheck(locked);
        QTRY_COMPARE(window->property("picked").toList().size(), 2);
        QVERIFY(findItem(quick->contentItem(), "picked-locked")->isVisible());
        QVERIFY(findItem(quick->contentItem(), "picked-locked")->property("text").toString().contains("not made by Oma Easel"));
        // Clicking it again drops it.
        clickCheck(locked);
        QTRY_COMPARE(window->property("picked").toList(), (QVariantList{first}));
        // The orphans in one go, from the bar.
        QQuickItem *more = findItem(quick->contentItem(), "pick-orphans");
        QVERIFY(more->isVisible());
        QTest::qWait(100);  // the bar lays out its new buttons
        QTest::mouseClick(quick, Qt::LeftButton, Qt::NoModifier,
                          more->mapToScene(QPointF(more->width() / 2, more->height() / 2)).toPoint());
        QTRY_COMPARE(window->property("picked").toList().size(), 6);
        QVERIFY(!findItem(quick->contentItem(), "pick-orphans")->isVisible());
        // Esc clears, and the bar goes.
        QTest::keyClick(quick, Qt::Key_Escape);
        QTRY_COMPARE(window->property("picked").toList().size(), 0);
        QVERIFY(!findItem(quick->contentItem(), "clear-picked")->isVisible());
        qunsetenv("XDG_DATA_HOME");
    }

    void dashboardDropsImagesWhoseFilesWentAway()
    {
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#81a1c1\"\n");
        write(paths.currentThemeName, "nord\n");
        QDir().mkpath(paths.stockThemes + "/nord/backgrounds");
        QImage wide(120, 50, QImage::Format_RGB32);
        wide.fill(Qt::blue);
        QVERIFY(wide.save(paths.stockThemes + "/nord/backgrounds/1-lake.png"));
        QVERIFY(wide.save(paths.stockThemes + "/nord/backgrounds/2-dune.png"));
        DesktopBridge::Options bridge;
        bridge.commands = {"true", "true", "true", "false"};
        bridge.monitors = QList<Monitor>{{"DP-3", 120, 50}};
        DesktopBridge desktop(paths, bridge);
        QVariantMap data = desktop.collect();
        data.insert("sets", QVariantList{QVariantMap{{"name", "Dune"}, {"theme", "nord"},
                                                     {"background", data.value("images").toList().value(1)}}});
        // Its theme is deleted while the app is open.
        QVERIFY(QFile::remove(paths.stockThemes + "/nord/backgrounds/2-dune.png"));

        QFile page(":/Dashboard.qml");
        QVERIFY(page.open(QIODevice::ReadOnly));
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("desktop", &desktop);
        engine.loadData(page.readAll().replace("/*LOCAL_DATA*/ {}", QJsonDocument(QJsonObject::fromVariantMap(data)).toJson()),
                        QUrl("qrc:/Dashboard.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        QObject *window = engine.rootObjects().first();
        auto *quick = qobject_cast<QQuickWindow *>(window);
        quick->resize(1360, 880);
        quick->show();
        QVERIFY(QTest::qWaitForWindowExposed(quick));
        window->setProperty("filter", 0);
        // It leaves the library, and its set leaves Sets.
        QTRY_COMPARE(window->property("missing").toList(), QVariantList{1});
        QCOMPARE(window->property("library").toList(), QVariantList{0});
        window->setProperty("filter", 3);
        QCOMPARE(window->property("galleryRows").toList().size(), 0);

        // Dragging the line above the library makes it taller.
        window->setProperty("filter", 0);
        QQuickItem *gallery = findItem(quick->contentItem(), "gallery");
        QQuickItem *splitter = findItem(quick->contentItem(), "library-splitter");
        QVERIFY(gallery && splitter);
        const qreal before = gallery->height();
        const QPoint grab = splitter->mapToScene(QPointF(splitter->width() / 2, 0)).toPoint();
        QTest::mousePress(quick, Qt::LeftButton, Qt::NoModifier, grab);
        for (int step = 1; step <= 10; ++step)
            QTest::mouseMove(quick, grab - QPoint(0, 20 * step), 10);
        QTest::mouseRelease(quick, Qt::LeftButton, Qt::NoModifier, grab - QPoint(0, 200), 10);
        QTRY_VERIFY(gallery->height() > before + 150);
    }

    void dashboardDoubleClickedSetStagesWholeSet()
    {
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#81a1c1\"\n");
        write(paths.currentThemeName, "nord\n");
        QDir().mkpath(paths.stockThemes + "/nord/backgrounds");
        QImage wide(120, 50, QImage::Format_RGB32);
        wide.fill(Qt::blue);
        QVERIFY(wide.save(paths.stockThemes + "/nord/backgrounds/1-lake.png"));
        wide.fill(Qt::red);
        QVERIFY(wide.save(paths.stockThemes + "/nord/backgrounds/2-dune.png"));

        Studio::Options options;
        options.detectBackends = false;
        options.backend = "manual";
        options.monitors = {{"DP-3", 120, 50}, {"DP-2", 50, 90}};
        options.preview.shell = "true";
        Studio studio(paths, options);
        DesktopBridge::Options bridge;
        bridge.commands = {"true", "true", "true", "false"};
        bridge.monitors = QList<Monitor>{{"DP-3", 120, 50}, {"DP-2", 50, 90}};
        DesktopBridge desktop(paths, bridge);
        const QVariantMap data = desktop.collect();

        QFile page(":/Dashboard.qml");
        QVERIFY(page.open(QIODevice::ReadOnly));
        QQuickStyle::setStyle("Basic");
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("desktop", &desktop);
        engine.rootContext()->setContextProperty("studio", &studio);
        engine.loadData(page.readAll().replace("/*LOCAL_DATA*/ {}", QJsonDocument(QJsonObject::fromVariantMap(data)).toJson()),
                        QUrl("qrc:/Dashboard.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        QObject *window = engine.rootObjects().first();
        auto *quick = qobject_cast<QQuickWindow *>(window);
        QVERIFY(quick);
        QCOMPARE(window->property("screens").toList().size(), 2);
        quick->resize(1360, 880);
        quick->show();
        QVERIFY(QTest::qWaitForWindowExposed(quick));

        // A set of image 0 on the first display and 1 on the second, while
        // the second display is selected and shows something else.
        window->setProperty("sets", QVariantList{QVariantMap{{"name", "Pair"}, {"theme", "nord"}, {"items", QVariantList{0, 1}}}});
        window->setProperty("staged", QVariantList{1, 0});
        window->setProperty("target", 1);
        window->setProperty("filter", 3);
        QQuickItem *thumb = nullptr;
        QTRY_VERIFY((thumb = findItem(quick->contentItem(), "thumb-0")) && thumb->width() > 0 && thumb->isVisible());
        QTest::qWait(50);
        const QPoint at = thumb->mapToScene(QPointF(thumb->width() / 2, thumb->height() / 2)).toPoint();
        // Double-clicking stages the whole set, not its first image on the
        // selected display.
        // Selecting one image of the set points out the other.
        window->setProperty("selected", 0);
        QCOMPARE(window->property("relatives").toList(), QVariantList{1});
        QTest::mouseDClick(quick, Qt::LeftButton, Qt::NoModifier, at);
        QTRY_COMPARE(window->property("staged").toList(), (QVariantList{0, 1}));
        QTest::qWait(50);
        QCOMPARE(window->property("staged").toList(), (QVariantList{0, 1}));
    }

    // A companion's colors are moved toward its main's, in place.
    void companionsTakeTheMainsTint()
    {
        QTemporaryDir dir;
        QImage main(80, 40, QImage::Format_RGB32), companion(40, 80, QImage::Format_RGB32);
        for (int y = 0; y < 40; ++y)
            for (int x = 0; x < 80; ++x)
                main.setPixelColor(x, y, QColor(20 + x / 4, 34 + y / 4, 50 + x / 8));
        for (int y = 0; y < 80; ++y)
            for (int x = 0; x < 40; ++x)
                companion.setPixelColor(x, y, QColor(60 + y / 4, 50 + x / 4, 40 + y / 8));
        const QString mainPath = dir.filePath("main.png"), companionPath = dir.filePath("companion.png");
        QVERIFY(main.save(mainPath));
        QVERIFY(companion.save(companionPath));
        const ColorMatch::Stats want = ColorMatch::measure(mainPath), before = ColorMatch::measure(companionPath);
        QString error;
        QVERIFY2(ColorMatch::transfer(mainPath, companionPath, 0.85, &error), qPrintable(error));
        const ColorMatch::Stats after = ColorMatch::measure(companionPath);
        auto distance = [](const ColorMatch::Stats &a, const ColorMatch::Stats &b) {
            return std::hypot(a.mean[0] - b.mean[0], a.mean[1] - b.mean[1], a.mean[2] - b.mean[2]);
        };
        QVERIFY(distance(after, want) < distance(before, want) * 0.3);
        // Still the companion: its own size and format.
        QCOMPARE(QImage(companionPath).size(), QSize(40, 80));
        QCOMPARE(QImageReader(companionPath).format(), QByteArray("png"));
        // A dark, cool picture says so, and names its colors.
        QCOMPARE(ColorMatch::tone(mainPath).left(10), QString("dark, cool"));
        const QStringList colors = ColorMatch::dominant(mainPath, 3);
        QVERIFY(!colors.isEmpty() && colors.size() <= 3);
        QVERIFY(colors.first().startsWith('#'));
        QVERIFY(!ColorMatch::transfer(dir.filePath("missing.png"), companionPath, 0.85, &error));
    }

    // Output's Companion set: candidates for the main, the main chosen, a
    // prompt for the other screen, and the set staged; only Save set saves it.
    void dashboardMakesACompanionSet()
    {
        if (QStandardPaths::findExecutable("magick").isEmpty())
            QSKIP("ImageMagick is not installed.");
        QTemporaryDir dir;
        qputenv("XDG_DATA_HOME", dir.filePath("data-home").toUtf8());
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#81a1c1\"\n");
        write(paths.currentThemeName, "nord\n");
        write(paths.stockThemes + "/jade-horse/colors.toml", "accent = \"#55aa77\"\n");
        QDir().mkpath(paths.stockThemes + "/nord/backgrounds");
        QImage image(120, 50, QImage::Format_RGB32);
        image.fill(Qt::blue);
        QVERIFY(image.save(paths.stockThemes + "/nord/backgrounds/1-lake.png"));
        QDir().mkpath(paths.stockThemes + "/jade-horse/backgrounds");
        QVERIFY(image.save(paths.stockThemes + "/jade-horse/backgrounds/1-pond.png"));
        image.fill(Qt::green);
        QVERIFY(image.save(dir.filePath("fixture.png")));
        const QString codex = dir.filePath("fake-codex");
        write(codex, "#!/bin/sh\n"
                     "while [ $# -gt 0 ]; do [ \"$1\" = --output-last-message ] && out=\"$2\"; shift; done\n"
                     "dest='" + paths.codexImages.toUtf8() + "'/run-$$/image.png\n"
                     "mkdir -p \"$(dirname \"$dest\")\" && cp '" + dir.filePath("fixture.png").toUtf8() + "' \"$dest\"\n"
                     "echo \"$dest\" > \"$out\"\n");
        QVERIFY(QFile::setPermissions(codex, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));

        const QList<Monitor> monitors{{"DP-2", 50, 90}, {"DP-3", 120, 50}};
        Studio::Options options;
        options.detectBackends = false;
        options.backend = "codex";
        options.codex = codex;
        options.monitors = monitors;
        options.preview.shell = "true";
        Studio studio(paths, options);
        DesktopBridge::Options bridge;
        bridge.commands = {"true", "true", "true", "false"};
        bridge.monitors = monitors;
        DesktopBridge desktop(paths, bridge);
        const QVariantMap data = desktop.collect();

        QFile page(":/Dashboard.qml");
        QVERIFY(page.open(QIODevice::ReadOnly));
        QQuickStyle::setStyle("Basic");
        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty("desktop", &desktop);
        engine.rootContext()->setContextProperty("studio", &studio);
        engine.loadData(page.readAll().replace("/*LOCAL_DATA*/ {}", QJsonDocument(QJsonObject::fromVariantMap(data)).toJson()),
                        QUrl("qrc:/Dashboard.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        QObject *window = engine.rootObjects().first();
        auto *quick = qobject_cast<QQuickWindow *>(window);
        QVERIFY(quick);
        quick->resize(1360, 880);
        quick->show();
        QVERIFY(QTest::qWaitForWindowExposed(quick));

        // Output lists the screens, then Companion set; choosing it puts the
        // main on the largest screen.
        QQuickItem *output = findItem(quick->contentItem(), "output-pick");
        QVERIFY(output);
        QCOMPARE(output->property("count").toInt(), 3);
        QVERIFY(QMetaObject::invokeMethod(window, "chooseOutput", Q_ARG(QVariant, 2)));
        QVERIFY(window->property("companionOutput").toBool());
        const QVariantList screens = window->property("screens").value<QJSValue>().toVariant().toList();
        const int wide = window->property("target").toInt();
        QCOMPARE(screens.at(wide).toMap().value("name").toString(), QString("DP-3"));
        QCOMPARE(output->property("currentIndex").toInt(), 2);
        // Step 1 is the main: options are made, then one is made the main.
        QCOMPARE(window->property("companionStep").toInt(), 1);
        QVERIFY(!window->property("companionOptions").toBool());

        // The first generation makes the main's candidates.
        window->findChild<QObject *>("sceneField")->setProperty("text", "green hills");
        window->setProperty("count", 2);
        QVERIFY(QMetaObject::invokeMethod(window, "generate"));
        QCOMPARE(studio.candidates().size(), 2);
        QTRY_VERIFY_WITH_TIMEOUT(!studio.busy(), 10000);
        QTRY_COMPARE(window->property("results").toList().size(), 2);
        const int main = window->property("results").toList().at(1).toInt();

        // Chosen, the main leaves a prompt for the tall screen, from its scene.
        // Still step 1: each option has its own "Make main", on the tile.
        QCOMPARE(window->property("companionStep").toInt(), 1);
        QVERIFY(window->property("companionOptions").toBool());
        QQuickItem *makeMain = nullptr;
        QTRY_VERIFY((makeMain = findItem(quick->contentItem(), "use-as-main-1")) && makeMain->isVisible()
                    && makeMain->width() > 0);
        QTest::qWait(50);
        QTest::mouseClick(quick, Qt::LeftButton, Qt::NoModifier,
                          makeMain->mapToScene(QPointF(makeMain->width() / 2, makeMain->height() / 2)).toPoint());
        QTRY_COMPARE(window->property("companionStep").toInt(), 2);
        QVERIFY(findItem(quick->contentItem(), "companion-main")->isVisible());
        QVERIFY(!findItem(quick->contentItem(), "sceneField")->isVisible());
        QVariantMap flow = window->property("companionFlow").toMap();
        QCOMPARE(flow.value("stage").toString(), QString("prompts"));
        const QVariantList companionSlots = flow.value("slots").toList();
        QCOMPARE(companionSlots.size(), 1);
        QCOMPARE(screens.at(companionSlots.at(0).toMap().value("screen").toInt()).toMap().value("name").toString(),
                 QString("DP-2"));
        QCOMPARE(companionSlots.at(0).toMap().value("scene").toString(), QString("green hills"));
        QQuickItem *slotScene = nullptr;
        QTRY_VERIFY((slotScene = findItem(quick->contentItem(), "companion-scene-0")) && slotScene->isVisible());
        slotScene->setProperty("text", "a lighthouse on green hills");
        // Step 3 offers the Companion panel's relationships for each screen.
        QQuickItem *relation = findItem(quick->contentItem(), "companion-relation-0");
        QVERIFY(relation && relation->isVisible());
        QCOMPARE(relation->property("count").toInt(), 4);
        QCOMPARE(relation->property("currentIndex").toInt(), 0);
        QMetaObject::invokeMethod(relation, "activated", Q_ARG(int, 3));

        // Then one companion is made, painted to match the main...
        QVERIFY(QMetaObject::invokeMethod(window, "generate"));
        QCOMPARE(studio.candidates().size(), 1);
        const QString companionBatch = QFileInfo(studio.candidates().at(0).toMap().value("path").toString()).absolutePath();
        const QString prompt = Library::readBatch(companionBatch).value("prompt").toString();
        QVERIFY(prompt.contains("main wallpaper of a matching set"));
        QVERIFY(prompt.contains("Scene: a lighthouse on green hills"));
        QVERIFY(prompt.contains("complements the main wallpaper"));
        QVERIFY(prompt.contains("main wallpaper's exact colors"));
        QVERIFY(!prompt.contains("Build the color palette from these theme colors"));
        QCOMPARE(studio.references().value(0), window->property("pics").toList().at(main).toUrl().toLocalFile());

        // ...and the set is staged, not saved. Preview, Save set and Apply all
        // work on it, in any order.
        // The next set starts fresh, from step 1.
        QTRY_COMPARE_WITH_TIMEOUT(window->property("companionStep").toInt(), 1, 10000);
        QVERIFY(window->property("companionOutput").toBool());
        QTRY_VERIFY(window->property("message").toString().startsWith("Companions ready"));
        QVERIFY(desktop.collect().value("sets").toList().isEmpty());
        QVERIFY(window->property("sets").toList().isEmpty());
        QCOMPARE(window->property("staged").toList().at(wide).toInt(), main);
        QVERIFY(window->property("staged").toList().at(1 - wide).toInt() != main);
        for (const char *name : {"stage-preview", "stage-save", "stage-apply"}) {
            QQuickItem *stage = findItem(quick->contentItem(), name);
            QVERIFY(stage && stage->isVisible() && stage->isEnabled());
        }
        // Apply offers to save the set first. Cancel leaves everything be;
        // applying without saving goes ahead and saves none.
        QObject *dialog = window->findChild<QObject *>("save-set");
        QVERIFY(dialog);
        QVERIFY(QMetaObject::invokeMethod(findItem(quick->contentItem(), "stage-apply"), "click"));
        QTRY_VERIFY(dialog->property("opened").toBool());
        QVERIFY(QMetaObject::invokeMethod(dialog, "reject"));
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QVERIFY(window->property("applying").isNull());
        QVERIFY(!window->property("applyAfterSave").toBool());
        QVERIFY(QMetaObject::invokeMethod(findItem(quick->contentItem(), "stage-apply"), "click"));
        QTRY_VERIFY(dialog->property("opened").toBool());
        QSignalSpy applied(&desktop, &DesktopBridge::applyFinished);
        QVERIFY(QMetaObject::invokeMethod(dialog, "discarded"));
        QTRY_VERIFY(!dialog->property("visible").toBool());
        QTRY_COMPARE(applied.size(), 1);
        QTRY_VERIFY(window->property("applying").isNull());
        QVERIFY(desktop.collect().value("sets").toList().isEmpty());
        // Save set suggests the scene's name and records the main.
        QVERIFY(QMetaObject::invokeMethod(findItem(quick->contentItem(), "stage-save"), "click"));
        QTRY_VERIFY(dialog->property("visible").toBool());
        QCOMPARE(window->findChild<QObject *>("set-name")->property("text").toString(), QString("Green hills set"));
        // Its buttons are its own again, not the Apply prompt's.
        QQmlExpression saveLabel(qmlContext(dialog), dialog, "standardButton(2048).text + '|' + standardButton(8388608)");
        QCOMPARE(saveLabel.evaluate().toString(), QString("Save|null"));
        QVERIFY(QMetaObject::invokeMethod(dialog, "accept"));
        const QVariantList sets = desktop.collect().value("sets").toList();
        QCOMPARE(sets.size(), 1);
        // Saved now, so Apply asks nothing.
        QVERIFY(QMetaObject::invokeMethod(findItem(quick->contentItem(), "stage-apply"), "click"));
        QVERIFY(!window->property("applyAfterSave").toBool());
        QTRY_COMPARE(applied.size(), 2);
        // Save and apply does both.
        window->setProperty("staged", QVariantList{main, main});
        QVERIFY(QMetaObject::invokeMethod(findItem(quick->contentItem(), "stage-apply"), "click"));
        QTRY_VERIFY(dialog->property("opened").toBool());
        window->findChild<QObject *>("set-name")->setProperty("text", "Twins");
        QVERIFY(QMetaObject::invokeMethod(dialog, "accept"));
        QCOMPARE(window->property("sets").toList().size(), 2);
        QTRY_COMPARE(applied.size(), 3);
        QVERIFY(desktop.deleteSet("nord", "Twins", false).value("ok").toBool());
        window->setProperty("sets", QVariantList{window->property("sets").toList().at(0)});
        window->setProperty("staged", window->property("sets").toList().at(0).toMap().value("items"));
        const QVariantMap set = sets.at(0).toMap();
        QCOMPARE(set.value("name").toString(), QString("Green hills set"));
        QCOMPARE(set.value("main").toString(), set.value("displays").toMap().value("DP-3").toString());
        QVERIFY(set.value("displays").toMap().value("DP-2").toString().contains("/9x16/"));
        const QVariantList saved = window->property("sets").toList();
        QCOMPARE(saved.size(), 1);
        QCOMPARE(saved.at(0).toMap().value("items").toList(), window->property("staged").toList());

        // "✓ Main" goes back to step 1 with the options kept; Start over
        // clears them.
        QVERIFY(QMetaObject::invokeMethod(window, "useAsMain", Q_ARG(QVariant, main)));
        window->setProperty("view", 3);
        QCOMPARE(window->property("companionStep").toInt(), 2);
        QQuickItem *mainStep = nullptr;
        QTRY_VERIFY((mainStep = findItem(quick->contentItem(), "companion-step-1")) && mainStep->isVisible());
        QTest::qWait(50);
        const QPoint mainTab = mainStep->mapToScene(QPointF(mainStep->width() / 2, mainStep->height() / 2)).toPoint();
        QTest::mouseClick(quick, Qt::LeftButton, Qt::NoModifier, mainTab);
        QTRY_COMPARE(window->property("companionStep").toInt(), 1);
        QCOMPARE(window->property("companionFlow").toMap().value("main").toInt(), -1);
        QVERIFY(window->property("companionOptions").toBool());
        // The current step's tab does nothing.
        QTest::mouseClick(quick, Qt::LeftButton, Qt::NoModifier, mainTab);
        QCOMPARE(window->property("companionStep").toInt(), 1);
        QVERIFY(QMetaObject::invokeMethod(window, "useAsMain", Q_ARG(QVariant, main)));
        QQuickItem *startOver = nullptr;
        QTRY_VERIFY((startOver = findItem(quick->contentItem(), "start-over")) && startOver->isVisible());
        QVERIFY(QMetaObject::invokeMethod(startOver, "click"));
        QTRY_COMPARE(window->property("companionStep").toInt(), 1);
        QVERIFY(!window->property("companionOptions").toBool());

        // A library image picked as the main can be cleared: its second
        // click, its ×, or Esc. Nothing shows until one is picked.
        QCOMPARE(window->property("companionPick").toInt(), -1);
        QVERIFY(!findItem(quick->contentItem(), "companion-pick")->isVisible());
        window->setProperty("filter", 1);
        int lakeIndex = -1;
        const QVariantList pics = window->property("pics").toList();
        for (int i = 0; i < pics.size(); ++i)
            if (pics.at(i).toString().endsWith("/nord/backgrounds/1-lake.png"))
                lakeIndex = i;
        QVERIFY(lakeIndex >= 0);
        QQuickItem *lake = nullptr;
        QTRY_VERIFY((lake = findItem(quick->contentItem(), "thumb-" + QString::number(lakeIndex))) && lake->isVisible()
                    && lake->width() > 0);
        QTest::qWait(50);
        const QPoint lakeAt = lake->mapToScene(QPointF(lake->width() / 2, lake->height() / 2)).toPoint();
        QTest::mouseClick(quick, Qt::LeftButton, Qt::NoModifier, lakeAt);
        QTRY_COMPARE(window->property("companionPick").toInt(), lakeIndex);
        QTRY_VERIFY(findItem(quick->contentItem(), "companion-pick")->isVisible());
        QTest::qWait(400);
        QTest::mouseClick(quick, Qt::LeftButton, Qt::NoModifier, lakeAt);
        QTRY_COMPARE(window->property("companionPick").toInt(), -1);
        QTest::qWait(400);
        QTest::mouseClick(quick, Qt::LeftButton, Qt::NoModifier, lakeAt);
        QTRY_COMPARE(window->property("companionPick").toInt(), lakeIndex);
        QQuickItem *clear = nullptr;
        QTRY_VERIFY((clear = findItem(quick->contentItem(), "clear-pick")) && clear->isVisible());
        QVERIFY(QMetaObject::invokeMethod(clear, "click"));
        QTRY_COMPARE(window->property("companionPick").toInt(), -1);
        QVERIFY(QMetaObject::invokeMethod(window, "setCompanionPick", Q_ARG(QVariant, lakeIndex)));
        QCOMPARE(window->property("companionPick").toInt(), lakeIndex);
        QTest::keyClick(quick, Qt::Key_Escape);
        QTRY_COMPARE(window->property("companionPick").toInt(), -1);
        QCOMPARE(window->property("companionStep").toInt(), 1);
        QCOMPARE(window->property("refs").toList(), QVariantList{});

        // Another theme starts over too: the main belongs to the old one.
        QVERIFY(QMetaObject::invokeMethod(window, "useAsMain", Q_ARG(QVariant, main)));
        QCOMPARE(window->property("companionStep").toInt(), 2);
        const QStringList themes = window->property("themes").toStringList();
        QVERIFY(themes.contains("jade-horse"));
        window->setProperty("themeIndex", themes.indexOf("jade-horse"));
        QTRY_COMPARE(window->property("companionStep").toInt(), 1);
        qunsetenv("XDG_DATA_HOME");
    }

    // What the bar widget's panel lists and applies.
    void panelListsAndAppliesAThemesLibrary()
    {
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        for (const QString &slug : {QString("nord"), QString("jade-horse")})
            write(paths.stockThemes + "/" + slug + "/colors.toml", "accent = \"#81a1c1\"\n");
        write(paths.currentThemeName, "nord\n");
        const QString lake = paths.stockThemes + "/nord/backgrounds/1-lake.png";
        const QString harbor = paths.userBackgrounds + "/jade-horse/7-misty-harbor.png";
        const QString tall = paths.userBackgrounds + "/jade-horse/9x16/7-misty-harbor.png";
        QImage image(120, 50, QImage::Format_RGB32);
        image.fill(Qt::blue);
        for (const QString &path : {lake, harbor, tall}) {
            QDir().mkpath(QFileInfo(path).absolutePath());
            QVERIFY(image.save(path));
        }
        const QString link = QFileInfo(paths.currentThemeName).absolutePath() + "/background";
        QVERIFY(QFile::link(lake, link));
        auto url = [](const QString &path) { return QUrl::fromLocalFile(path).toString(); };
        const QJsonObject set{{"name", "Harbor"}, {"theme", "jade-horse"}, {"background", url(harbor)},
                              {"displays", QJsonObject{{"DP-3", url(harbor)}, {"DP-2", url(tall)}}}};
        const QJsonObject lost{{"name", "Lost"}, {"theme", "nord"}, {"background", url(dir.filePath("gone.png"))},
                               {"displays", QJsonObject()}};
        write(paths.data + "/sets.json", QJsonDocument(QJsonArray{set, lost}).toJson());

        const QString log = dir.filePath("commands.log");
        auto script = [&](const QString &name, const QByteArray &body) {
            write(dir.filePath(name), "#!/bin/sh\n" + body);
            QVERIFY(QFile::setPermissions(dir.filePath(name), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        };
        script("bg-set", "ln -sfn \"$1\" '" + link.toUtf8() + "'\n");
        script("theme-set", "echo \"theme $1\" >> '" + log.toUtf8() + "'\nprintf '%s\\n' \"$1\" > '"
                                + paths.currentThemeName.toUtf8() + "'\n");
        script("shell", "echo \"$*\" >> '" + log.toUtf8() + "'\n[ \"$2\" = shown ] && printf 'DP-3\\t%s\\nDP-2\\t%s\\n' '"
                            + harbor.toUtf8() + "' '" + tall.toUtf8() + "'\nexit 0\n");
        DesktopBridge::Options options;
        options.commands = {"true", dir.filePath("bg-set"), dir.filePath("theme-set"), dir.filePath("shell")};
        options.monitors = QList<Monitor>{{"DP-2", 1440, 2560}, {"DP-3", 3440, 1440}};
        options.verifyInterval = 10;
        DesktopBridge desktop(paths, options);

        // The current theme by default, with what the desktop shows marked;
        // a set with a missing image is left out, and nothing is recorded.
        QVariantMap data = desktop.panel();
        QCOMPARE(data.value("theme").toString(), QString("nord"));
        QCOMPARE(data.value("themes").toList().size(), 2);
        QCOMPARE(data.value("images").toList().size(), 1);
        const QVariantMap first = data.value("images").toList().first().toMap();
        QCOMPARE(first.value("name").toString(), QString("Lake"));
        QCOMPARE(first.value("kind").toString(), QString("original"));
        QVERIFY(first.value("shown").toBool());
        QVERIFY(QFileInfo(first.value("thumb").toString()).isFile());
        QCOMPARE(data.value("sets").toList().size(), 1);
        QVERIFY(!QFileInfo::exists(paths.data + "/launches.json"));
        // Another theme: its versions for other shapes aren't listed.
        data = desktop.panel("jade-horse");
        QCOMPARE(data.value("current").toString(), QString("nord"));
        QCOMPARE(data.value("images").toList().size(), 1);
        QCOMPARE(data.value("images").toList().first().toMap().value("kind").toString(), QString("saved"));

        // A background has to be the theme's, and a set has to exist.
        QSignalSpy done(&desktop, &DesktopBridge::applyFinished);
        desktop.applyBackground(lake, "jade-horse");
        QVERIFY(!done.takeFirst().at(0).toBool());
        desktop.applySet("nord", "Harbor");
        QVERIFY(!done.takeFirst().at(0).toBool());
        QCOMPARE(QFileInfo(link).symLinkTarget(), lake);

        // Applying one from another theme switches first, and ends another
        // process's preview for good.
        write(paths.data + "/preview.json", "{}");
        desktop.applyBackground(harbor, "jade-horse");
        QCOMPARE(done.size(), 1);
        QVERIFY2(done.first().at(0).toBool(), qPrintable(done.first().at(1).toString()));
        done.clear();
        QCOMPARE(ThemeLibrary(paths).currentSlug(), QString("jade-horse"));
        QCOMPARE(QFileInfo(link).symLinkTarget(), harbor);
        QVERIFY(!QFileInfo::exists(paths.data + "/preview.json"));

        // A set goes on the displays it was saved for; with another one
        // connected, its background and versions do instead.
        write(paths.currentThemeName, "nord\n");
        desktop.applySet("jade-horse", "Harbor");
        QTRY_COMPARE(done.size(), 1);
        QCOMPARE(done.first().at(1).toString(), QString("Switched to jade-horse. Applied to 2 display(s)."));
        options.monitors->append(Monitor{"DP-9", 1920, 1080});
        DesktopBridge more(paths, options);
        QSignalSpy moreDone(&more, &DesktopBridge::applyFinished);
        more.applySet("jade-horse", "Harbor");
        QCOMPARE(moreDone.size(), 1);
        QVERIFY2(moreDone.first().at(0).toBool(), qPrintable(moreDone.first().at(1).toString()));
    }

    void dashboardAppliesEachDisplaysImage()
    {
        QTemporaryDir dir;
        const Paths paths = Paths::underRoot(dir.path());
        write(paths.stockThemes + "/nord/colors.toml", "accent = \"#81a1c1\"\n");
        write(paths.currentThemeName, "nord\n");
        const QString current = QFileInfo(paths.currentThemeName).absolutePath();
        const QString wide = paths.stockThemes + "/nord/backgrounds/1-lake.png";
        const QString tall = paths.stockThemes + "/nord/backgrounds/2-forest.png";
        QImage landscape(120, 50, QImage::Format_RGB32), portrait(50, 90, QImage::Format_RGB32);
        landscape.fill(Qt::blue);
        portrait.fill(Qt::yellow);
        QDir().mkpath(QFileInfo(wide).absolutePath());
        QVERIFY(landscape.save(wide));
        QVERIFY(portrait.save(tall));

        const QString log = dir.filePath("commands.log");
        const QString link = current + "/background";
        auto script = [&](const QString &name, const QByteArray &body) {
            write(dir.filePath(name), "#!/bin/sh\n" + body);
            QVERIFY(QFile::setPermissions(dir.filePath(name), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
        };
        script("bg-set", "echo set >> '" + log.toUtf8() + "'\nln -sfn \"$1\" '" + link.toUtf8() + "'\n");
        // The fake renderer shows a 9x16 version of the background on DP-2.
        script("shell", "echo \"$*\" >> '" + log.toUtf8() + "'\n"
                        "if [ \"$1\" = background ] && [ \"$2\" = shown ]; then\n"
                        "  base=$(readlink '" + link.toUtf8() + "')\n"
                        "  name=$(basename \"$base\"); name=${name%.*}\n"
                        "  theme=$(cat '" + paths.currentThemeName.toUtf8() + "')\n"
                        "  version=$(ls '" + paths.userBackgrounds.toUtf8() + "/'\"$theme\"/9x16/\"$name\".* 2>/dev/null | head -1)\n"
                        "  [ -n \"$version\" ] || version=$base\n"
                        "  printf 'DP-3\\t%s\\nDP-2\\t%s\\n' \"$base\" \"$version\"\n"
                        "fi\nexit 0\n");
        script("no-renderer", "echo \"$*\" >> '" + log.toUtf8() + "'\nexit 0\n");

        DesktopBridge::Options options;
        script("theme-set", "echo \"theme $1\" >> '" + log.toUtf8() + "'\nprintf '%s\\n' \"$1\" > '"
                                + paths.currentThemeName.toUtf8() + "'\n");
        options.commands = {"true", dir.filePath("bg-set"), dir.filePath("theme-set"), dir.filePath("shell")};
        options.monitors = QList<Monitor>{{"DP-2", 1440, 2560}, {"DP-3", 3440, 1440}};
        options.verifyInterval = 10;
        auto assignments = [](const QString &main, const QString &side) {
            return QVariantList{QVariantMap{{"name", "DP-3"}, {"path", QUrl::fromLocalFile(main).toString()}},
                                QVariantMap{{"name", "DP-2"}, {"path", side}}};
        };
        const QString version = paths.userBackgrounds + "/nord/9x16/1-lake.png";

        // The dashboard reads the theme, its images and the displays, largest first.
        DesktopBridge desktop(paths, options);
        const QVariantMap data = desktop.collect();
        QCOMPARE(data.value("images").toStringList().size(), 2);
        QCOMPARE(data.value("displays").toList().first().toMap().value("name").toString(), QString("DP-3"));
        QVERIFY(data.value("themes").toMap().contains("nord"));
        QVERIFY(desktop.perScreen());

        // Same-shape conflicts and a missing renderer change nothing.
        options.monitors = QList<Monitor>{{"DP-2", 1440, 2560}, {"DP-3", 3440, 1440}, {"DP-1", 1440, 2560}};
        DesktopBridge twins(paths, options);
        QSignalSpy twinsDone(&twins, &DesktopBridge::applyFinished);
        auto three = assignments(wide, tall);
        three << QVariantMap{{"name", "DP-1"}, {"path", wide}};
        twins.apply(three);
        QCOMPARE(twinsDone.size(), 1);
        QVERIFY(!twinsDone.first().at(0).toBool());
        QVERIFY(twinsDone.first().at(1).toString().contains("same shape"));
        options.monitors = QList<Monitor>{{"DP-2", 1440, 2560}, {"DP-3", 3440, 1440}};
        options.commands.shell = dir.filePath("no-renderer");
        DesktopBridge plain(paths, options);
        QSignalSpy plainDone(&plain, &DesktopBridge::applyFinished);
        plain.apply(assignments(wide, tall));
        QVERIFY(plainDone.first().at(1).toString().contains("renderer"));
        QVERIFY(!QFileInfo::exists(version));
        QVERIFY(!QFileInfo::exists(link));

        // The portrait image becomes a 9x16 version of the background.
        QSignalSpy done(&desktop, &DesktopBridge::applyFinished);
        desktop.apply(assignments(wide, tall));
        QTRY_COMPARE(done.size(), 1);
        QVERIFY2(done.first().at(0).toBool(), qPrintable(done.first().at(1).toString()));
        QCOMPARE(done.first().at(1).toString(), QString("Applied to 2 display(s)."));
        QCOMPARE(QFileInfo(link).symLinkTarget(), wide);
        QCOMPARE(QImage(version).size(), QSize(50, 90));
        QFile commands(log);
        QVERIFY(commands.open(QIODevice::ReadOnly));
        const QByteArray order = commands.readAll();
        QVERIFY(order.indexOf("clearScreens") < order.indexOf("rescanVersions"));
        QVERIFY(order.indexOf("rescanVersions") < order.indexOf("set\n"));
        QVERIFY(order.indexOf("setInstant") > order.indexOf("set\n"));
        QVERIFY(!order.contains("setScreen"));

        // Applying the same set again reuses the version; a different portrait
        // image is refused rather than replacing it.
        desktop.apply(assignments(wide, tall));
        QTRY_COMPARE(done.size(), 2);
        QVERIFY(done.last().at(0).toBool());
        const QString other = paths.stockThemes + "/nord/backgrounds/3-meadow.png";
        portrait.fill(Qt::green);
        QVERIFY(portrait.save(other));
        desktop.apply(assignments(wide, other));
        QTRY_COMPARE(done.size(), 3);
        QVERIFY(!done.last().at(0).toBool());
        QVERIFY(done.last().at(1).toString().contains("already has a 9x16 version"));
        QCOMPARE(QImage(version).pixelColor(0, 0), QColor(Qt::yellow));
        // A set saved to another theme becomes that theme's background, with
        // its version, and applying it switches to that theme first.
        write(paths.stockThemes + "/jade-horse/colors.toml", "accent = \"#55aa77\"\n");
        const QVariantMap saved = desktop.saveSet("jade-horse", "Mystic Japan", assignments(wide, tall));
        QVERIFY2(saved.value("ok").toBool(), qPrintable(saved.value("message").toString()));
        // The main image is exported in the Settings format at the main
        // display's size; versions are copied as they are.
        const QString jadeMain = paths.userBackgrounds + "/jade-horse/1-mystic-japan.webp";
        const QString jadeVersion = paths.userBackgrounds + "/jade-horse/9x16/1-mystic-japan.png";
        QCOMPARE(QImage(jadeMain).size(), QSize(3440, 1440));
        QCOMPARE(QImage(jadeVersion).size(), QSize(50, 90));
        const QVariantMap set = saved.value("set").toMap();
        QCOMPARE(set.value("theme").toString(), QString("jade-horse"));
        QCOMPARE(set.value("displays").toMap().value("DP-2").toString(), QUrl::fromLocalFile(jadeVersion).toString());
        QCOMPARE(desktop.collect().value("sets").toList().size(), 1);
        // Saving it again under the same name replaces the record, not the files.
        QVERIFY(desktop.saveSet("jade-horse", "Mystic Japan", QVariantList{
            QVariantMap{{"name", "DP-3"}, {"path", jadeMain}}, QVariantMap{{"name", "DP-2"}, {"path", jadeVersion}}})
                    .value("ok").toBool());
        QCOMPARE(desktop.collect().value("sets").toList().size(), 1);
        QCOMPARE(QDir(paths.userBackgrounds + "/jade-horse").entryList(QDir::Files).size(), 1);

        QVERIFY(QFile::remove(log));
        const QVariantMap displays = set.value("displays").toMap();
        desktop.apply(QVariantList{QVariantMap{{"name", "DP-3"}, {"path", displays.value("DP-3")}},
                                   QVariantMap{{"name", "DP-2"}, {"path", displays.value("DP-2")}}},
                      "jade-horse");
        QTRY_COMPARE(done.size(), 4);
        QVERIFY2(done.last().at(0).toBool(), qPrintable(done.last().at(1).toString()));
        QCOMPARE(done.last().at(1).toString(), QString("Switched to jade-horse. Applied to 2 display(s)."));
        QCOMPARE(ThemeLibrary(paths).currentSlug(), QString("jade-horse"));
        QCOMPARE(QFileInfo(link).symLinkTarget(), jadeMain);
        QFile second(log);
        QVERIFY(second.open(QIODevice::ReadOnly));
        const QByteArray switched = second.readAll();
        QVERIFY(switched.contains("theme jade-horse"));
        QVERIFY(switched.indexOf("theme jade-horse") < switched.indexOf("set\n"));

        // Themes that are not installed are refused.
        QVERIFY(!desktop.saveSet("missing", "x", assignments(wide, tall)).value("ok").toBool());

        // Library artwork is exported into the theme on Apply, once.
        QString error;
        const QString batch = Library(paths).createBatch("jade-horse", {{"scene", "Misty harbor"}}, &error);
        const QString art = Library::candidatePath(batch, 0);
        QVERIFY(landscape.save(art));
        const QString jadeVersionUrl = QUrl::fromLocalFile(jadeVersion).toString();
        auto library = QVariantList{QVariantMap{{"name", "DP-3"}, {"path", QUrl::fromLocalFile(art).toString()}},
                                    QVariantMap{{"name", "DP-2"}, {"path", jadeVersionUrl}}};
        Settings settings(paths.settings);
        settings.setExportFormat("jpeg");
        desktop.setSettings(&settings);
        desktop.apply(library, "jade-horse");
        QTRY_COMPARE(done.size(), 5);
        QVERIFY2(done.last().at(0).toBool(), qPrintable(done.last().at(1).toString()));
        const QString harbor = paths.userBackgrounds + "/jade-horse/2-misty-harbor.jpg";
        QCOMPARE(QFileInfo(link).symLinkTarget(), harbor);
        QVERIFY(QFileInfo::exists(paths.userBackgrounds + "/jade-horse/9x16/2-misty-harbor.png"));
        desktop.apply(library, "jade-horse");
        QTRY_COMPARE(done.size(), 6);
        QVERIFY(done.last().at(0).toBool());
        QCOMPARE(QDir(paths.userBackgrounds + "/jade-horse").entryList(QDir::Files).size(), 2);

        // A preview copies nothing and Revert puts the desktop back.
        QSignalSpy previewed(&desktop, &DesktopBridge::previewFinished);
        QVERIFY(QFile::remove(log));
        desktop.preview(assignments(wide, tall));
        QCOMPARE(previewed.size(), 1);
        QVERIFY2(previewed.last().at(0).toBool(), qPrintable(previewed.last().at(1).toString()));
        QVERIFY(desktop.previewing());
        QVERIFY(QFileInfo::exists(paths.data + "/preview.json"));
        QCOMPARE(QFileInfo(link).symLinkTarget(), harbor);
        desktop.revert();
        QVERIFY(!desktop.previewing());
        QVERIFY(!QFileInfo::exists(paths.data + "/preview.json"));
        QFile previewLog(log);
        QVERIFY(previewLog.open(QIODevice::ReadOnly));
        const QByteArray previewOrder = previewLog.readAll();
        QVERIFY(previewOrder.contains("setScreen DP-3 " + wide.toUtf8()));
        QVERIFY(previewOrder.indexOf("clearScreens") > previewOrder.indexOf("setScreen DP-2"));
        QVERIFY(!previewOrder.contains("set\n"));
        QVERIFY(!QFileInfo::exists(paths.userBackgrounds + "/jade-horse/9x16/2-forest.png"));

        // Without a renderer a preview changes the background, and a launch
        // after a crash mid-preview puts it back.
        options.commands.shell = dir.filePath("no-renderer");
        {
            DesktopBridge crashed(paths, options);
            QSignalSpy plainPreview(&crashed, &DesktopBridge::previewFinished);
            crashed.preview(QVariantList{QVariantMap{{"name", "DP-3"}, {"path", wide}}, QVariantMap{{"name", "DP-2"}, {"path", wide}}});
            QVERIFY2(plainPreview.last().at(0).toBool(), qPrintable(plainPreview.last().at(1).toString()));
            QCOMPARE(QFileInfo(link).symLinkTarget(), wide);
            QFile marker(paths.data + "/preview.json");
            QVERIFY(marker.open(QIODevice::ReadOnly));
            const QByteArray saved = marker.readAll();
            marker.close();
            crashed.revert();
            QCOMPARE(QFileInfo(link).symLinkTarget(), harbor);
            // As if the process had died: the marker stays behind.
            write(paths.data + "/preview.json", saved);
            QVERIFY(QFile::remove(link));
            QVERIFY(QFile::link(wide, link));
        }
        DesktopBridge relaunched(paths, options);
        QVERIFY(relaunched.recover());
        QCOMPARE(QFileInfo(link).symLinkTarget(), harbor);
        QVERIFY(!relaunched.recover());
    }

private:
    // Delegates are visual children, not QObject children.
    static QQuickItem *findItem(QQuickItem *root, const QString &name)
    {
        if (root->objectName() == name)
            return root;
        for (QQuickItem *child : root->childItems())
            if (QQuickItem *found = findItem(child, name))
                return found;
        return nullptr;
    }

    static void write(const QString &path, const QByteArray &contents)
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
};

QTEST_MAIN(OmaEaselTests)
#include "oma_easel_tests.moc"
