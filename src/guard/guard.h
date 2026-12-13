// SPDX-License-Identifier: MIT
// The guard: checks every model-written card against the report it claims to come from.
// No Qt GUI dependency; QtCore only for strings and Unicode normalization.
#pragma once

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>
#include <optional>

#include "../lang/languagepack.h"
#include "../report/report.h"

namespace btr::guard {

enum class Kind {
    Finding,         // FindingCard, or a finding inside Impression
    Negative,        // NegativeChip, or a negative inside Impression
    Recommendation,  // Recommendation
    Note,            // Note: the sentence is technique or other, claimed but not a finding
    Explainer,       // Explainer: plain-language text about a term in a sentence
};
QString kindName(Kind k);

enum class Check { Anchor, Polarity, Laterality, Numbers, Reference, PatientLanguage };
QString checkName(Check c);

struct Card {
    QString id;
    Kind kind = Kind::Finding;
    QString sentenceId;
    QString quote;  // Explainer: the term
    QString title;  // the headline the model wrote (FindingCard title, chip label, ...)
    QStringList otherText;  // every other model-written string shown with the card (location, text, ...)
    std::optional<int> series, image;
    /// The sentence whose citation series/image come from, when it isn't sentenceId (an Impression
    /// card pointing where its Findings sentence cites the same finding).
    QString citedIn;
    bool patient = false;  // written for the patient audience: the patient-language rules apply
};

struct Problem {
    Check check;
    QString code;     // stable, for tests and logs: "anchor.not-substring", "polarity.flipped", ...
    QString message;  // for the guard sheet
};

struct Verdict {
    QString cardId;
    bool passed = false;
    QList<Problem> problems;
    bool locationSpecified = false;  // the card has a series (and image) the report cites
};

/// One series as the study has it: number, image number range and, when known, every number in it
/// (series can skip numbers).
struct SeriesInfo {
    int number = 0;
    int firstImage = 0, lastImage = 0;
    QList<int> images;
};

/// Where a sentence points: "series 3, image 45", "Se 4 Im 20-24", "(image 12)".
struct Citation {
    std::optional<int> series;
    std::optional<int> imageFrom, imageTo;
};
QList<Citation> citations(const QString& sentence, const LanguagePack& pack);

/// What a stretch of text negates, NegEx style, with the scope held to the clause.
struct Polarity {
    QList<QString> words;    // lower-case content tokens, in order
    QList<bool> negated;     // per content token
    QList<qsizetype> starts;  // per content token: where it starts in the normalized text
    QList<int> clauses;       // per content token: its clause, counted from 0 (";", ".", ":" and brackets end one)
    bool cue = false;        // a negation cue with a non-empty scope occurs
    [[nodiscard]] bool anyNegated() const { return negated.contains(true); }
    [[nodiscard]] bool allNegated() const { return !negated.isEmpty() && !negated.contains(false); }
};
Polarity polarity(const QString& text, const LanguagePack& pack);
/// The polarity of `quote` as it reads inside `sentence`: "or fracture" quoted from "No hemorrhage
/// or fracture." is negated. Both are normalized; `quote` must occur in `sentence` (case ignored),
/// else it is judged alone.
Polarity polarityIn(const QString& sentence, const QString& quote, const LanguagePack& pack);
/// The quote states that something is normal ("is preserved", "None").
bool statesNormal(const QString& quote, const LanguagePack& pack);

struct Summary {
    int verified = 0, failed = 0, unmapped = 0;
    QStringList unmappedSentences;
    QList<Verdict> failures;
};

class Guard {
public:
    /// `reportPack` is the report's language. `series` is the study's series index; empty when no
    /// study is loaded, and then every cited series fails the reference check.
    Guard(const Report& report, const LanguagePack& reportPack, QList<SeriesInfo> series = {});

    /// Checks one card. `textPack` is the language the card's own text is written in (the patient
    /// language), defaulting to the report's.
    [[nodiscard]] Verdict check(const Card& card, const LanguagePack* textPack = nullptr) const;

    /// The covered sentences (Findings and Impression) that no passing card claims.
    [[nodiscard]] QStringList unmapped(const QList<Card>& cards, const QList<Verdict>& verdicts) const;

    [[nodiscard]] Summary summarize(const QList<Card>& cards, const QList<Verdict>& verdicts) const;

    [[nodiscard]] const Report& report() const { return report_; }
    [[nodiscard]] const LanguagePack& pack() const { return pack_; }

private:
    const Report& report_;
    const LanguagePack& pack_;
    /// The pack with its normal words ("patent", "preserved") read as negations after what they
    /// describe, as the pack's "is normal" already is: "The cisterns are patent" says the cisterns show
    /// nothing abnormal. Used for negative chips with a normal-style label.
    LanguagePack normalPack_;
    QList<SeriesInfo> series_;
};

}  // namespace btr::guard
