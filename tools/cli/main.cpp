// SPDX-License-Identifier: MIT
// btr-cli: the app's model pipeline without the UI.
//
//   btr-cli prompt                         the system prompt
//   btr-cli series  STUDY                  the study's series, one line each (no patient fields)
//   btr-cli sentences [REPORT]             the report's sentence ids, sections and what is sent
//   btr-cli payload [REPORT] [--study DIR] the request body, exactly as sent
//   btr-cli stream  [REPORT] [--study DIR] --record DIR
//                                          one live request; the reply streams to stdout
//   btr-cli check   STREAM [REPORT] [--study DIR] [--json] [--after FIRST] [--audience patient]
//                                          the guard's verdict on a recorded reply; with --after, on a
//                                          follow-up merged into the workspace FIRST built
//   btr-cli followup FIRST QUESTION [--audience A] --record DIR
//                                          one live follow-up, asked of the workspace FIRST built,
//                                          exactly as the app asks it
//   btr-cli correct FIRST [REPORT] --record DIR
//                                          the one correction the app sends when FIRST has errors in
//                                          the model's own output (fails when there are none)
//
// check --json adds, for evaluation: every card's fields, the merged program, the correction the
// app would send, and the times of the first chunk, the first complete card and the last chunk,
// found by replaying the recording through the same incremental check the app runs.
// Without REPORT and --study, the bundled demo (the phantom and its fictional report) is used.
// The endpoint comes from OPENUI_BASE_URL, OPENUI_MODEL and OPENUI_API_KEY (or OPENUI_API_KEY_FILE,
// a file holding the key).
#include <QtQml/qqmlextensionplugin.h>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QQmlEngine>
#include <QTextStream>
#include <algorithm>
#include <cstdio>

#include "lang/languagepack.h"
#include "llm/client.h"
#include "llm/payload.h"
#include "llm/recording.h"
#include "openui/library.h"
#include "openui/qt/library.h"
#include "openui/session.h"
#include "study/study.h"

Q_IMPORT_QML_PLUGIN(OpenUIPlugin)

namespace {

void out(const QString& s) {
    std::fputs(s.toUtf8().constData(), stdout);
    std::fflush(stdout);
}
int fail(const QString& s) {
    std::fprintf(stderr, "btr-cli: %s\n", qPrintable(s));
    return 1;
}

}  // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", qgetenv("QT_QPA_PLATFORM").isEmpty() ? "offscreen" : qgetenv("QT_QPA_PLATFORM"));
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("burn-the-report"));
    app.setApplicationName(QStringLiteral("burn-the-report"));
    QCommandLineParser p;
    p.setApplicationDescription(QStringLiteral("Burn the Report's model pipeline, without the UI."));
    p.addHelpOption();
    p.addPositionalArgument(QStringLiteral("command"), QStringLiteral("prompt | payload | stream | check"));
    const QCommandLineOption studyOpt(QStringLiteral("study"), QStringLiteral("Study folder, disc or zip"),
                                      QStringLiteral("dir"));
    const QCommandLineOption recordOpt(QStringLiteral("record"), QStringLiteral("Where stream saves the .jsonl"),
                                       QStringLiteral("dir"));
    const QCommandLineOption jsonOpt(QStringLiteral("json"), QStringLiteral("check: print JSON"));
    const QCommandLineOption afterOpt(QStringLiteral("after"), QStringLiteral("check: the first reply this follow-up builds on"),
                                      QStringLiteral("stream"));
    const QCommandLineOption audienceOpt(QStringLiteral("audience"), QStringLiteral("clinician or patient"),
                                         QStringLiteral("audience"), QStringLiteral("clinician"));
    p.addOptions({studyOpt, recordOpt, jsonOpt, afterOpt, audienceOpt});
    p.process(app);
    const QStringList args = p.positionalArguments();
    if (args.isEmpty()) p.showHelp(2);
    const QString command = args.first();

    QQmlEngine engine;
    OpenUILibrary* library = btr::makeLibrary(engine, &app, QStringLiteral("qrc:/qt/qml/BurnTheReport/delegates/"));
    if (command == QLatin1String("prompt")) {
        out(btr::systemPrompt(*library) + QLatin1Char('\n'));
        return 0;
    }
    if (command == QLatin1String("series")) {
        // What the viewer shows for a study, one line a series: no patient fields, no pixels.
        if (args.size() < 2) return fail(QStringLiteral("series needs a study folder, disc or zip"));
        const btr::Study study = btr::loadStudy(args.at(1));
        for (const btr::Series& s : study.series)
            out(QStringLiteral("Se %1  %2  %3  %4  %5 mm  images %6-%7 (%8)\n")
                    .arg(s.number)
                    .arg(s.description.isEmpty() ? QStringLiteral("(no description)") : s.description, s.modality,
                         s.kernel.isEmpty() ? QStringLiteral("-") : s.kernel)
                    .arg(s.sliceThickness, 0, 'g', 3)
                    .arg(s.firstNumber())
                    .arg(s.lastNumber())
                    .arg(s.images.size()));
        for (const btr::Skipped& k : study.skipped) std::fprintf(stderr, "skipped %s: %s\n", qPrintable(k.path), qPrintable(k.reason));
        return study.series.isEmpty() ? 1 : 0;
    }

    // The report and the study.
    const int reportArg = command == QLatin1String("check") || command == QLatin1String("correct") ? 2
                         : command == QLatin1String("followup")                                     ? 3
                                                                                                    : 1;
    QString reportText, studyDir;
    if (args.size() > reportArg) {
        QFile f(args.at(reportArg));
        if (!f.open(QIODevice::ReadOnly)) return fail(f.errorString() + QStringLiteral(": ") + args.at(reportArg));
        reportText = QString::fromUtf8(f.readAll());
        studyDir = p.value(studyOpt);
    } else {
        QString error;
        const btr::Demo demo = btr::prepareDemo(&error);
        if (demo.studyDir.isEmpty()) return fail(error);
        reportText = demo.reportText;
        studyDir = p.isSet(studyOpt) ? p.value(studyOpt) : demo.studyDir;
    }
    const btr::LanguagePack& pack = btr::PackRegistry::english();
    if (command == QLatin1String("sentences")) {
        // The ids cards cite, with each sentence's section and whether it is sent.
        const btr::Report r = btr::Report::parse(reportText, pack);
        for (int i = 0; i < r.sentences.size(); ++i) {
            const btr::Sentence& s = r.sentences.at(i);
            out(QStringLiteral("%1 [%2]%3 %4\n")
                    .arg(s.id, btr::sectionKey(s.section),
                         s.instruction ? QStringLiteral(" withheld") : btr::llm::isSent(r, i) ? QString() : QStringLiteral(" not sent"),
                         QString(s.text).replace(QLatin1Char('\n'), QLatin1Char(' '))));
        }
        return 0;
    }
    btr::Study study = studyDir.isEmpty() ? btr::Study() : btr::loadStudy(studyDir);
    btr::Session session(pack, btr::Report::parse(reportText, pack), std::move(study));
    const QJsonArray messages = btr::llm::messages(btr::systemPrompt(*library), session.reportMessage());

    btr::llm::Endpoint endpoint;
    endpoint.baseUrl = qEnvironmentVariable("OPENUI_BASE_URL", endpoint.baseUrl);
    endpoint.model = qEnvironmentVariable("OPENUI_MODEL", QStringLiteral("google/gemini-3.6-flash-free"));
    endpoint.apiKey = qEnvironmentVariable("OPENUI_API_KEY", qEnvironmentVariable("THESYS_API_KEY"));
    if (endpoint.apiKey.isEmpty() && qEnvironmentVariableIsSet("OPENUI_API_KEY_FILE")) {
        // A key in a file keeps it out of shell history and process listings.
        QFile keyFile(qEnvironmentVariable("OPENUI_API_KEY_FILE"));
        if (!keyFile.open(QIODevice::ReadOnly)) return fail(QStringLiteral("cannot read OPENUI_API_KEY_FILE"));
        endpoint.apiKey = QString::fromUtf8(keyFile.readAll()).trimmed();
    }

    if (command == QLatin1String("payload")) {
        out(QString::fromUtf8(QJsonDocument(btr::llm::requestBody(endpoint, messages)).toJson(QJsonDocument::Indented)));
        return 0;
    }

    // The workspace a first reply built, as the app keeps it for follow-ups.
    auto firstProgram = [&](const QString& path, QString* program) -> bool {
        btr::llm::Recording first;
        QString why;
        if (!btr::llm::Recording::load(path, &first, &why)) return fail(path + QStringLiteral(": ") + why) == 0;
        *program = session.check(*library, session.baseProgram(), first.text(), true).program;
        return true;
    };
    const bool patient = p.value(audienceOpt) == QLatin1String("patient");

    QJsonArray request = messages;
    if (command == QLatin1String("followup")) {
        if (args.size() < 3) return fail(QStringLiteral("followup needs FIRST and QUESTION"));
        QString program;
        if (!firstProgram(args.at(1), &program)) return 1;
        request = btr::llm::messages(btr::systemPrompt(*library), session.reportMessage(),
                                     {btr::llm::Turn{QStringLiteral("assistant"), program},
                                      btr::llm::Turn{QStringLiteral("user"),
                                                     btr::llm::followUpMessage(args.at(2), p.value(audienceOpt), QStringLiteral("en"))}});
    }

    if (command == QLatin1String("correct")) {
        if (args.size() < 2) return fail(QStringLiteral("correct needs FIRST"));
        btr::llm::Recording first;
        QString why;
        if (!btr::llm::Recording::load(args.at(1), &first, &why)) return fail(args.at(1) + QStringLiteral(": ") + why);
        const btr::Session::Checked c = session.check(*library, session.baseProgram(), first.text(), true);
        if (c.correction.isEmpty()) return fail(QStringLiteral("nothing to correct in %1").arg(args.at(1)));
        request = btr::llm::messages(btr::systemPrompt(*library), session.reportMessage(),
                                     {btr::llm::Turn{QStringLiteral("assistant"), c.program},
                                      btr::llm::Turn{QStringLiteral("user"), c.correction}});
    }

    if (command == QLatin1String("stream") || command == QLatin1String("followup") || command == QLatin1String("correct")) {
        if (endpoint.apiKey.isEmpty() && !endpoint.isLocal()) return fail(QStringLiteral("set OPENUI_API_KEY"));
        btr::llm::Client client;
        client.setEndpoint(endpoint);
        client.setRecordDir(p.value(recordOpt));
        int code = 0;
        QObject::connect(&client, &btr::llm::Client::delta, [](const QString& t) { out(t); });
        QObject::connect(&client, &btr::llm::Client::recorded,
                         [](const QString& path) { std::fprintf(stderr, "\nbtr-cli: recorded %s\n", qPrintable(path)); });
        QObject::connect(&client, &btr::llm::Client::finished, [&](const QString&, qint64 first, qint64 total) {
            std::fprintf(stderr, "\nbtr-cli: first chunk after %lld ms, done after %lld ms\n",
                         static_cast<long long>(first), static_cast<long long>(total));
            app.quit();
        });
        QObject::connect(&client, &btr::llm::Client::failed, [&](const QString& m) {
            code = fail(m);
            app.quit();
        });
        client.send(request);
        app.exec();
        return code;
    }

    if (command == QLatin1String("check")) {
        if (args.size() < 2) return fail(QStringLiteral("check needs a recorded stream"));
        btr::llm::Recording rec;
        QString error;
        if (!btr::llm::Recording::load(args.at(1), &rec, &error)) return fail(args.at(1) + QStringLiteral(": ") + error);
        QString previous = session.baseProgram();
        if (p.isSet(afterOpt) && !firstProgram(p.value(afterOpt), &previous)) return 1;
        const btr::Session::Checked c = session.check(*library, previous, rec.text(), true, patient, &pack);
        const btr::guard::Summary& s = c.assessment.summary;
        if (p.isSet(jsonOpt)) {
            QJsonArray cards;
            for (const btr::cards::Assessed& a : c.assessment.cards) {
                QJsonArray problems;
                for (const btr::guard::Problem& pr : a.verdict.problems) problems.append(pr.code);
                QJsonObject card{{"statement", a.statementId},
                                 {"component", a.component},
                                 {"kind", btr::guard::kindName(a.card.kind)},
                                 {"sentence", a.card.sentenceId},
                                 {"citedIn", a.card.citedIn},
                                 {"quote", a.card.quote},
                                 {"title", a.card.title},
                                 {"otherText", QJsonArray::fromStringList(a.card.otherText)},
                                 {"location", a.location},
                                 {"passed", a.verdict.passed},
                                 {"problems", problems}};
                if (a.card.series) card.insert(QStringLiteral("series"), *a.card.series);
                if (a.card.image) card.insert(QStringLiteral("image"), *a.card.image);
                cards.append(card);
            }
            // When the first complete card would have appeared in the app: replay the chunks through
            // the incremental check, as the app does while streaming.
            qint64 firstCard = -1;
            QString prefix;
            for (const btr::llm::Chunk& chunk : rec.chunks) {
                prefix += chunk.text;
                const btr::Session::Checked partial = session.check(*library, previous, prefix, false, patient, &pack);
                const bool any = std::any_of(partial.assessment.cards.cbegin(), partial.assessment.cards.cend(),
                                             [](const btr::cards::Assessed& a) { return !a.partial; });
                if (any) {
                    firstCard = chunk.t;
                    break;
                }
            }
            const QJsonObject o{{"verified", s.verified}, {"failed", s.failed}, {"unmapped", s.unmapped},
                                {"unmappedSentences", QJsonArray::fromStringList(s.unmappedSentences)},
                                {"parseErrors", QJsonArray::fromStringList(c.parseErrors)}, {"cards", cards},
                                {"hasRoot", c.hasRoot}, {"program", c.program}, {"correction", c.correction},
                                {"reply", rec.text()}, {"model", rec.meta.value("model")},
                                {"firstChunkMs", rec.chunks.first().t}, {"firstCardMs", firstCard},
                                {"doneMs", rec.chunks.last().t},
                                {"coverable", int(session.report().covered().size())}};
            out(QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Indented)));
        } else {
            for (const btr::cards::Assessed& a : c.assessment.cards) {
                QStringList problems;
                for (const btr::guard::Problem& pr : a.verdict.problems) problems << pr.code + QStringLiteral(" (") + pr.message + QLatin1Char(')');
                out(QStringLiteral("%1  %2 %3 %4  %5\n")
                        .arg(a.verdict.passed ? QStringLiteral("ok  ") : QStringLiteral("FAIL"), a.statementId.leftJustified(6),
                             a.component.leftJustified(15), a.card.sentenceId.leftJustified(4), problems.join(QStringLiteral("; "))));
            }
            for (const QString& e : c.parseErrors) out(QStringLiteral("parse: %1\n").arg(e));
            out(QStringLiteral("\n%1 cards verified · %2 failed · %3 unmapped sentences%4\n")
                    .arg(s.verified)
                    .arg(s.failed)
                    .arg(s.unmapped)
                    .arg(s.unmappedSentences.isEmpty() ? QString()
                                                       : QStringLiteral(" (%1)").arg(s.unmappedSentences.join(QStringLiteral(", ")))));
        }
        return s.failed == 0 && s.unmapped == 0 && c.hasRoot ? 0 : 3;
    }
    return fail(QStringLiteral("unknown command %1").arg(command));
}
