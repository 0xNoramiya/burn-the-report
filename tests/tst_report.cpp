// SPDX-License-Identifier: MIT
// Sections, sentences, ids and offsets.
#include <QtTest>

#include "lang/languagepack.h"
#include "report/report.h"

using namespace btr;

class TestReport : public QObject {
    Q_OBJECT
    const LanguagePack& en = PackRegistry::english();

    QStringList texts(const Report& r) {
        QStringList out;
        for (const Sentence& s : r.sentences) out.append(s.text);
        return out;
    }

private slots:
    void sectionsWithHeaders() {
        const Report r = Report::parse(QStringLiteral("CT HEAD WITHOUT CONTRAST\n"
                                                      "Clinical history: Fall. Headache.\n"
                                                      "TECHNIQUE: Axial images.\n"
                                                      "Comparison: None.\n"
                                                      "FINDINGS:\n"
                                                      "There is a right subdural hematoma.\n"
                                                      "No fracture.\n\n"
                                                      "IMPRESSION:\n"
                                                      "1. Right subdural hematoma.\n"
                                                      "2. No fracture.\n"),
                                       en);
        QVERIFY(r.hasFindingsHeader);
        QVERIFY(r.hasImpressionHeader);
        QCOMPARE(texts(r), QStringList({"CT HEAD WITHOUT CONTRAST", "Fall.", "Headache.", "Axial images.", "None.",
                                        "There is a right subdural hematoma.", "No fracture.", "Right subdural hematoma.",
                                        "No fracture."}));
        QCOMPARE(r.sentences.at(0).section, Section::Preamble);
        QCOMPARE(r.sentences.at(1).section, Section::History);
        QCOMPARE(r.sentences.at(3).section, Section::Technique);
        QCOMPARE(r.sentences.at(4).section, Section::Comparison);
        QCOMPARE(r.sentences.at(5).section, Section::Findings);
        QCOMPARE(r.sentences.at(8).section, Section::Impression);
        QCOMPARE(r.covered().size(), 4);
        for (int i = 0; i < r.sentences.size(); ++i) QCOMPARE(r.sentences.at(i).id, QStringLiteral("S%1").arg(i + 1));
    }

    void offsetsPointAtTheSource() {
        const QString src = QStringLiteral("Findings: A 12.5 mm nodule. Ventricles are normal.\r\nImpression: Nodule.");
        const Report r = Report::parse(src, en);
        for (const Sentence& s : r.sentences) QCOMPARE(r.source.mid(s.start, s.end - s.start), s.text);
        QCOMPARE(texts(r), QStringList({"A 12.5 mm nodule.", "Ventricles are normal.", "Nodule."}));
    }

    void abbreviationsNeverEndASentence_data() {
        QTest::addColumn<QString>("text");
        QTest::addColumn<int>("count");
        QTest::newRow("Dr.") << "Discussed with Dr. Roe at the time of reading." << 1;
        QTest::newRow("No.") << "See image No. 4 for the lesion." << 1;
        QTest::newRow("approx.") << "Hematoma approx. 8 mm thick." << 1;
        QTest::newRow("vs.") << "Hemorrhage vs. calcification. Correlate." << 2;
        QTest::newRow("e.g.") << "Small vessel change, e.g. in the periventricular white matter." << 1;
        // A unit ends a sentence like any word: radiology sentences often end in one.
        QTest::newRow("cm at the end") << "Lesion measures 2 cm. It is in the left lobe." << 2;
        QTest::newRow("mm at the end") << "Thickness 6 mm. Mass effect is mild." << 2;
        QTest::newRow("mm then lower case") << "Thickness 6 mm. and stable." << 1;
        QTest::newRow("decimal") << "Measures 1.5 cm in diameter. Stable." << 2;
        QTest::newRow("question") << "Old infarct? Recommend MRI." << 2;
    }
    void abbreviationsNeverEndASentence() {
        QFETCH(QString, text);
        QFETCH(int, count);
        QCOMPARE(Report::parse(QStringLiteral("Findings: ") + text, en).sentences.size(), count);
    }

    void reportWithoutHeaders() {
        const Report r = Report::parse(QStringLiteral("Patient: Demo Person\nThere is no acute hemorrhage. "
                                                      "The ventricles are normal."),
                                       en);
        QVERIFY(!r.hasFindingsHeader);
        QCOMPARE(texts(r), QStringList({"Patient: Demo Person", "There is no acute hemorrhage.", "The ventricles are normal."}));
        QCOMPARE(r.sentences.at(0).section, Section::Preamble);  // an identifier line is not a finding
        QCOMPARE(r.sentences.at(1).section, Section::Findings);
        QCOMPARE(r.covered().size(), 2);
    }

    void wrappedLinesJoin() {
        // A PDF or OCR line break inside a sentence is a space, not a boundary.
        const Report r = Report::parse(QStringLiteral("FINDINGS:\nThere is a crescentic extra-axial collection\n"
                                                      "along the right convexity (series 3, image 45).\n"),
                                       en);
        QCOMPARE(r.sentences.size(), 1);
        QVERIFY(r.sentences.at(0).text.endsWith(QStringLiteral("(series 3, image 45).")));
    }

    void inlineHeadersAndLabels() {
        const Report r = Report::parse(QStringLiteral("IMPRESSION: Acute right subdural hematoma.\n"
                                                      "Conclusion - stable.\n"),
                                       en);
        QCOMPARE(r.sentences.size(), 2);
        QCOMPARE(r.sentences.at(0).section, Section::Impression);
        QCOMPARE(r.sentences.at(1).section, Section::Impression);
        QCOMPARE(r.sentences.at(1).text, QStringLiteral("stable."));
    }

    void listItemsSplit() {
        const Report r = Report::parse(QStringLiteral("Impression:\n- Subdural hematoma\n- No fracture\n• No shift\n"), en);
        QCOMPARE(texts(r), QStringList({"Subdural hematoma", "No fracture", "No shift"}));
    }

    void wordsThatLookLikeHeadersInProse() {
        // "Findings" mid-sentence is not a header.
        const Report r = Report::parse(QStringLiteral("Findings:\nThese findings are new. Impression is deferred.\n"), en);
        QCOMPARE(r.sentences.size(), 2);
        QCOMPARE(r.sentences.at(1).section, Section::Findings);
    }

    void stableIds() {
        const QString src = QStringLiteral("Findings: One. Two. Three.\nImpression: Four.");
        QCOMPARE(texts(Report::parse(src, en)), texts(Report::parse(src, en)));
        QCOMPARE(Report::parse(src, en).sentence(QStringLiteral("S4"))->text, QStringLiteral("Four."));
        QVERIFY(!Report::parse(src, en).sentence(QStringLiteral("S9")));
    }

    void signoffIsNotCovered() {
        const Report r = Report::parse(QStringLiteral("FINDINGS: No acute hemorrhage.\nIMPRESSION: Normal study.\n"
                                                      "Dictated by: Dr. Alan Example\nElectronically signed by Dr. Roe."),
                                       PackRegistry::english());
        QCOMPARE(r.covered().size(), 2);
        QCOMPARE(r.sentences.last().section, Section::Signoff);
    }

    void empty() {
        QCOMPARE(Report::parse(QString(), en).sentences.size(), 0);
        QCOMPARE(Report::parse(QStringLiteral("   \n\n  "), en).sentences.size(), 0);
    }
};

QTEST_GUILESS_MAIN(TestReport)
#include "tst_report.moc"
