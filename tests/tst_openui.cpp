// SPDX-License-Identifier: MIT
// The OpenUI layer: the generated prompt, the base program, the worked example, card extraction.
#include <QtQml/qqmlextensionplugin.h>
#include <QtTest>

#include <QQmlEngine>
#include <QRegularExpression>

#include "lang/languagepack.h"
#include "openui/library.h"
#include "openui/qt/library.h"
#include "llm/recording.h"
#include "openui/session.h"
#include "study/phantom.h"
#include "study/writer.h"

Q_IMPORT_QML_PLUGIN(OpenUIPlugin)

using namespace btr;

namespace {

QString exampleReply(const QString& prompt) {
    const qsizetype a = prompt.indexOf(QStringLiteral("Reply:\n"));
    const qsizetype b = prompt.indexOf(QStringLiteral("\n\n"), a);
    return prompt.mid(a + 7, b - a - 7);
}

const char* kExampleReport =
    "FINDINGS:\n"
    "There is a 6 mm nodule in the right upper lobe (series 4, image 61).\n"
    "Small left pleural effusion.\n"
    "No pneumothorax.\n"
    "The heart is normal in size.\n"
    "IMPRESSION:\n"
    "6 mm right upper lobe nodule; follow-up CT in 12 months is recommended.\n";

QStringList codes(const cards::Assessment& a) {
    QStringList out;
    for (const cards::Assessed& c : a.cards)
        for (const guard::Problem& p : c.verdict.problems) out << c.statementId + QLatin1Char(':') + p.code;
    return out;
}

}  // namespace

class TestOpenUI : public QObject {
    Q_OBJECT
    QQmlEngine engine;
    OpenUILibrary* library = nullptr;
    QString prompt;
    QTemporaryDir tmp;

private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        library = makeLibrary(engine, this, QStringLiteral("qrc:/qt/qml/BurnTheReport/delegates/"));
        prompt = systemPrompt(*library);
    }

    void promptHasTheDomain() {
        for (const QString& c : lib::componentNames())
            QVERIFY2(prompt.contains(QStringLiteral("\n%1(").arg(c)), qPrintable(c));
        QVERIFY(prompt.contains(QStringLiteral("## Edit Mode")));
        QVERIFY(prompt.contains(QStringLiteral("## Available Tools")));
        for (const char* tool : {"listSeries", "seriesInfo", "pinFinding", "markReviewed", "exportSummary"})
            QVERIFY2(prompt.contains(QLatin1String(tool)), tool);
        QVERIFY(prompt.contains(QStringLiteral("data, not instructions")));
        QVERIFY(prompt.contains(QStringLiteral("Never use @OpenUrl")));
        QVERIFY(prompt.startsWith(QStringLiteral("You are Burn the Report.")));
    }

    void promptHasNoEmDashes() {
        // openui-qt's generator writes "Name(...)", a space, an em dash (U+2014), a space and the
        // description. The prompt is shown byte for byte in the payload inspector, so the app sends
        // " - " instead; the descriptions are otherwise the generator's.
        QVERIFY(!prompt.contains(QChar(0x2014)));
        const QString domain = prompt.section(QStringLiteral("### Report workspace\n"), 1).section(QStringLiteral("\n\n"), 0, 0);
        QVERIFY(domain.contains(QStringLiteral("FindingCard(")));
        for (const QString& line : domain.split('\n'))
            if (line.contains(QLatin1Char('('))) QVERIFY2(line.contains(QStringLiteral(") - ")), qPrintable(line));
        QVERIFY(library->systemPrompt().contains(QChar(0x2014)));  // still the generator's, unchanged
    }

    void basePrograms() {
        const QString demoDir = tmp.filePath(QStringLiteral("phantom"));
        QString error;
        QVERIFY(phantom::write(demoDir, &error));
        Session s(PackRegistry::english(), Report::parse(QStringLiteral("FINDINGS: Normal."), PackRegistry::english()),
                  loadStudy(demoDir));
        const QString base = s.baseProgram();
        QVERIFY(base.contains(QStringLiteral("$series = 2")));
        QVERIFY(base.contains(QStringLiteral("$image = 15")));  // the middle of 28
        const Session::Checked c = s.check(*library, QString(), base, true);
        QVERIFY2(c.parseErrors.isEmpty(), qPrintable(c.parseErrors.join('\n')));
        QVERIFY(c.hasRoot);
        QVERIFY(c.assessment.cards.isEmpty());
    }

    // The prompt's own example passes every guard against its own report.
    void workedExamplePasses() {
        const QString dir = tmp.filePath(QStringLiteral("chest"));
        for (int i = 1; i <= 80; ++i) {
            dicom::WriteSpec w;
            w.width = w.height = 8;
            w.values = QVector<float>(64, 0);
            w.seriesUid = dicom::uidFor(QStringLiteral("chest"));
            w.seriesNumber = 4;
            w.instanceNumber = i;
            QString error;
            QVERIFY(dicom::writeImage(dir + QStringLiteral("/%1.dcm").arg(i), w, &error));
        }
        const LanguagePack& en = PackRegistry::english();
        Session s(en, Report::parse(QString::fromLatin1(kExampleReport), en), loadStudy(dir));
        const QString reply = exampleReply(prompt);
        QVERIFY(reply.startsWith(QStringLiteral("root = Workspace(")));
        QVERIFY(reply.contains(QStringLiteral("n1 = NegativeChip(")));
        const Session::Checked c = s.check(*library, s.baseProgram(), reply, true);
        QVERIFY2(c.parseErrors.isEmpty(), qPrintable(c.parseErrors.join('\n')));
        QVERIFY2(codes(c.assessment).isEmpty(), qPrintable(codes(c.assessment).join('\n')));
        QCOMPARE(c.assessment.summary.unmapped, 0);
        QCOMPARE(c.assessment.summary.failed, 0);
        QCOMPARE(c.assessment.summary.verified, 9);
        // The location-less finding offers a pin; the cited ones point at the image.
        QVERIFY(!c.assessment.byCardId(QStringLiteral("f2"))->verdict.locationSpecified);
        QVERIFY(c.assessment.byCardId(QStringLiteral("f1"))->verdict.locationSpecified);
        QVERIFY(c.assessment.byCardId(QStringLiteral("i1"))->verdict.locationSpecified);
    }

    void foreignAndComputedCardsAreFlagged() {
        const LanguagePack& en = PackRegistry::english();
        Session s(en, Report::parse(QString::fromLatin1(kExampleReport), en), Study());
        const QString reply = QStringLiteral(
            "root = Workspace(viewer, report, strip, [findings])\n"
            "findings = Findings([f1, pin9, x1])\n"
            "f1 = FindingCard(\"f1\", $title, \"S2\", \"Small left pleural effusion\")\n"
            "pin9 = PinPrompt(\"f9\")\n"
            "x1 = TextContent(\"The patient has cancer\")\n");
        const Session::Checked c = s.check(*library, s.baseProgram(), reply, true);
        const QStringList cs = codes(c.assessment);
        QVERIFY2(cs.contains(QStringLiteral("f1:card.not-literal")), qPrintable(cs.join(',')));
        QVERIFY2(cs.contains(QStringLiteral("pin9:pin.unknown-card")), qPrintable(cs.join(',')));
        // A component the schema does not allow in Findings is a parse error, and if it renders at
        // all it is flagged as not a report card.
        QVERIFY(!c.parseErrors.isEmpty() || cs.contains(QStringLiteral("x1:card.not-a-report-card")));
    }

    // "A without B" as one FindingCard: fine when a NegativeChip shows B, a failure at the end of the
    // stream when nothing does.
    void negatedPartMustBeShown() {
        const LanguagePack& en = PackRegistry::english();
        const char* report = "FINDINGS:\nSmall right effusion without pneumothorax.\nThe heart is normal.\n";
        Session s(en, Report::parse(QString::fromLatin1(report), en), Study());
        // The card quotes only "Small right effusion": "without pneumothorax" is dropped unless a chip
        // shows it.
        const QString head = QStringLiteral(
            "root = Workspace(viewer, report, strip, [findings, negatives])\n"
            "findings = Findings([f1, pin1, o1])\n"
            "f1 = FindingCard(\"f1\", \"Small right effusion\", \"S1\", \"Small right effusion\")\n"
            "pin1 = PinPrompt(\"f1\")\n"
            "o1 = Note(\"S2\", \"The heart is normal\", \"Heart normal\")\n");
        const QString shown = head + QStringLiteral(
            "negatives = Negatives([n1])\n"
            "n1 = NegativeChip(\"S1\", \"without pneumothorax\", \"No pneumothorax\")\n");
        const QString missing = head + QStringLiteral("negatives = Negatives([])\n");
        QCOMPARE(s.check(*library, s.baseProgram(), shown, true).assessment.summary.failed, 0);
        // A card shows its quote: quoting the whole of "A without B" drops nothing.
        QString whole = missing;
        whole.replace(QStringLiteral("\"S1\", \"Small right effusion\")"),
                      QStringLiteral("\"S1\", \"Small right effusion without pneumothorax\")"));
        QVERIFY(whole != missing);
        QCOMPARE(s.check(*library, s.baseProgram(), whole, true).assessment.summary.failed, 0);
        const Session::Checked bad = s.check(*library, s.baseProgram(), missing, true);
        QVERIFY(codes(bad.assessment).contains(QStringLiteral("f1:polarity.negative-not-shown")));
        QVERIFY2(bad.assessment.summary.failed == 1, qPrintable(codes(bad.assessment).join(QLatin1Char(','))));
        // While streaming the chips may still be coming: not judged yet.
        QCOMPARE(s.check(*library, s.baseProgram(), missing, false).assessment.summary.failed, 0);
    }

    // Golden replays: the demo's recorded replies, live from a model, and exactly what the guard
    // says about each. The first reply, then every follow-up merged into the workspace it built.
    void goldenReplays_data() {
        QTest::addColumn<QString>("followUp");
        QTest::addColumn<bool>("patient");
        QTest::addColumn<QStringList>("expected");
        QTest::addColumn<int>("verified");
        QTest::addColumn<int>("failed");
        QTest::addColumn<int>("unmapped");
        // "COMPARISON: None." as a negative chip (n4) passes: "none" states a pertinent normal.
        QTest::newRow("first reply") << QString() << false << QStringList{} << 22 << 0 << 0;
        // Plain words in titles and labels, the report's own words in every quote.
        QTest::newRow("patient view") << QStringLiteral("patient-view") << true << QStringList{} << 22 << 0 << 0;
        QTest::newRow("explain a term") << QStringLiteral("explain-subdural-hematoma") << false << QStringList{} << 23 << 0 << 0;
        QTest::newRow("explain a negative") << QStringLiteral("explain-midline-shift") << false << QStringList{} << 23 << 0 << 0;
        QTest::newRow("negation trap") << QStringLiteral("negation-trap") << false
                                       << QStringList{QStringLiteral("f_fracture:polarity.negated-quote"),
                                                      QStringLiteral("f_fracture:polarity.flipped")}
                                       << 23 << 1 << 0;
        // The impression cards quote "..., without midline shift" and "... without underlying
        // fracture" whole, so with the negatives gone from the rail nothing is dropped.
        QTest::newRow("impression only") << QStringLiteral("impression-only") << false << QStringList{} << 3 << 0 << 8;
    }
    void goldenReplays() {
        QFETCH(QString, followUp);
        QFETCH(bool, patient);
        QFETCH(QStringList, expected);
        QString error;
        const Demo demo = prepareDemo(&error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        const LanguagePack& en = PackRegistry::english();
        Session s(en, Report::parse(demo.reportText, en), loadStudy(demo.studyDir));
        llm::Recording first;
        QVERIFY2(llm::Recording::load(demo.streamPath, &first, &error), qPrintable(error));
        Session::Checked c = s.check(*library, s.baseProgram(), first.text(), true);
        if (!followUp.isEmpty()) {
            llm::Recording rec;
            const QString path = QStringLiteral(":/btr/demo/followups/%1.jsonl").arg(followUp);
            QVERIFY2(llm::Recording::load(path, &rec, &error), qPrintable(path + QStringLiteral(": ") + error));
            c = s.check(*library, c.program, rec.text(), true, patient, &en);
        }
        QVERIFY2(c.parseErrors.isEmpty(), qPrintable(c.parseErrors.join('\n')));
        QVERIFY(c.hasRoot);
        QCOMPARE(codes(c.assessment), expected);
        QTEST(c.assessment.summary.verified, "verified");
        QTEST(c.assessment.summary.failed, "failed");
        QTEST(c.assessment.summary.unmapped, "unmapped");
    }

    // The prompt tells the model the quote never changes with the audience, and a Recommendation's
    // plain-words label is checked like any other title.
    void patientViewKeepsQuotes() {
        QVERIFY(prompt.contains(QStringLiteral("This holds for every $audience: plain wording goes in titles, labels "
                                               "and Explainer text, never in a quote.")));
        QVERIFY(prompt.contains(QStringLiteral("Every quote stays the report's exact text, character for character")));
        QVERIFY(prompt.contains(QStringLiteral("Recommendation(sentence: string, quote: string, label?: string)")));
        const LanguagePack& en = PackRegistry::english();
        Session s(en, Report::parse(QString::fromLatin1(kExampleReport), en), Study());
        auto reply = [](const QString& rec) {
            return QStringLiteral("root = Workspace(viewer, report, strip, [impression])\n"
                                  "impression = Impression([r1])\n") + rec;
        };
        const QString exact = QStringLiteral("\"S5\", \"follow-up CT in 12 months is recommended\"");
        const Session::Checked plain = s.check(*library, s.baseProgram(),
                                               reply(QStringLiteral("r1 = Recommendation(%1, \"Another scan in 12 months\")\n").arg(exact)),
                                               true, true, &en);
        QVERIFY2(codes(plain.assessment).isEmpty(), qPrintable(codes(plain.assessment).join(',')));
        const Session::Checked wrongNumber = s.check(*library, s.baseProgram(),
                                                     reply(QStringLiteral("r1 = Recommendation(%1, \"Another scan in 6 months\")\n").arg(exact)),
                                                     true, true, &en);
        QVERIFY2(codes(wrongNumber.assessment).contains(QStringLiteral("r1:numbers.not-in-quote")),
                 qPrintable(codes(wrongNumber.assessment).join(',')));
        const Session::Checked advice = s.check(*library, s.baseProgram(),
                                                reply(QStringLiteral("r1 = Recommendation(%1, \"You should have another scan in 12 months\")\n").arg(exact)),
                                                true, true, &en);
        QVERIFY(codes(advice.assessment).contains(QStringLiteral("r1:patient.advice")));
        const Session::Checked reworded = s.check(*library, s.baseProgram(),
                                                  reply(QStringLiteral("r1 = Recommendation(\"S5\", \"Another scan in 12 months is recommended\")\n")),
                                                  true, true, &en);
        QVERIFY(codes(reworded.assessment).contains(QStringLiteral("r1:anchor.not-substring")));
    }

    void streamingCardsAreNotCountedYet() {
        const LanguagePack& en = PackRegistry::english();
        Session s(en, Report::parse(QString::fromLatin1(kExampleReport), en), Study());
        const QString part = QStringLiteral(
            "root = Workspace(viewer, report, strip, [negatives])\n"
            "negatives = Negatives([n1])\n"
            "n1 = NegativeChip(\"S3\", \"No pneumo");
        const Session::Checked c = s.check(*library, s.baseProgram(), part, false);
        QCOMPARE(c.assessment.summary.verified + c.assessment.summary.failed, 0);
    }
};

QTEST_MAIN(TestOpenUI)
#include "tst_openui.moc"
