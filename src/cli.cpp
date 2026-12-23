#include "cli.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDateTime>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>
#include <memory>
#include <vector>

#include "backends.h"
#include "codexgenerator.h"
#include "desktopbridge.h"
#include "settings.h"
#include "library.h"
#include "ownership.h"
#include "promptbuilder.h"
#include "screens.h"
#include "themelibrary.h"

namespace {
const QStringList commands{"themes", "theme", "screens", "backends", "generate", "prompt", "import", "keep", "remove", "library", "apply", "help"};

QTextStream &out() {
    static QTextStream stream(stdout);
    return stream;
}

int failure(const QString &message) {
    QTextStream(stderr) << "oma-easel: " << message << Qt::endl;
    return 1;
}

void printJson(const QJsonValue &value) {
    const QJsonDocument document = value.isArray() ? QJsonDocument(value.toArray()) : QJsonDocument(value.toObject());
    out() << document.toJson(QJsonDocument::Indented) << Qt::flush;
}

// Parses a subcommand's own options; "oma-easel generate --help" shows them.
bool parse(QCommandLineParser &parser, const QStringList &arguments, QString *error) {
    parser.setSingleDashWordOptionMode(QCommandLineParser::ParseAsLongOptions);
    parser.addOption({"json", "Print JSON."});
    parser.addHelpOption();
    if (!parser.parse(arguments)) {
        *error = parser.errorText();
        return false;
    }
    return true;
}

// Every shape a background is made for: the connected monitors' and the
// saved screens'.
QList<Target> allShapes(const Paths &paths) {
    return Screens::shapes(Screens::query(), Settings(paths.settings).savedScreens());
}

std::optional<ThemeInfo> loadTheme(const ThemeLibrary &library, const QString &requested, QString *error) {
    const QString slug = requested.isEmpty() ? library.currentSlug() : requested;
    if (slug.isEmpty()) {
        *error = "No theme given and no current Omarchy theme found.";
        return std::nullopt;
    }
    auto theme = library.load(slug);
    if (!theme)
        *error = QString("No installed theme called \"%1\". Run `oma-easel themes` to list them.").arg(slug);
    return theme;
}

// A reference is a file path, a background file name from the theme (with or
// without its extension), or the background's 1-based position in
// `oma-easel theme`.
QString resolveReference(const QString &reference, const ThemeInfo &theme) {
    if (QFileInfo(reference).isFile())
        return QFileInfo(reference).absoluteFilePath();
    bool isNumber = false;
    const int index = reference.toInt(&isNumber);
    if (isNumber && index >= 1 && index <= theme.backgrounds.size())
        return theme.backgrounds.at(index - 1);
    for (const QString &background : theme.backgrounds)
        if (QFileInfo(background).fileName() == reference)
            return background;
    QString byStem;
    for (const QString &background : theme.backgrounds)
        if (QFileInfo(background).completeBaseName() == reference) {
            if (!byStem.isEmpty())
                return {};   // 1-fjord.png and 1-fjord.webp: ask for the full name
            byStem = background;
        }
    return byStem;
}

// The scene, references, and finished prompt shared by `generate` and
// `prompt`, so the manual prompt is exactly what a backend would send.
struct Brief {
    ThemeInfo theme;
    QString scene;
    QStringList references;
    Target target;
    QString prompt;
    QString companionOf;   // the background recomposed, for a companion
};

std::optional<Brief> readBrief(const QCommandLineParser &parser, const Paths &paths, QString *error) {
    QString scene = parser.value("prompt").trimmed();
    const bool companion = parser.isSet("companion-of");
    if (scene.isEmpty() && !companion) {
        *error = "Describe the scene with --prompt \"...\".";
        return std::nullopt;
    }
    if (companion && !parser.isSet("shape")) {
        *error = "Give the screen shape to compose the companion for with --shape, as `oma-easel screens` lists them.";
        return std::nullopt;
    }
    const auto info = loadTheme(ThemeLibrary(paths), parser.positionalArguments().value(0), error);
    if (!info)
        return std::nullopt;
    const QList<Target> shapes = allShapes(paths);
    Brief brief{*info, scene, {}, shapes.first(), {}, {}};
    // --shape picks one of the user's other screen shapes ("9x16").
    if (parser.isSet("shape")) {
        bool found = false;
        for (const Target &shape : shapes)
            if (shape.key() == parser.value("shape")) {
                brief.target = shape;
                found = true;
            }
        if (!found) {
            QStringList keys;
            for (const Target &shape : shapes)
                keys << shape.key();
            *error = QString("No screen has the shape \"%1\". Your shapes: %2.").arg(parser.value("shape"), keys.join(", "));
            return std::nullopt;
        }
    }
    // A companion paints this background's scene again, so it is the first
    // reference, as in the window. A background Oma Easel made remembers its
    // scene; any other is described by the image itself.
    if (companion) {
        brief.companionOf = resolveReference(parser.value("companion-of"), *info);
        if (brief.companionOf.isEmpty() || !info->backgrounds.contains(brief.companionOf)) {
            *error = QString("No %1 background matches \"%2\".").arg(info->name, parser.value("companion-of"));
            return std::nullopt;
        }
        brief.references << brief.companionOf;
        if (brief.scene.isEmpty()) {
            const QString master = Library(paths).addedBackgrounds(info->slug).value(brief.companionOf);
            QFile sidecar(QFileInfo(master).absolutePath() + "/" + QFileInfo(master).completeBaseName() + ".json");
            if (!master.isEmpty() && sidecar.open(QIODevice::ReadOnly))
                brief.scene = QJsonDocument::fromJson(sidecar.readAll()).object().value("scene").toString().trimmed();
            if (brief.scene.isEmpty())
                brief.scene = "the scene in the attached image";
        }
    }
    for (const QString &reference : parser.values("ref")) {
        const QString resolved = resolveReference(reference, *info);
        if (resolved.isEmpty()) {
            *error = QString("No file or %1 background matches \"%2\".").arg(info->name, reference);
            return std::nullopt;
        }
        brief.references << resolved;
    }
    brief.prompt = PromptBuilder::build(brief.scene, info->colors, brief.references.size(), brief.target, {}, companion);
    return brief;
}

void addBriefOptions(QCommandLineParser &parser) {
    parser.addPositionalArgument("theme", "Theme slug or name; the current theme when left out.");
    parser.addOption({"prompt", "The scene to paint.", "text"});
    parser.addOption({"ref", "Style reference: a file, a background name, or its number in `oma-easel theme`. "
                             "Repeatable.", "reference"});
    parser.addOption({"shape", "Compose for one of your screen shapes, as `oma-easel screens` lists them (\"9x16\"); "
                               "the main shape when left out.", "shape"});
    parser.addOption({"companion-of", "Paint this background's scene again for --shape: a file name or number from "
                                      "`oma-easel theme`. --prompt is optional then.", "background"});
}

int themes(const QStringList &arguments, const Paths &paths) {
    QCommandLineParser parser;
    QString error;
    if (!parse(parser, arguments, &error))
        return failure(error);
    const ThemeLibrary library(paths);
    const QString current = library.currentSlug();
    QJsonArray list;
    for (const QString &slug : library.slugs()) {
        list.append(QJsonObject{{"slug", slug}, {"name", ThemeLibrary::displayName(slug)}, {"current", slug == current}});
        if (!parser.isSet("json"))
            out() << (slug == current ? "* " : "  ") << ThemeLibrary::displayName(slug) << "  (" << slug << ")\n";
    }
    if (parser.isSet("json"))
        printJson(list);
    out() << Qt::flush;
    return 0;
}

int theme(const QStringList &arguments, const Paths &paths) {
    QCommandLineParser parser;
    parser.addPositionalArgument("theme", "Theme slug or name; the current theme when left out.");
    QString error;
    if (!parse(parser, arguments, &error))
        return failure(error);
    const auto info = loadTheme(ThemeLibrary(paths), parser.positionalArguments().value(0), &error);
    if (!info)
        return failure(error);
    if (parser.isSet("json")) {
        printJson(info->toJson());
        return 0;
    }
    out() << info->name << " (" << info->slug << ")\n\nColors:\n";
    for (auto it = info->colors.begin(); it != info->colors.end(); ++it)
        out() << "  " << it.key() << " " << it.value() << "\n";
    const auto added = Library(paths).addedBackgrounds(info->slug);
    out() << "\nBackgrounds (* added by Oma Easel):\n";
    for (int i = 0; i < info->backgrounds.size(); ++i)
        out() << (added.contains(info->backgrounds.at(i)) ? "* " : "  ") << i + 1 << ". " << info->backgrounds.at(i) << "\n";
    out() << "\nNew backgrounds go in " << info->userBackgroundDirectory << "\n" << Qt::flush;
    return 0;
}

// `screens` lists; `screens add NAME WIDTHxHEIGHT` and `screens remove NAME`
// keep screens this computer can't see, so backgrounds get versions for them.
int screens(const QStringList &arguments, const Paths &paths) {
    QCommandLineParser parser;
    parser.addPositionalArgument("action", "add or remove a saved screen; left out, list screens and shapes.");
    parser.addPositionalArgument("name", "The saved screen's name, such as \"phone\" or \"desk-portrait\".");
    parser.addPositionalArgument("size", "For add: its size in pixels as it shows them, \"1440x2560\" for a portrait "
                                         "monitor.");
    QString error;
    if (!parse(parser, arguments, &error))
        return failure(error);
    Settings settings(paths.settings);
    const QStringList positional = parser.positionalArguments();
    const QString action = positional.value(0);
    if (action == "add") {
        const QString name = positional.value(1).trimmed();
        const auto size = Screens::parseSize(positional.value(2));
        if (name.isEmpty() || !size || positional.size() != 3)
            return failure("Usage: oma-easel screens add NAME WIDTHxHEIGHT, as the screen shows it (\"1440x2560\").");
        settings.saveScreen(name, size->width(), size->height());
    } else if (action == "remove") {
        if (positional.size() != 2 || !settings.forgetScreen(positional.value(1)))
            return failure(QString("No saved screen called \"%1\".").arg(positional.value(1)));
    } else if (!action.isEmpty()) {
        return failure("Unknown screens action \"" + action + "\": use add or remove.");
    }

    const QList<Monitor> monitors = Screens::query();
    const QList<Monitor> saved = settings.savedScreens();
    const QList<Target> shapes = Screens::shapes(monitors, saved);
    QJsonArray list, savedList;
    for (const Monitor &monitor : monitors)
        list.append(QJsonObject{{"name", monitor.name}, {"width", monitor.width}, {"height", monitor.height}});
    for (const Monitor &screen : saved)
        savedList.append(QJsonObject{{"name", screen.name}, {"width", screen.width}, {"height", screen.height}});
    if (parser.isSet("json")) {
        QJsonArray shapeList;
        for (const Target &shape : shapes)
            shapeList.append(shape.toJson());
        printJson(QJsonObject{{"monitors", list}, {"saved", savedList}, {"shapes", shapeList}});
        return 0;
    }
    for (const Monitor &monitor : monitors)
        out() << monitor.name << "  " << monitor.width << "x" << monitor.height << "\n";
    for (const Monitor &screen : saved)
        out() << screen.name << "  " << screen.width << "x" << screen.height << "  (saved)\n";
    for (int i = 0; i < shapes.size(); ++i)
        out() << (i == 0 ? "Main shape " : "Also      ") << shapes.at(i).key() << "  exports at " << shapes.at(i).width
              << "x" << shapes.at(i).height << " for " << shapes.at(i).monitors.join(", ") << "\n";
    out() << Qt::flush;
    return 0;
}

int generate(const QStringList &arguments, const Paths &paths) {
    QCommandLineParser parser;
    addBriefOptions(parser);
    parser.addOption({{"n", "count"}, "How many candidates, 1 to 6 (default 3).", "count", "3"});
    parser.addOption({"codex", "The codex binary to run.", "path", "codex"});
    parser.addOption({"backend", "codex, openai, or gemini; the one chosen in the window when left out.", "name"});
    QString error;
    if (!parse(parser, arguments, &error))
        return failure(error);
    bool validCount = false;
    const int count = parser.value("count").toInt(&validCount);
    if (!validCount || count < 1 || count > 6)
        return failure("--count must be between 1 and 6.");
    const auto brief = readBrief(parser, paths, &error);
    if (!brief)
        return failure(error);
    const auto *info = &brief->theme;
    const QStringList &references = brief->references;
    const Target &target = brief->target;
    const QString &prompt = brief->prompt;
    const QString &scene = brief->scene;

    // The backend: as asked, else the one saved from the window, else the
    // first that is ready. Without any, point at the manual path.
    const Settings settings(paths.settings);
    const QList<BackendStatus> statuses = Backends::all(parser.value("codex"));
    QString backend = parser.value("backend");
    if (backend.isEmpty()) {
        backend = Backends::preferred(statuses);
        for (const BackendStatus &status : statuses)
            if (status.name == settings.backend() && status.available)
                backend = status.name;
    }
    for (const BackendStatus &status : statuses)
        if (status.name == backend && !status.available)
            return failure(status.detail);
    if (backend == "manual")
        return failure("No image generator is set up. Use `oma-easel prompt` to get a prompt for another image platform, "
                       "then `oma-easel import` the result.");

    QJsonObject batchInfo{{"scene", scene},
                                {"prompt", prompt},
                                {"references", QJsonArray::fromStringList(references)},
                                {"backend", backend},
                                {"model", backend == "openai" ? settings.openaiModel() : backend == "gemini" ? settings.geminiModel() : QString()},
                                {"theme", info->slug},
                                {"target", target.toJson()},
                                {"createdAt", QDateTime::currentDateTime().toString(Qt::ISODate)}};
    if (!brief->companionOf.isEmpty())
        batchInfo.insert("companionOf", brief->companionOf);
    const Library library(paths);
    const QString batch = library.createBatch(info->slug, batchInfo, &error);
    if (batch.isEmpty())
        return failure(error);

    // All candidates run at once; each reports back on its own, and the
    // command returns once every one has finished or failed.
    QTextStream progress(stderr);
    progress << "Generating " << count << " candidate(s) for " << info->name << " with " << Backends::label(backend) << "..." << Qt::endl;
    std::vector<std::unique_ptr<Generator>> jobs;
    QJsonArray candidates, failures;
    int remaining = count;
    QEventLoop loop;
    for (int i = 0; i < count; ++i) {
        std::unique_ptr<Generator> job(Backends::create(backend, settings, target, parser.value("codex"), paths.codexImages, nullptr, &error));
        if (!job)
            return failure(error);
        const QString output = Library::candidatePath(batch, i);
        QObject::connect(job.get(), &Generator::finished, &loop, [&, i](const QString &path) {
            Ownership(paths.data).claim(path);
            candidates.append(QJsonObject{{"index", i + 1}, {"path", path}});
            progress << "  candidate " << i + 1 << ": " << path << Qt::endl;
            if (--remaining == 0)
                loop.quit();
        });
        QObject::connect(job.get(), &Generator::failed, &loop, [&, i](const QString &message) {
            failures.append(QJsonObject{{"index", i + 1}, {"error", message}});
            progress << "  candidate " << i + 1 << " failed: " << message << Qt::endl;
            if (--remaining == 0)
                loop.quit();
        });
        job->start({prompt, references, output});
        jobs.push_back(std::move(job));
    }
    loop.exec();

    if (parser.isSet("json"))
        printJson(QJsonObject{{"theme", info->slug}, {"batch", batch}, {"prompt", prompt},
                              {"candidates", candidates}, {"failures", failures}});
    else
        for (const QJsonValue &candidate : candidates)
            out() << candidate.toObject().value("path").toString() << "\n";
    out() << Qt::flush;
    return candidates.isEmpty() ? failure("No candidates were generated.") : 0;
}

int backends(const QStringList &arguments) {
    QCommandLineParser parser;
    QString error;
    if (!parse(parser, arguments, &error))
        return failure(error);
    const QList<BackendStatus> statuses = Backends::all();
    const QString preferred = Backends::preferred(statuses);
    if (parser.isSet("json")) {
        QJsonArray list;
        for (const BackendStatus &status : statuses)
            list.append(status.toJson());
        printJson(QJsonObject{{"preferred", preferred}, {"backends", list}});
        return 0;
    }
    for (const BackendStatus &status : statuses)
        out() << (status.name == preferred ? "* " : "  ") << status.name << (status.available ? "  ready: " : "  unavailable: ")
              << status.detail << "\n";
    out() << Qt::flush;
    return 0;
}

// The manual backend: everything needed to make the image somewhere else.
int prompt(const QStringList &arguments, const Paths &paths) {
    QCommandLineParser parser;
    addBriefOptions(parser);
    QString error;
    if (!parse(parser, arguments, &error))
        return failure(error);
    const auto brief = readBrief(parser, paths, &error);
    if (!brief)
        return failure(error);
    const QString steps = Backends::manualSteps(brief->theme.slug, brief->references.size(), brief->target.portrait());
    if (parser.isSet("json")) {
        printJson(QJsonObject{{"theme", brief->theme.slug},
                              {"scene", brief->scene},
                              {"prompt", brief->prompt},
                              {"references", QJsonArray::fromStringList(brief->references)},
                              {"target", brief->target.toJson()},
                              {"steps", steps}});
        return 0;
    }
    out() << brief->prompt << "\n\n";
    if (!brief->references.isEmpty()) {
        out() << "References to attach:\n";
        for (const QString &reference : brief->references)
            out() << "  " << reference << "\n";
        out() << "\n";
    }
    out() << steps << Qt::flush;
    return 0;
}

int import(const QStringList &arguments, const Paths &paths) {
    QCommandLineParser parser;
    parser.addPositionalArgument("files", "Images made elsewhere.", "<file>...");
    parser.addOption({"theme", "Theme the images are for; the current theme when left out.", "theme"});
    parser.addOption({"prompt", "The scene, used to name the background when kept.", "text"});
    // Not --platform: Qt claims that option for itself before Oma Easel sees it.
    parser.addOption({"source", "Where the images were made (ChatGPT, Gemini, ...), recorded with them.", "name"});
    QString error;
    if (!parse(parser, arguments, &error))
        return failure(error);
    const QStringList files = parser.positionalArguments();
    if (files.isEmpty())
        return failure("Give the image file(s) to import.");
    const auto info = loadTheme(ThemeLibrary(paths), parser.value("theme"), &error);
    if (!info)
        return failure(error);

    QJsonArray sources;
    for (const QString &file : files)
        sources.append(QFileInfo(file).absoluteFilePath());
    const QJsonObject batchInfo{{"scene", parser.value("prompt")},
                                {"backend", "manual"},
                                {"source", parser.value("source")},
                                {"importedFrom", sources},
                                {"theme", info->slug},
                                {"createdAt", QDateTime::currentDateTime().toString(Qt::ISODate)}};
    const QString batch = Library(paths).createBatch(info->slug, batchInfo, &error);
    if (batch.isEmpty())
        return failure(error);
    const QStringList candidates = Library::importInto(batch, files, &error);
    if (candidates.isEmpty())
        return failure(error);
    Ownership(paths.data).claim(candidates);
    if (parser.isSet("json"))
        printJson(QJsonObject{{"theme", info->slug}, {"batch", batch}, {"candidates", QJsonArray::fromStringList(candidates)}});
    else
        for (const QString &candidate : candidates)
            out() << candidate << "\n";
    out() << Qt::flush;
    return 0;
}

int keep(const QStringList &arguments, const Paths &paths) {
    QCommandLineParser parser;
    parser.addPositionalArgument("candidate", "A candidate PNG printed by `oma-easel generate`.");
    parser.addOption({"name", "Words for the file name; the scene when left out.", "name"});
    parser.addOption({"version-of", "Save it as this background's version for the candidate's screen shape, "
                                    "in a folder named for the shape.", "background"});
    QString error;
    if (!parse(parser, arguments, &error))
        return failure(error);
    const QString candidate = parser.positionalArguments().value(0);
    if (candidate.isEmpty())
        return failure("Give the candidate to keep.");

    const QString themeSlug = Library::readBatch(QFileInfo(candidate).absolutePath()).value("theme").toString();
    if (themeSlug.isEmpty())
        return failure(candidate + " is not part of an Oma Easel batch.");
    const auto info = loadTheme(ThemeLibrary(paths), themeSlug, &error);
    if (!info)
        return failure(error);

    const QList<Target> shapes = allShapes(paths);
    const Target target = Library::targetFor(candidate, shapes.first());
    QString versionOf;
    if (parser.isSet("version-of")) {
        versionOf = resolveReference(parser.value("version-of"), *info);
        if (versionOf.isEmpty())
            return failure(QString("No %1 background matches \"%2\".").arg(info->name, parser.value("version-of")));
    } else if (target.key() != shapes.first().key()) {
        // A companion made with --companion-of pairs with its background.
        const QString source = Library::readBatch(QFileInfo(candidate).absolutePath()).value("companionOf").toString();
        if (info->backgrounds.contains(source))
            versionOf = source;
    }
    const auto kept = Library(paths).keep(candidate, *info, target, parser.value("name"), &error, ExportOptions(), versionOf);
    if (!kept)
        return failure(error);
    if (parser.isSet("json"))
        printJson(kept->toJson());
    else
        out() << "Kept " << kept->exported << "\nMaster " << kept->master << "\n" << Qt::flush;
    return 0;
}
}

// No arguments, or "open", means the window; everything else is a command.
namespace {
int remove(const QStringList &arguments, const Paths &paths) {
    QCommandLineParser parser;
    parser.addPositionalArgument("background", "A background Oma Easel added: its path, file name, or number in `oma-easel theme`.");
    parser.addOption({"theme", "The theme it belongs to; the current theme when left out.", "theme"});
    QString error;
    if (!parse(parser, arguments, &error))
        return failure(error);
    const QString background = parser.positionalArguments().value(0);
    if (background.isEmpty())
        return failure("Give the background to remove.");
    const auto info = loadTheme(ThemeLibrary(paths), parser.value("theme"), &error);
    if (!info)
        return failure(error);
    const QString path = resolveReference(background, *info);
    if (path.isEmpty())
        return failure(QString("No %1 background matches \"%2\".").arg(info->name, background));
    if (!Library(paths).remove(path, info->slug, &error))
        return failure(error);
    if (parser.isSet("json"))
        printJson(QJsonObject{{"removed", path}, {"theme", info->slug}});
    else
        out() << "Moved " << path << " and its master to the trash.\n" << Qt::flush;
    return 0;
}

// What the bar widget's panel shows.
int library(const QStringList &arguments, const Paths &paths) {
    QCommandLineParser parser;
    parser.addPositionalArgument("theme", "Theme slug or name; the current theme when left out.");
    QString error;
    if (!parse(parser, arguments, &error))
        return failure(error);
    const auto info = loadTheme(ThemeLibrary(paths), parser.positionalArguments().value(0), &error);
    if (!info)
        return failure(error);
    const QVariantMap data = DesktopBridge(paths).panel(info->slug);
    if (parser.isSet("json")) {
        printJson(QJsonObject::fromVariantMap(data));
        return 0;
    }
    auto mark = [](const QVariantMap &entry) { return entry.value("shown").toBool() ? "* " : "  "; };
    out() << info->name << " (* on the desktop now):\n";
    int number = 0;
    for (const QVariant &value : data.value("images").toList()) {
        const QVariantMap image = value.toMap();
        out() << mark(image) << ++number << ". " << image.value("name").toString() << "  " << image.value("path").toString() << "\n";
    }
    out() << "\nSaved sets:\n";
    for (const QVariant &value : data.value("sets").toList()) {
        const QVariantMap set = value.toMap();
        out() << mark(set) << set.value("name").toString() << "  (" << set.value("theme").toString() << ")\n";
    }
    out() << Qt::flush;
    return 0;
}

int apply(const QStringList &arguments, const Paths &paths) {
    QCommandLineParser parser;
    parser.addPositionalArgument("background", "One of the theme's backgrounds: its path, file name, or number in `oma-easel theme`.");
    parser.addOption({"set", "Apply this saved set instead of a background.", "name"});
    parser.addOption({"theme", "The theme it belongs to, switched to when it isn't the current one; the current theme "
                               "when left out.", "theme"});
    QString error;
    if (!parse(parser, arguments, &error))
        return failure(error);
    const QString background = parser.positionalArguments().value(0);
    if (background.isEmpty() == !parser.isSet("set"))
        return failure("Give either a background or --set NAME.");
    const auto info = loadTheme(ThemeLibrary(paths), parser.value("theme"), &error);
    if (!info)
        return failure(error);
    QString path;
    if (!background.isEmpty()) {
        path = resolveReference(background, *info);
        if (path.isEmpty())
            return failure(QString("No %1 background matches \"%2\".").arg(info->name, background));
    }

    DesktopBridge desktop(paths);
    QEventLoop loop;
    bool finished = false, ok = false;
    QString message;
    QObject::connect(&desktop, &DesktopBridge::applyFinished, &loop, [&](bool success, const QString &text) {
        finished = true;
        ok = success;
        message = text;
        loop.quit();
    });
    if (path.isEmpty())
        desktop.applySet(info->slug, parser.value("set"));
    else
        desktop.applyBackground(path, info->slug);
    if (!finished)
        loop.exec();
    if (!ok)
        return failure(message);
    if (parser.isSet("json"))
        printJson(QJsonObject{{"theme", info->slug}, {"message", message}});
    else
        out() << message << "\n" << Qt::flush;
    return 0;
}
}

bool Cli::handles(const QStringList &arguments) {
    return arguments.size() >= 2 && arguments.at(1) != "open";
}

QString Cli::usage() {
    return "Usage: oma-easel [open [theme]] | oma-easel <command> [options]\n\n"
           "  open [theme]           Open the window (the default)\n"
           "  themes                 List installed Omarchy themes\n"
           "  theme [theme]          Show a theme's colors and backgrounds\n"
           "  screens                Show monitors, saved screens, and the shapes backgrounds are made for\n"
           "  screens add NAME WxH   Save a screen this computer can't see, so backgrounds get its shape\n"
           "  screens remove NAME    Forget a saved screen\n"
           "  backends               Show which ways of making images are available\n"
           "  generate [theme] --prompt \"...\" [--ref ...] [-n 3]\n"
           "                         Generate candidate backgrounds\n"
           "  generate [theme] --companion-of <background> --shape 9x16\n"
           "                         Paint a background's scene again for another screen shape\n"
           "  prompt [theme] --prompt \"...\" [--ref ...]\n"
           "                         Print a prompt to paste into another image platform\n"
           "  import <file>... [--theme ...] [--prompt \"...\"]\n"
           "                         Add images made elsewhere as candidates\n"
           "  keep <candidate> [--name \"...\"] [--version-of <background>]\n"
           "                         Keep a candidate as a background for its theme\n"
           "  library [theme]        List a theme's backgrounds and the saved sets, as the bar panel shows them\n"
           "  apply <background> [--theme ...]\n"
           "                         Make one of a theme's backgrounds the desktop background\n"
           "  apply --set <name> [--theme ...]\n"
           "                         Apply a saved set to the connected displays\n"
           "  remove <background> [--theme ...]\n"
           "                         Move a background Oma Easel added to the trash\n\n"
           "Every command takes --json. Run `oma-easel <command> --help` for its options.\n";
}

int Cli::run(const QStringList &arguments, const Paths &paths) {
    const QString command = arguments.value(1);
    // QCommandLineParser expects the program name first, so each subcommand
    // sees "oma-easel <its options>".
    QStringList rest = arguments.mid(2);
    rest.prepend(arguments.value(0));
    if (command == "themes")
        return themes(rest, paths);
    if (command == "theme")
        return theme(rest, paths);
    if (command == "screens")
        return screens(rest, paths);
    if (command == "backends")
        return backends(rest);
    if (command == "generate")
        return generate(rest, paths);
    if (command == "prompt")
        return prompt(rest, paths);
    if (command == "import")
        return import(rest, paths);
    if (command == "keep")
        return keep(rest, paths);
    if (command == "library")
        return library(rest, paths);
    if (command == "apply")
        return apply(rest, paths);
    if (command == "remove")
        return remove(rest, paths);
    if (command == "--version" || command == "-v") {
        out() << QCoreApplication::applicationName() << " " << QCoreApplication::applicationVersion() << "\n"
              << Qt::flush;
        return 0;
    }
    out() << usage() << Qt::flush;
    return command.isEmpty() || command == "help" || command == "--help" || command == "-h" ? 0 : 1;
}
