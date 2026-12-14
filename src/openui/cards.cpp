// SPDX-License-Identifier: MIT
#include "cards.h"

#include <QCoreApplication>
#include <cmath>

#include "openui/value.hpp"

namespace btr::cards {

using guard::Card;
using guard::Kind;
using guard::Problem;

const QStringList& structuralComponents() {
    static const QStringList names{QStringLiteral("Workspace"), QStringLiteral("StudyViewport"),
                                   QStringLiteral("ReportPane"), QStringLiteral("SeriesStrip"),
                                   QStringLiteral("Impression"), QStringLiteral("Findings"),
                                   QStringLiteral("Negatives")};
    return names;
}

const Assessed* Assessment::byStatement(const QString& id) const {
    for (const Assessed& a : cards)
        if (a.statementId == id) return &a;
    return nullptr;
}

const Assessed* Assessment::byCardId(const QString& id) const {
    for (const Assessed& a : cards)
        if (a.card.id == id) return &a;
    return nullptr;
}

namespace {

const QStringList kCards{QStringLiteral("FindingCard"), QStringLiteral("NegativeChip"),
                         QStringLiteral("Recommendation"), QStringLiteral("Note"), QStringLiteral("Term"),
                         QStringLiteral("Explainer")};

struct Walker {
    const guard::Guard& guard;
    bool patient;
    const LanguagePack* textPack;
    QList<Assessed> out;
    QList<QList<Problem>> structural;  // per card, problems found while reading it
    int anonymous = 0;

    /// A prop the model must write as a literal. Anything else (a $variable, an expression) is
    /// reported: the guard checks text, not what text might later evaluate to.
    QString text(const openui::Element& e, const char* prop, QList<Problem>* problems) const {
        const openui::Value& v = e.props.get(prop);
        if (v.isNullish()) return {};
        if (v.isString()) return QString::fromStdString(v.asString());
        if (v.isNumber()) return QString::number(v.asNumber());
        problems->append({guard::Check::Anchor, QStringLiteral("card.not-literal"),
                          QCoreApplication::translate("btr::cards", "%1 must be written out, not computed.").arg(QLatin1String(prop))});
        return {};
    }
    std::optional<int> number(const openui::Element& e, const char* prop, QList<Problem>* problems) const {
        const openui::Value& v = e.props.get(prop);
        if (v.isNullish()) return std::nullopt;
        if (v.isNumber() && std::isfinite(v.asNumber()) && v.asNumber() == std::floor(v.asNumber()))
            return int(v.asNumber());
        problems->append({guard::Check::Reference, QStringLiteral("card.not-literal"),
                          QCoreApplication::translate("btr::cards", "%1 must be a whole number written out.").arg(QLatin1String(prop))});
        return std::nullopt;
    }

    void visit(const openui::Value& v) {
        if (v.isElement()) {
            element(v.asElement());
        } else if (v.isArray()) {
            for (const openui::Value& x : v.asArray()) visit(x);
        }
    }

    void element(const openui::Element& e) {
        const QString type = QString::fromStdString(e.typeName);
        if (structuralComponents().contains(type)) {
            for (const auto& [k, v] : e.props.entries()) visit(v);
            return;
        }
        Assessed a;
        a.component = type;
        a.partial = e.partial;
        a.statementId = e.statementId ? QString::fromStdString(*e.statementId)
                                      : QStringLiteral("#%1").arg(++anonymous);
        QList<Problem> problems;
        Card& c = a.card;
        c.patient = patient;
        if (type == QLatin1String("FindingCard")) {
            c.kind = Kind::Finding;
            c.id = text(e, "id", &problems);
            c.title = text(e, "title", &problems);
            c.sentenceId = text(e, "sentence", &problems);
            c.quote = text(e, "quote", &problems);
            a.location = text(e, "location", &problems);
            if (!a.location.isEmpty()) c.otherText << a.location;
            c.series = number(e, "series", &problems);
            c.image = number(e, "image", &problems);
            a.window = text(e, "window", &problems);
            c.citedIn = text(e, "citedIn", &problems);
        } else if (type == QLatin1String("NegativeChip")) {
            c.kind = Kind::Negative;
            c.sentenceId = text(e, "sentence", &problems);
            c.quote = text(e, "quote", &problems);
            c.title = text(e, "label", &problems);
        } else if (type == QLatin1String("Recommendation")) {
            c.kind = Kind::Recommendation;
            c.sentenceId = text(e, "sentence", &problems);
            c.quote = text(e, "quote", &problems);
            c.title = text(e, "label", &problems);
        } else if (type == QLatin1String("Note")) {
            c.kind = Kind::Note;
            c.sentenceId = text(e, "sentence", &problems);
            c.quote = text(e, "quote", &problems);
            c.title = text(e, "label", &problems);
        } else if (type == QLatin1String("Term")) {
            // A term claims nothing; it must still be in its sentence.
            c.kind = Kind::Explainer;
            c.sentenceId = text(e, "sentence", &problems);
            c.quote = text(e, "term", &problems);
        } else if (type == QLatin1String("Explainer")) {
            c.kind = Kind::Explainer;
            c.sentenceId = text(e, "sentence", &problems);
            c.quote = text(e, "term", &problems);
            const QString t = text(e, "text", &problems);
            if (!t.isEmpty()) c.otherText << t;
        } else if (type == QLatin1String("PinPrompt")) {
            // Checked once every card is known (below).
            c.kind = Kind::Explainer;
            c.id = text(e, "cardId", &problems);
        } else {
            problems.append({guard::Check::Anchor, QStringLiteral("card.not-a-report-card"),
                             QCoreApplication::translate("btr::cards", "%1 is not a report card, so nothing in it is checked.").arg(type)});
        }
        if (c.id.isEmpty() && type != QLatin1String("PinPrompt")) c.id = a.statementId;
        out.append(a);
        structural.append(problems);
        if (type == QLatin1String("FindingCard")) visit(e.props.get("terms"));
    }
};

}  // namespace

namespace {

/// The negated content words of a quote, lower case.
/// The content words `quote` negates, read inside its sentence.
QSet<QString> negatedWords(const QString& sentence, const QString& quote, const LanguagePack& pack) {
    const guard::Polarity p = guard::polarityIn(sentence, quote, pack);
    QSet<QString> out;
    for (int i = 0; i < p.words.size(); ++i)
        if (p.negated.at(i)) out.insert(p.words.at(i));
    return out;
}

QSet<QString> contentWords(const QString& quote, const LanguagePack& pack) {
    const guard::Polarity p = guard::polarity(quote, pack);
    return QSet<QString>(p.words.cbegin(), p.words.cend());
}

}  // namespace

Assessment assess(const openui::Element& root, const guard::Guard& guard, bool patient, const LanguagePack* textPack,
                  bool final) {
    Walker w{guard, patient, textPack, {}, {}, 0};
    w.element(root);
    Assessment result;
    QList<Card> claims;
    QList<guard::Verdict> verdicts;
    QSet<QString> ids;
    QList<int> claimOf(w.out.size(), -1);  // index in claims/verdicts, per card
    for (int i = 0; i < w.out.size(); ++i) {
        Assessed& a = w.out[i];
        if (a.component == QLatin1String("PinPrompt")) {
            a.verdict.cardId = a.card.id;
            const Assessed* target = nullptr;
            for (const Assessed& b : w.out)
                if (b.component == QLatin1String("FindingCard") && b.card.id == a.card.id) target = &b;
            if (!target)
                a.verdict.problems.append({guard::Check::Reference, QStringLiteral("pin.unknown-card"),
                                           QCoreApplication::translate("btr::cards", "There is no finding card %1.").arg(a.card.id)});
            else if (target->card.series)
                a.verdict.problems.append({guard::Check::Reference, QStringLiteral("pin.already-located"),
                                           QCoreApplication::translate("btr::cards", "%1 already has a location from the report.").arg(a.card.id)});
        } else if (kCards.contains(a.component)) {
            a.verdict = guard.check(a.card, textPack);
        }
        a.verdict.problems += w.structural.at(i);
        if (a.component == QLatin1String("FindingCard")) {
            if (ids.contains(a.card.id))
                a.verdict.problems.append({guard::Check::Anchor, QStringLiteral("card.duplicate-id"),
                                           QCoreApplication::translate("btr::cards", "Two cards share the id %1.").arg(a.card.id)});
            ids.insert(a.card.id);
        }
        a.verdict.cardId = a.card.id;
        a.verdict.passed = a.verdict.problems.isEmpty();
        if (!a.partial) {
            claimOf[i] = int(claims.size());
            claims.append(a.card);
            verdicts.append(a.verdict);
        }
    }
    // Nothing dropped, across cards: when a FindingCard quotes "A" from "A without B", B is shown by
    // its own quote or by a negative chip in the rail. A card shows its quote, so a quote that keeps
    // "without B" drops nothing. Checked at the end, when every chip has arrived.
    if (final) {
        QSet<QString> shown;  // words a passing chip shows absent
        for (const Assessed& a : std::as_const(w.out))
            if (a.component == QLatin1String("NegativeChip") && a.verdict.passed && !a.partial)
                if (const Sentence* s = guard.report().sentence(a.card.sentenceId))
                    shown += negatedWords(s->outbound, a.card.quote, guard.pack());
        for (int i = 0; i < w.out.size(); ++i) {
            Assessed& a = w.out[i];
            if (a.component != QLatin1String("FindingCard") || a.partial || !a.verdict.passed) continue;
            const Sentence* s = guard.report().sentence(a.card.sentenceId);
            if (!s) continue;
            QSet<QString> dropped = negatedWords(s->outbound, s->outbound, guard.pack());
            dropped -= contentWords(a.card.quote, guard.pack());
            dropped -= shown;
            if (dropped.isEmpty()) continue;
            QStringList words(dropped.begin(), dropped.end());
            words.sort();
            a.verdict.problems.append({guard::Check::Polarity, QStringLiteral("polarity.negative-not-shown"),
                                       QCoreApplication::translate("btr::cards", "The sentence also says \"%1\" is absent; the quote leaves "
                                                      "it out and no negative chip shows it.")
                                           .arg(words.join(QLatin1Char(' ')))});
            a.verdict.passed = false;
            verdicts[claimOf.at(i)] = a.verdict;
        }
    }
    result.cards = w.out;
    result.summary = guard.summarize(claims, verdicts);
    return result;
}

}  // namespace btr::cards
