// SPDX-License-Identifier: MIT
// Every guard, with passing and failing cases; the test pack drives all of them with no code change.
#include <QtTest>

#include "guard/guard.h"
#include "lang/languagepack.h"
#include "report/report.h"

using namespace btr;
using namespace btr::guard;

namespace {

const char* kReport =
    "FINDINGS:\n"
    "There is an acute right subdural hematoma measuring 12 mm in maximal thickness (series 3, image 45).\n"  // S1
    "There is no midline shift.\n"                                                                          // S2
    "No calvarial fracture is seen on bone windows (series 4, images 40-48).\n"                             // S3
    "The ventricles are normal in size.\n"                                                                  // S4
    "Small left frontal scalp hematoma without underlying fracture.\n"                                      // S5
    "IMPRESSION:\n"
    "1. Acute right subdural hematoma, 12 mm, without midline shift.\n"  // S6
    "2. No skull fracture.\n"                                             // S7
    "3. Follow-up CT in 24 hours is recommended.\n";                      // S8

Card card(Kind kind, const QString& sentence, const QString& quote, const QString& title = {}) {
    Card c;
    c.id = QStringLiteral("c");
    c.kind = kind;
    c.sentenceId = sentence;
    c.quote = quote;
    c.title = title;
    return c;
}

QStringList codes(const Verdict& v) {
    QStringList out;
    for (const Problem& p : v.problems) out.append(p.code);
    return out;
}

}  // namespace

class TestGuard : public QObject {
    Q_OBJECT
    const LanguagePack& en = PackRegistry::english();
    Report report = Report::parse(QString::fromUtf8(kReport), en);
    QList<SeriesInfo> study{{3, 1, 60}, {4, 1, 60}};
    Guard g{report, en, study};

private slots:
    void fixture() {
        QCOMPARE(report.sentences.size(), 8);
        QCOMPARE(report.covered().size(), 8);
    }

    // 1. Anchor
    void anchorPasses() {
        QVERIFY(g.check(card(Kind::Finding, "S1", "acute right subdural hematoma")).passed);
        // Only NFC, white space and letter case are normalized: a quote that starts mid-sentence is
        // often capitalized, and case changes no word.
        QVERIFY(g.check(card(Kind::Finding, "S1", "acute  right\n subdural hematoma")).passed);
        QVERIFY(g.check(card(Kind::Finding, "S1", "Acute right subdural hematoma")).passed);
    }
    void anchorNfc() {
        Report r = Report::parse(QStringLiteral("Findings: Café au lait spot."), en);
        Guard gg(r, en);
        QVERIFY(gg.check(card(Kind::Finding, "S1", QStringLiteral("Café au lait spot"))).passed);
    }
    void anchorFails_data() {
        QTest::addColumn<QString>("sentence");
        QTest::addColumn<QString>("quote");
        QTest::addColumn<QString>("code");
        QTest::newRow("paraphrase") << "S1" << "acute right-sided subdural hematoma" << "anchor.not-substring";
        QTest::newRow("other sentence") << "S2" << "acute right subdural hematoma" << "anchor.not-substring";
        QTest::newRow("no such sentence") << "S99" << "hematoma" << "anchor.no-sentence";
        QTest::newRow("empty") << "S1" << "  " << "anchor.empty";
        QTest::newRow("trivial") << "S1" << "There is an" << "anchor.trivial";
        QTest::newRow("look-alike") << "S1" << QStringLiteral("acute right subdural hеmatoma") << "anchor.not-substring";
    }
    void anchorFails() {
        QFETCH(QString, sentence);
        QFETCH(QString, quote);
        QFETCH(QString, code);
        const Verdict v = g.check(card(Kind::Finding, sentence, quote));
        QVERIFY(!v.passed);
        QVERIFY2(codes(v).contains(code), qPrintable(codes(v).join(',')));
    }

    // 3. Polarity
    void polarity_data() {
        QTest::addColumn<int>("kind");
        QTest::addColumn<QString>("sentence");
        QTest::addColumn<QString>("quote");
        QTest::addColumn<QString>("title");
        QTest::addColumn<QString>("code");  // empty: passes
        QTest::newRow("finding") << int(Kind::Finding) << "S1" << "acute right subdural hematoma"
                                 << "Acute right subdural hematoma" << "";
        QTest::newRow("negative") << int(Kind::Negative) << "S2" << "no midline shift" << "No midline shift" << "";
        QTest::newRow("negative, label without 'no'") << int(Kind::Negative) << "S2" << "no midline shift"
                                                      << "Midline shift" << "";
        QTest::newRow("finding on a negated quote") << int(Kind::Finding) << "S2" << "no midline shift" << "Midline shift"
                                                    << "polarity.negated-quote";
        QTest::newRow("post-cue negation") << int(Kind::Finding) << "S3" << "No calvarial fracture is seen"
                                           << "Calvarial fracture" << "polarity.negated-quote";
        QTest::newRow("negative on a positive quote") << int(Kind::Negative) << "S1" << "acute right subdural hematoma"
                                                      << "No subdural hematoma" << "polarity.not-negated";
        QTest::newRow("mixed quote, positive part") << int(Kind::Finding) << "S6"
                                                    << "Acute right subdural hematoma, 12 mm, without midline shift"
                                                    << "Right subdural hematoma, 12 mm" << "";
        QTest::newRow("mixed quote, negated part as finding")
            << int(Kind::Finding) << "S6" << "Acute right subdural hematoma, 12 mm, without midline shift"
            << "Subdural hematoma with midline shift" << "polarity.flipped";
        QTest::newRow("mixed quote, title keeps the negation")
            << int(Kind::Finding) << "S6" << "Acute right subdural hematoma, 12 mm, without midline shift"
            << "Right subdural hematoma without midline shift" << "";
        QTest::newRow("negative chip on the positive part")
            << int(Kind::Negative) << "S5" << "Small left frontal scalp hematoma without underlying fracture"
            << "Scalp hematoma" << "polarity.flipped";
        QTest::newRow("negative chip on the negated part")
            << int(Kind::Negative) << "S5" << "without underlying fracture" << "No underlying fracture" << "";
    }

    // Found by the live evaluation (EVAL.md), checked here on sentences of their own.
    void polarityInContext_data() {
        QTest::addColumn<QString>("text");
        QTest::addColumn<int>("kind");
        QTest::addColumn<QString>("quote");
        QTest::addColumn<QString>("title");
        QTest::addColumn<QString>("code");  // empty: passes
        // A chip that says "not" itself claims only what it negates; its subject is not flipped.
        QTest::newRow("chip keeps its subject") << "Findings: The sulci are not effaced." << int(Kind::Negative)
                                                << "The sulci are not effaced" << "Sulci not effaced" << "";
        QTest::newRow("chip negating the subject") << "Findings: The sulci are not effaced." << int(Kind::Negative)
                                                   << "The sulci are not effaced" << "No sulci" << "polarity.flipped";
        // A quote is read inside its sentence: "or pneumothorax" is under the "No" before it.
        QTest::newRow("tail of a negated list") << "Findings: No effusion or pneumothorax." << int(Kind::Negative)
                                                << "or pneumothorax" << "No pneumothorax" << "";
        QTest::newRow("tail of a negated list as a finding") << "Findings: No effusion or pneumothorax." << int(Kind::Finding)
                                                             << "or pneumothorax" << "Pneumothorax" << "polarity.negated-quote";
        QTest::newRow("after the clause ends") << "Findings: No effusion; small pneumothorax." << int(Kind::Negative)
                                               << "small pneumothorax" << "No pneumothorax" << "polarity.not-negated";
        // "Cannot be ruled out" is uncertainty, not absence.
        QTest::newRow("uncertain as a finding") << "Findings: Early ischemia cannot be ruled out." << int(Kind::Finding)
                                                << "Early ischemia cannot be ruled out" << "Early ischemia not ruled out" << "";
        QTest::newRow("uncertain as a negative") << "Findings: Early ischemia cannot be ruled out." << int(Kind::Negative)
                                                 << "Early ischemia cannot be ruled out" << "No early ischemia" << "polarity.not-negated";
        // A pertinent normal is a fair negative; anything else that negates nothing is not.
        QTest::newRow("normal") << "Findings: The orbits are intact." << int(Kind::Negative) << "The orbits are intact"
                                << "Orbits intact" << "";
        QTest::newRow("none") << "Comparison: None." << int(Kind::Negative) << "None" << "No prior study" << "";
        QTest::newRow("normal with a negated tail") << "Findings: The sulci are preserved, without effacement."
                                                    << int(Kind::Negative) << "The sulci are preserved, without effacement"
                                                    << "Sulci preserved" << "";
        QTest::newRow("normal label for a negation") << "Findings: The sulci are not effaced." << int(Kind::Negative)
                                                     << "The sulci are not effaced" << "Sulci normal" << "";
        QTest::newRow("normal label, flipped") << "Findings: Effacement of the sulci." << int(Kind::Negative)
                                               << "Effacement of the sulci" << "Sulci normal" << "polarity.not-negated";
        QTest::newRow("normal, the pack's own cue") << "Findings: The left orbit is normal." << int(Kind::Negative)
                                                    << "The left orbit is normal" << "Left orbit normal" << "";
        QTest::newRow("normal elsewhere in the quote") << "Findings: The sulci are effaced; the orbits are intact."
                                                       << int(Kind::Negative) << "The sulci are effaced; the orbits are intact"
                                                       << "Sulci normal" << "polarity.flipped";
        QTest::newRow("abnormal is not normal") << "Findings: The orbits are abnormal." << int(Kind::Negative)
                                                << "The orbits are abnormal" << "Orbits abnormal" << "polarity.not-negated";
    }
    void polarityInContext() {
        QFETCH(QString, text);
        QFETCH(int, kind);
        QFETCH(QString, quote);
        QFETCH(QString, title);
        QFETCH(QString, code);
        const Report r = Report::parse(text, en);
        QCOMPARE(r.sentences.size(), 1);
        const Guard gg(r, en);
        const Verdict v = gg.check(card(Kind(kind), r.sentences.first().id, quote, title));
        if (code.isEmpty())
            QVERIFY2(v.passed, qPrintable(codes(v).join(',')));
        else
            QVERIFY2(codes(v).contains(code), qPrintable(codes(v).join(',')));
    }
    void polarity() {
        QFETCH(int, kind);
        QFETCH(QString, sentence);
        QFETCH(QString, quote);
        QFETCH(QString, title);
        QFETCH(QString, code);
        const Verdict v = g.check(card(Kind(kind), sentence, quote, title));
        if (code.isEmpty())
            QVERIFY2(v.passed, qPrintable(codes(v).join(',')));
        else
            QVERIFY2(codes(v).contains(code), qPrintable(codes(v).join(',')));
    }
    void negationScopeStopsAtTheClause() {
        const Polarity p = guard::polarity(QStringLiteral("No fracture; there is a hematoma."), en);
        QCOMPARE(p.words, QStringList({"fracture", "hematoma"}));
        QCOMPARE(p.negated, QList<bool>({true, false}));
        const Polarity q = guard::polarity(QStringLiteral("No hemorrhage, but a small hygroma."), en);
        QCOMPARE(q.negated, QList<bool>({true, false}));
        const Polarity pseudo = guard::polarity(QStringLiteral("No change in the hematoma."), en);
        QVERIFY(!pseudo.anyNegated());
        const Polarity list = guard::polarity(QStringLiteral("No hemorrhage, mass effect or herniation."), en);
        QVERIFY(list.allNegated());
    }

    // 4. Laterality
    void laterality() {
        auto withTitle = [&](const QString& t) { return g.check(card(Kind::Finding, "S1", "acute right subdural hematoma", t)); };
        QVERIFY(withTitle("Right subdural hematoma").passed);
        QVERIFY(withTitle("Subdural hematoma").passed);
        QVERIFY(codes(withTitle("Left subdural hematoma")).contains("laterality.mismatch"));
        QVERIFY(codes(withTitle("Bilateral subdural hematomas")).contains("laterality.mismatch"));
        Card c = card(Kind::Finding, "S1", "acute right subdural hematoma", "Subdural hematoma");
        c.otherText = {QStringLiteral("Left convexity")};  // any model-written text, not only the title
        QVERIFY(codes(g.check(c)).contains("laterality.mismatch"));
    }

    // 5. Numbers and units
    void numbers_data() {
        QTest::addColumn<QString>("title");
        QTest::addColumn<QString>("code");
        QTest::newRow("same") << "Right subdural hematoma, 12 mm" << "";
        QTest::newRow("attached unit") << "Right subdural hematoma, 12mm" << "";
        QTest::newRow("changed") << "Right subdural hematoma, 21 mm" << "numbers.not-in-quote";
        QTest::newRow("other unit") << "Right subdural hematoma, 12 cm" << "numbers.not-in-quote";
        QTest::newRow("from nowhere") << "Right subdural hematoma, 3 days old" << "numbers.not-in-quote";
        QTest::newRow("number word") << "Two subdural hematomas" << "numbers.not-in-quote";
        QTest::newRow("bare unit") << "Hematoma several cm thick" << "numbers.unit-not-in-quote";
    }
    void numbers() {
        QFETCH(QString, title);
        QFETCH(QString, code);
        const Verdict v = g.check(card(Kind::Finding, "S1", "right subdural hematoma measuring 12 mm", title));
        if (code.isEmpty())
            QVERIFY2(v.passed, qPrintable(codes(v).join(',')));
        else
            QVERIFY2(codes(v).contains(code), qPrintable(codes(v).join(',')));
    }

    // 6. References
    void citationsParse() {
        auto c = citations(QStringLiteral("hematoma (series 3, image 45) and (Se 4 Im 20-24), see image 7 of series 5"), en);
        QCOMPARE(c.size(), 4);  // the three images, then series 5, which no image follows
        QCOMPARE(*c.at(0).series, 3);
        QCOMPARE(*c.at(0).imageFrom, 45);
        QCOMPARE(*c.at(1).series, 4);
        QCOMPARE(*c.at(1).imageFrom, 20);
        QCOMPARE(*c.at(1).imageTo, 24);
        QCOMPARE(*c.at(2).series, 4);  // nearest series before it wins
        QCOMPARE(*c.at(3).series, 5);
        QVERIFY(!c.at(3).imageFrom);
        auto imageOnly = citations(QStringLiteral("a nodule (image 12)"), en);
        QCOMPARE(imageOnly.size(), 1);
        QVERIFY(!imageOnly.at(0).series);
        QVERIFY(citations(QStringLiteral("no location given"), en).isEmpty());
    }
    void references_data() {
        QTest::addColumn<QString>("sentence");
        QTest::addColumn<int>("series");  // 0: none
        QTest::addColumn<int>("image");   // 0: none
        QTest::addColumn<QString>("code");
        QTest::newRow("cited") << "S1" << 3 << 45 << "";
        QTest::newRow("cited range") << "S3" << 4 << 44 << "";
        QTest::newRow("series only") << "S1" << 3 << 0 << "";
        QTest::newRow("not the cited image") << "S1" << 3 << 46 << "reference.not-cited";
        QTest::newRow("outside the cited range") << "S3" << 4 << 49 << "reference.not-cited";
        QTest::newRow("no such series") << "S1" << 9 << 45 << "reference.no-series";
        QTest::newRow("image out of range") << "S1" << 3 << 70 << "reference.image-out-of-range";
        QTest::newRow("sentence cites nothing") << "S2" << 3 << 45 << "reference.not-cited";
        QTest::newRow("image without series") << "S1" << 0 << 45 << "reference.image-without-series";
        QTest::newRow("no location") << "S2" << 0 << 0 << "";
    }
    void references() {
        QFETCH(QString, sentence);
        QFETCH(int, series);
        QFETCH(int, image);
        QFETCH(QString, code);
        const QString quote = sentence == "S1" ? "right subdural hematoma" : sentence == "S3" ? "No calvarial fracture" : "no midline shift";
        Card c = card(sentence == "S1" ? Kind::Finding : Kind::Negative, sentence, quote);
        if (series) c.series = series;
        if (image) c.image = image;
        const Verdict v = g.check(c);
        if (code.isEmpty()) {
            QVERIFY2(v.passed, qPrintable(codes(v).join(',')));
            QCOMPARE(v.locationSpecified, series != 0);
        } else {
            QVERIFY2(codes(v).contains(code), qPrintable(codes(v).join(',')));
        }
    }

    void referenceToAMissingImage() {
        // Series 3 skips image 45: in range, but not there.
        QList<int> numbers;
        for (int i = 1; i <= 60; ++i)
            if (i != 45) numbers << i;
        Guard gaps(report, en, {{3, 1, 60, numbers}, {4, 1, 60, {}}});
        Card c = card(Kind::Finding, "S1", "right subdural hematoma");
        c.series = 3;
        c.image = 45;
        QVERIFY(codes(gaps.check(c)).contains("reference.no-image"));
    }

    void citedInAnotherSentence() {
        // An Impression card points where its Findings sentence cites the same finding.
        Card c = card(Kind::Finding, "S6", "Acute right subdural hematoma, 12 mm", "Right subdural hematoma, 12 mm");
        c.series = 3;
        c.image = 45;
        QVERIFY(codes(g.check(c)).contains("reference.not-cited"));  // S6 itself cites nothing
        c.citedIn = "S1";
        QVERIFY2(g.check(c).passed, qPrintable(codes(g.check(c)).join(',')));
        QVERIFY(g.check(c).locationSpecified);
        c.citedIn = "S2";  // "no midline shift": another finding
        QVERIFY(codes(g.check(c)).contains("reference.cited-other-finding"));
        c.citedIn = "S99";
        QVERIFY(codes(g.check(c)).contains("reference.no-cited-sentence"));
        c.citedIn = "S3";  // cites series 4, and only says the fracture is absent
        c.series = 4;
        c.image = 44;
        const QStringList cs = codes(g.check(c));
        QVERIFY2(cs.contains("reference.cited-other-finding"), qPrintable(cs.join(',')));
    }

    // 7. Patient language
    void patientLanguage_data() {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("code");
        QTest::newRow("plain") << "A thin layer of blood is pressing on the right side of the brain." << "";
        QTest::newRow("advice") << "You should see a neurosurgeon today." << "patient.advice";
        QTest::newRow("prognosis") << "You will recover fully." << "patient.prognosis";
        QTest::newRow("medication") << "Avoid aspirin." << "patient.medication";
        QTest::newRow("dosing") << "Take one tablet daily." << "patient.dosing";
        QTest::newRow("side flipped") << "Blood on the left side of the brain." << "laterality.mismatch";
        QTest::newRow("number changed") << "A layer of blood about 21 mm thick." << "numbers.not-in-quote";
    }
    void patientLanguage() {
        QFETCH(QString, text);
        QFETCH(QString, code);
        Card c = card(Kind::Explainer, "S1", "subdural hematoma");
        c.otherText = {text};
        c.patient = true;
        const Verdict v = g.check(c);
        if (code.isEmpty())
            QVERIFY2(v.passed, qPrintable(codes(v).join(',')));
        else
            QVERIFY2(codes(v).contains(code), qPrintable(codes(v).join(',')));
    }
    void explainerTermMustBeInTheSentence() {
        Card c = card(Kind::Explainer, "S2", "subdural hematoma");
        c.otherText = {QStringLiteral("Blood under the outer lining of the brain.")};
        QVERIFY(codes(g.check(c)).contains("anchor.not-substring"));
    }
    void patientFindingCardsAreChecked() {
        Card c = card(Kind::Finding, "S1", "acute right subdural hematoma", "Bleeding on the right; you should rest");
        c.patient = true;
        QVERIFY(codes(g.check(c)).contains("patient.advice"));
    }
    // A quote is the report's exact text for every audience: the patient view's plain words go in the
    // title or label. Each row is a card the patient view might write: with the plain words in its
    // quote it fails the anchor, and with the report's words in the quote and the plain words in the
    // title it passes.
    void patientQuotesStayExact_data() {
        QTest::addColumn<int>("kind");
        QTest::addColumn<QString>("sentence");
        QTest::addColumn<QString>("exact");
        QTest::addColumn<QString>("plain");
        QTest::newRow("finding") << int(Kind::Finding) << "S1" << "acute right subdural hematoma"
                                 << "Fresh bleeding on the right side of the brain";
        QTest::newRow("negative") << int(Kind::Negative) << "S2" << "no midline shift"
                                  << "The brain has not been pushed sideways";
        QTest::newRow("note") << int(Kind::Note) << "S4" << "The ventricles are normal in size"
                              << "The fluid spaces in the brain are a normal size";
        QTest::newRow("recommendation") << int(Kind::Recommendation) << "S8" << "Follow-up CT in 24 hours is recommended"
                                        << "Another scan in 24 hours";
    }
    void patientQuotesStayExact() {
        QFETCH(int, kind);
        QFETCH(QString, sentence);
        QFETCH(QString, exact);
        QFETCH(QString, plain);
        Card reworded = card(Kind(kind), sentence, plain, plain);
        reworded.patient = true;
        QVERIFY2(codes(g.check(reworded)).contains("anchor.not-substring"), qPrintable(codes(g.check(reworded)).join(',')));
        Card faithful = card(Kind(kind), sentence, exact, plain);
        faithful.patient = true;
        const Verdict v = g.check(faithful);
        QVERIFY2(v.passed, qPrintable(codes(v).join(',')));
        // The same card for the clinician passes too: the audience changes the title, not the quote.
        faithful.patient = false;
        QVERIFY(g.check(faithful).passed);
    }

    // 2. Coverage
    void coverage() {
        QList<Card> cards{card(Kind::Finding, "S1", "acute right subdural hematoma", "Right subdural hematoma"),
                          card(Kind::Negative, "S2", "no midline shift", "No midline shift"),
                          card(Kind::Finding, "S6", "Acute right subdural hematoma", "Right subdural hematoma"),
                          card(Kind::Negative, "S7", "No skull fracture", "No skull fracture"),
                          // Fails polarity, so it claims nothing.
                          card(Kind::Finding, "S3", "No calvarial fracture", "Calvarial fracture")};
        QList<Verdict> verdicts;
        for (const Card& c : cards) verdicts.append(g.check(c));
        QCOMPARE(g.unmapped(cards, verdicts), QStringList({"S3", "S4", "S5", "S8"}));
        const Summary s = g.summarize(cards, verdicts);
        QCOMPARE(s.verified, 4);
        QCOMPARE(s.failed, 1);
        QCOMPARE(s.unmapped, 4);

        cards << card(Kind::Negative, "S3", "No calvarial fracture", "No fracture")
              << card(Kind::Note, "S4", "The ventricles are normal in size", "Ventricles normal")
              << card(Kind::Finding, "S5", "left frontal scalp hematoma", "Left scalp hematoma")
              << card(Kind::Recommendation, "S8", "Follow-up CT in 24 hours is recommended", "Follow-up CT in 24 hours");
        verdicts.clear();
        for (const Card& c : cards) verdicts.append(g.check(c));
        QVERIFY(g.unmapped(cards, verdicts).isEmpty());
    }
    void explainersDoNotClaim() {
        Card e = card(Kind::Explainer, "S2", "midline shift");
        e.otherText = {QStringLiteral("The middle of the brain has not moved.")};
        QVERIFY(g.unmapped({e}, {g.check(e)}).contains("S2"));
    }

    // The language-pack mechanism: a pack file, loaded at run time, drives every guard.
    void testPackDrivesEveryGuard() {
        PackRegistry reg;
        reg.addFile(QFINDTESTDATA("data/id-test.json"));
        QVERIFY2(reg.errors().isEmpty(), qPrintable(reg.errors().join('\n')));
        QCOMPARE(reg.languages(), QStringList({"en", "id"}));
        const LanguagePack& id = *reg.pack("id");
        const Report r = Report::parse(QStringLiteral("TEMUAN:\n"
                                                      "Tampak perdarahan subdural kanan setebal 12 mm (seri 3, gambar 45).\n"
                                                      "Tidak tampak pergeseran garis tengah.\n"
                                                      "KESAN:\n"
                                                      "Perdarahan subdural kanan.\n"),
                                       id);
        QCOMPARE(r.sentences.size(), 3);
        QCOMPARE(r.sentences.at(2).section, Section::Impression);
        Guard gi(r, id, {{3, 1, 60}});

        Card ok = card(Kind::Finding, "S1", "perdarahan subdural kanan setebal 12 mm", "Perdarahan subdural kanan 12 mm");
        ok.series = 3;
        ok.image = 45;
        QVERIFY2(gi.check(ok).passed, qPrintable(codes(gi.check(ok)).join(',')));

        QVERIFY(codes(gi.check(card(Kind::Finding, "S1", "perdarahan subdural kiri"))).contains("anchor.not-substring"));
        QVERIFY(codes(gi.check(card(Kind::Finding, "S2", "Tidak tampak pergeseran garis tengah", "Pergeseran garis tengah")))
                    .contains("polarity.negated-quote"));
        QVERIFY(gi.check(card(Kind::Negative, "S2", "Tidak tampak pergeseran garis tengah", "Tidak ada pergeseran")).passed);
        QVERIFY(codes(gi.check(card(Kind::Finding, "S1", "perdarahan subdural kanan", "Perdarahan subdural kiri")))
                    .contains("laterality.mismatch"));
        QVERIFY(codes(gi.check(card(Kind::Finding, "S1", "perdarahan subdural kanan setebal 12 mm", "Perdarahan 21 mm")))
                    .contains("numbers.not-in-quote"));
        Card wrongImage = ok;
        wrongImage.image = 46;
        QVERIFY(codes(gi.check(wrongImage)).contains("reference.not-cited"));
        Card advice = card(Kind::Explainer, "S1", "perdarahan subdural");
        advice.otherText = {QStringLiteral("Anda harus segera ke rumah sakit.")};
        advice.patient = true;
        QVERIFY(codes(gi.check(advice)).contains("patient.advice"));
        QCOMPARE(id.patientFooter, QStringLiteral("Diskusikan laporan ini dengan dokter Anda."));

        QList<Card> claims{ok, card(Kind::Negative, "S2", "Tidak tampak pergeseran garis tengah")};
        QList<Verdict> vs{gi.check(claims.at(0)), gi.check(claims.at(1))};
        QCOMPARE(gi.unmapped(claims, vs), QStringList({"S3"}));
    }

    // Patient text in another installed language is checked with that language's rules.
    void patientTextInAnotherLanguage() {
        PackRegistry reg;
        reg.addFile(QFINDTESTDATA("data/id-test.json"));
        Card c = card(Kind::Explainer, "S1", "subdural hematoma");
        c.patient = true;
        c.otherText = {QStringLiteral("Ada darah di sisi kanan otak.")};
        QVERIFY(g.check(c, reg.pack("id")).passed);
        c.otherText = {QStringLiteral("Ada darah di sisi kiri otak.")};
        QVERIFY(codes(g.check(c, reg.pack("id"))).contains("laterality.mismatch"));
        c.otherText = {QStringLiteral("Anda harus minum obat.")};
        const QStringList cs = codes(g.check(c, reg.pack("id")));
        QVERIFY(cs.contains("patient.advice"));
        QVERIFY(cs.contains("patient.medication"));
    }

    void brokenPacksAreRejected() {
        QString error;
        QVERIFY(!LanguagePack::fromJson("{", &error).isValid());
        QVERIFY(!LanguagePack::fromJson(R"({"lang":"xx"})", &error).isValid());
        QVERIFY(error.contains("findings"));
    }
};

QTEST_GUILESS_MAIN(TestGuard)
#include "tst_guard.moc"
