// SPDX-License-Identifier: MIT
// burn-the-report [--demo] [--smoke] [--capture DIR --fps N --script FILE] [--bench] [STUDY] [REPORT]
#include <QCommandLineParser>
#include <QDir>
#include <QDirIterator>
#include <QFont>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QJsonObject>
#include <QGuiApplication>
#include <QLibraryInfo>
#include <QLocale>
#include <QQmlApplicationEngine>
#include <QQmlEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <QTranslator>
#include <QtQml/qqmlextensionplugin.h>
#include <cstdio>

#include "bench.h"
#include "capture.h"
#include "controller.h"
#include "networkguard.h"
#include "report/ingest.h"

Q_IMPORT_QML_PLUGIN(OpenUIPlugin)
Q_IMPORT_QML_PLUGIN(BurnTheReportPlugin)
Q_IMPORT_QML_PLUGIN(BurnTheReport_ViewerPlugin)

namespace {

/// --smoke: the demo end to end, without a person: open, redact, send, replay, guard, export.
void runSmoke(btr::AppController* app, int* exitCode) {
    auto fail = [exitCode](const QString& why) {
        std::fprintf(stderr, "smoke: FAIL: %s\n", qPrintable(why));
        *exitCode = 1;
        QCoreApplication::exit(1);
    };
    QObject::connect(app, &btr::AppController::settled, app, [app, exitCode, fail] {
        std::printf("smoke: %s\n", qPrintable(app->guardText()));
        if (app->verified() == 0) return fail(QStringLiteral("no verified cards"));
        // The chip says what the guard log says.
        QFile log(QDir(app->guardLogFolder()).filePath(QStringLiteral("guard.jsonl")));
        if (!log.open(QIODevice::ReadOnly)) return fail(QStringLiteral("no guard log"));
        const QList<QByteArray> lines = log.readAll().trimmed().split('\n');
        const QJsonObject last = QJsonDocument::fromJson(lines.last()).object();
        if (last.value(QStringLiteral("summary")).toString() != app->guardText() ||
            last.value(QStringLiteral("verified")).toInt() != app->verified() ||
            last.value(QStringLiteral("failed")).toInt() != app->failed() ||
            last.value(QStringLiteral("unmapped")).toInt() != app->unmapped())
            return fail(QStringLiteral("the chip and the guard log disagree"));
        // The export: written, footed, and without a single failed card.
        QTemporaryDir out;
        const QString written = app->exportSummary(out.filePath(QStringLiteral("smoke.pdf")));
        if (written.isEmpty()) return fail(QStringLiteral("the export failed: ") + app->error());
        const QString pdf = btr::ingest::readPdf(written).text.simplified();
        if (!pdf.contains(QStringLiteral("Not a new interpretation")))
            return fail(QStringLiteral("the export has no footer"));
        int excluded = 0;
        const QVariantMap verdicts = app->verdicts();
        for (auto it = verdicts.cbegin(); it != verdicts.cend(); ++it) {
            if (it.value().toMap().value(QStringLiteral("state")).toString() != QLatin1String("failed")) continue;
            const QVariantMap info = app->cardInfo(it.key());
            for (const QString& key : {QStringLiteral("title"), QStringLiteral("quote")}) {
                const QString t = info.value(key).toString().simplified();
                if (t.size() > 6 && pdf.contains(t, Qt::CaseInsensitive))
                    return fail(QStringLiteral("a failed card is in the export: ") + t);
            }
            ++excluded;
        }
        if (btr::LocalOnlyNetwork::refused() != 0) return fail(QStringLiteral("the UI tried to reach the network"));
        std::printf("smoke: chip matches the guard log; exported %lld bytes without the %d failed card(s); no network\n"
                    "smoke: OK\n",
                    QFileInfo(written).size(), excluded);
        std::fflush(stdout);
        *exitCode = 0;
        QCoreApplication::exit(0);
    });
    QObject::connect(app, &btr::AppController::errorChanged, app, [app, fail] {
        if (!app->error().isEmpty()) fail(app->error());
    });
    QTimer::singleShot(0, app, [app] {
        app->openDemo();
        app->confirmRedaction();
        app->send();
    });
    QTimer::singleShot(60000, app, [fail] { fail(QStringLiteral("timed out")); });
}

}  // namespace

int main(int argc, char* argv[]) {
    QCoreApplication::setOrganizationName(QStringLiteral("burn-the-report"));
    QCoreApplication::setApplicationName(QStringLiteral("burn-the-report"));
    QCoreApplication::setApplicationVersion(QStringLiteral(BTR_VERSION));
    // --capture drives animations from its own clock: the threaded render loop would install another.
    for (int i = 1; i < argc; ++i)
        if (qstrcmp(argv[i], "--capture") == 0) qputenv("QSG_RENDER_LOOP", "basic");
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Burn the Report"));

    QCommandLineParser cli;
    cli.setApplicationDescription(QStringLiteral(
        "Turns a radiology report into a live map of the study. Not for clinical decision-making."));
    cli.addHelpOption();
    cli.addVersionOption();
    const QCommandLineOption demo(QStringLiteral("demo"), QStringLiteral("The synthetic phantom and its fictional report, replayed: no key, no network."));
    const QCommandLineOption smoke(QStringLiteral("smoke"), QStringLiteral("Run the demo end to end and exit 0 if the guard and the export pass."));
    const QCommandLineOption capture(QStringLiteral("capture"), QStringLiteral("Write the window frame by frame to DIR (implies --demo)."), QStringLiteral("DIR"));
    const QCommandLineOption fps(QStringLiteral("fps"), QStringLiteral("Frames per second for --capture."), QStringLiteral("N"), QStringLiteral("60"));
    const QCommandLineOption script(QStringLiteral("script"), QStringLiteral("The --capture script (JSON)."), QStringLiteral("FILE"));
    const QCommandLineOption noFrames(QStringLiteral("no-frames"),
                                      QStringLiteral("With --capture: run the script but write only capture.json."));
    const QCommandLineOption bench(QStringLiteral("bench"), QStringLiteral("Scroll synthetic 512 and 1024 series and report frame times."));
    const QCommandLineOption benchJson(QStringLiteral("bench-json"), QStringLiteral("Write --bench results to FILE."), QStringLiteral("FILE"));
    const QCommandLineOption dataDir(QStringLiteral("data-dir"), QStringLiteral("Logs, recordings and settings here instead of app data."), QStringLiteral("DIR"));
    cli.addOptions({demo, smoke, capture, fps, script, noFrames, bench, benchJson, dataDir});
    cli.addPositionalArgument(QStringLiteral("study"), QStringLiteral("A study folder, DICOMDIR or zip."), QStringLiteral("[study]"));
    cli.addPositionalArgument(QStringLiteral("report"), QStringLiteral("The report: .txt, .pdf or a photo."), QStringLiteral("[report]"));
    cli.process(app);

    QTranslator qtTranslator, appTranslator;
    if (qtTranslator.load(QLocale(), QStringLiteral("qtbase"), QStringLiteral("_"), QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        QCoreApplication::installTranslator(&qtTranslator);
    if (appTranslator.load(QLocale(), QStringLiteral("burn-the-report"), QStringLiteral("_"), QStringLiteral(":/i18n")))
        QCoreApplication::installTranslator(&appTranslator);

    for (QDirIterator it(QStringLiteral(":/btr/fonts"), {QStringLiteral("*.ttf")}); it.hasNext();)
        QFontDatabase::addApplicationFont(it.next());
    QFont font(QStringLiteral("IBM Plex Sans"));
    font.setPixelSize(13);
    font.setHintingPreference(QFont::PreferNoHinting);
    QGuiApplication::setFont(font);
    QQuickStyle::setStyle(QStringLiteral("Fusion"));
    QQmlApplicationEngine engine;
    // The interface never needs the network: only the LLM client talks to the configured endpoint.
    btr::LocalOnlyNetworkFactory network;
    engine.setNetworkAccessManagerFactory(&network);

    if (cli.isSet(bench)) {
        btr::BenchOptions o;
        o.jsonOut = cli.value(benchJson);
        return btr::runBench(engine, o);
    }

    btr::AppController::Options options;
    options.demo = cli.isSet(demo) || cli.isSet(smoke) || cli.isSet(capture);
    options.keychain = !options.demo;
    if (cli.isSet(dataDir)) {
        options.dataDir = cli.value(dataDir);
        options.settingsPath = QDir(options.dataDir).filePath(QStringLiteral("settings.ini"));
    }
    QTemporaryDir scratch;  // --smoke and --capture leave nothing behind in app data
    if ((cli.isSet(smoke) || cli.isSet(capture)) && options.dataDir.isEmpty()) {
        options.dataDir = scratch.path();
        options.settingsPath = scratch.filePath(QStringLiteral("settings.ini"));
    }
    btr::AppController controller(engine, options);

    engine.loadFromModule("BurnTheReport", "Main");
    if (engine.rootObjects().isEmpty()) return 1;
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());

    if (cli.isSet(capture)) {
        if (!cli.isSet(script)) {
            std::fprintf(stderr, "--capture needs --script FILE\n");
            return 2;
        }
        btr::CaptureOptions c;
        c.dir = cli.value(capture);
        c.script = cli.value(script);
        c.fps = cli.value(fps).toInt();
        c.writeFrames = !cli.isSet(noFrames);
        if (c.fps <= 0 || c.fps > 240) {
            std::fprintf(stderr, "--fps must be between 1 and 240\n");
            return 2;
        }
        return btr::runCapture(window, &controller, c);
    }
    if (cli.isSet(smoke)) {
        int code = 1;
        runSmoke(&controller, &code);
        app.exec();
        return code;
    }
    if (options.demo) {
        QTimer::singleShot(0, &controller, [&controller] { controller.openDemo(); });
    } else {
        const QStringList args = cli.positionalArguments();
        if (!args.isEmpty()) controller.openStudy(args.at(0));
        if (args.size() > 1) controller.openReport(args.at(1));
    }
    return app.exec();
}
