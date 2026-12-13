// SPDX-License-Identifier: MIT
#include "guard.h"

#include <QCoreApplication>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

#include "../common/text.h"

namespace btr::guard {

QString kindName(Kind k) {
    switch (k) {
        case Kind::Finding: return QStringLiteral("finding");
        case Kind::Negative: return QStringLiteral("negative");
        case Kind::Recommendation: return QStringLiteral("recommendation");
        case Kind::Note: return QStringLiteral("note");
        case Kind::Explainer: return QStringLiteral("explainer");
    }
    return {};
}

QString checkName(Check c) {
    switch (c) {
        case Check::Anchor: return QStringLiteral("anchor");
        case Check::Polarity: return QStringLiteral("polarity");
        case Check::Laterality: return QStringLiteral("laterality");
        case Check::Numbers: return QStringLiteral("numbers");
        case Check::Reference: return QStringLiteral("reference");
        case Check::PatientLanguage: return QStringLiteral("patient-language");
    }
    return {};
}

// ── Citations ──────────────────────────────────────────────────────────────────────────────────

QList<Citation> citations(const QString& sentence, const LanguagePack& pack) {
    struct Mention {
        qsizetype at;
        bool series;
        int from, to;
    };
    QList<Mention> mentions;
    auto scan = [&](const QStringList& labels, bool series) {
        for (const QString& label : labels) {
            const QRegularExpression& re = text::regex(
                QStringLiteral("(?<![\\w])%1\\.?\\s*[:#]?\\s*(\\d{1,5})(?:\\s*(?:-|–|to)\\s*(\\d{1,5}))?(?!\\d)")
                    .arg(QRegularExpression::escape(label)),
                QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
            auto it = re.globalMatch(sentence);
            while (it.hasNext()) {
                const QRegularExpressionMatch m = it.next();
                const int a = m.captured(1).toInt();
                const int b = m.captured(2).isEmpty() ? a : m.captured(2).toInt();
                bool dup = false;
                for (const Mention& x : std::as_const(mentions)) dup |= x.at == m.capturedStart(0);
                if (!dup) mentions.append({m.capturedStart(0), series, std::min(a, b), std::max(a, b)});
            }
        }
    };
    scan(pack.seriesLabels, true);
    scan(pack.imageLabels, false);
    std::sort(mentions.begin(), mentions.end(), [](const Mention& x, const Mention& y) { return x.at < y.at; });

    QList<Citation> out;
    QSet<int> seriesUsed;
    for (int i = 0; i < mentions.size(); ++i) {
        const Mention& m = mentions.at(i);
        if (m.series) continue;
        // The image's series: the nearest series mention before it, else the next one after it.
        std::optional<int> series;
        for (int k = i - 1; k >= 0 && !series; --k)
            if (mentions.at(k).series) series = mentions.at(k).from;
        for (int k = i + 1; k < mentions.size() && !series; ++k)
            if (mentions.at(k).series) series = mentions.at(k).from;
        if (series) seriesUsed.insert(*series);
        out.append({series, m.from, m.to});
    }
    for (const Mention& m : std::as_const(mentions))
        if (m.series && !seriesUsed.contains(m.from)) out.append({m.from, std::nullopt, std::nullopt});
    return out;
}

// ── Polarity ───────────────────────────────────────────────────────────────────────────────────

namespace {

enum Role { Plain, Pre, Post, Term, Pseudo };
struct Phrase {
    QStringList words;  // lower case, tokenized
    Role role;
};

/// The pack's negation phrases, tokenized, longest first and pseudo-negations before cues of the
/// same length, so "no change" never reads as "no". Built once per thread and pack contents.
QList<Phrase> negationPhrases(const LanguagePack& pack) {
    thread_local QHash<QString, QList<Phrase>> cache;
    const QChar sep(0x1f), group(0x1e);
    const QString key = pack.negationPseudo.join(sep) + group + pack.negationPre.join(sep) + group +
                        pack.negationPost.join(sep) + group + pack.negationTerminators.join(sep);
    const auto found = cache.constFind(key);
    if (found != cache.cend()) return *found;
    QList<Phrase> phrases;
    auto add = [&phrases](const QStringList& list, Role role) {
        for (const QString& p : list) {
            QStringList words;
            for (const text::Token& t : text::tokenize(p)) words << t.lower;
            if (!words.isEmpty()) phrases.append({words, role});
        }
    };
    add(pack.negationPseudo, Pseudo);
    add(pack.negationPre, Pre);
    add(pack.negationPost, Post);
    add(pack.negationTerminators, Term);
    std::stable_sort(phrases.begin(), phrases.end(),
                     [](const Phrase& a, const Phrase& b) { return a.words.size() > b.words.size(); });
    if (cache.size() > 64) cache.clear();
    cache.insert(key, phrases);
    return phrases;
}

}  // namespace

Polarity polarity(const QString& input, const LanguagePack& pack) {
    const QString s = text::normalize(input);
    const QList<text::Token> t = text::tokenize(s);
    const int n = static_cast<int>(t.size());

    // What separates token i-1 from token i: a hard break (clause end) or a comma.
    QList<int> gap(n, 0);  // 0 none, 1 comma, 2 hard
    for (int i = 1; i < n; ++i) {
        const QString between = s.mid(t.at(i - 1).end, t.at(i).start - t.at(i - 1).end);
        static const QRegularExpression hard(QStringLiteral("[;:.!?()\\[\\]]"));
        if (between.contains(hard))
            gap[i] = 2;
        else if (between.contains(QLatin1Char(',')))
            gap[i] = 1;
    }

    QList<Role> role(n, Plain);
    const QList<Phrase> phrases = negationPhrases(pack);
    struct Cue {
        int first, last;
        Role role;
    };
    QList<Cue> cues;
    for (const Phrase& p : phrases)
        for (const auto& [a, b] : text::findPhrase(t, p.words)) {
            bool free = true;
            for (int k = a; k <= b && free; ++k) free = role.at(k) == Plain;
            for (int k = a + 1; k <= b && free; ++k) free = gap.at(k) == 0;
            if (!free) continue;
            for (int k = a; k <= b; ++k) role[k] = p.role;
            if (p.role == Pre || p.role == Post) cues.append({a, b, p.role});
        }

    auto content = [&](int k) { return role.at(k) == Plain && !pack.stopwords.contains(t.at(k).lower); };
    QList<bool> neg(n, false);
    Polarity out;
    for (const Cue& c : std::as_const(cues)) {
        bool scoped = false;
        if (c.role == Post) {
            // Backwards to the clause start; a comma ends it too.
            for (int k = c.first - 1; k >= 0; --k) {
                if (gap.at(k + 1) != 0 || role.at(k) == Term) break;
                if (role.at(k) == Plain) {
                    neg[k] = true;
                    scoped |= content(k);
                }
            }
        }
        if (c.role == Pre || !scoped) {
            // Forwards to the clause end or a terminator; a list after a comma stays in scope.
            for (int k = c.last + 1; k < n; ++k) {
                if (gap.at(k) == 2 || role.at(k) == Term) break;
                if (role.at(k) == Plain) {
                    neg[k] = true;
                    scoped |= content(k);
                }
            }
        }
        out.cue |= scoped;
    }
    int clause = 0;
    for (int k = 0; k < n; ++k) {
        if (gap.at(k) == 2) ++clause;
        if (content(k)) {
            out.words.append(t.at(k).lower);
            out.negated.append(neg.at(k));
            out.starts.append(t.at(k).start);
            out.clauses.append(clause);
        }
    }
    return out;
}

Polarity polarityIn(const QString& sentence, const QString& quote, const LanguagePack& pack) {
    const QString s = text::normalize(sentence), q = text::normalize(quote);
    const qsizetype at = s.indexOf(q, 0, Qt::CaseInsensitive);
    if (q.isEmpty() || at < 0) return polarity(q, pack);
    const Polarity whole = polarity(s, pack);
    Polarity out;
    for (int k = 0; k < whole.words.size(); ++k)
        if (whole.starts.at(k) >= at && whole.starts.at(k) < at + q.size()) {
            out.words.append(whole.words.at(k));
            out.negated.append(whole.negated.at(k));
            out.starts.append(whole.starts.at(k) - at);
            out.clauses.append(whole.clauses.at(k));
        }
    out.cue = out.anyNegated();
    return out;
}

bool statesNormal(const QString& quote, const LanguagePack& pack) {
    const QList<text::Token> t = text::tokenize(text::normalize(quote));
    for (const QString& phrase : pack.normalWords) {
        QStringList words;
        for (const text::Token& w : text::tokenize(phrase)) words << w.lower;
        if (!words.isEmpty() && !text::findPhrase(t, words).isEmpty()) return true;
    }
    return false;
}

namespace {

QSet<Side> sides(const QString& s, const LanguagePack& pack) {
    QSet<Side> out;
    const QList<text::Token> t = text::tokenize(text::normalize(s));
    for (auto it = pack.laterality.constBegin(); it != pack.laterality.constEnd(); ++it)
        for (const QString& p : it.value())
            if (!text::findPhrase(t, p).isEmpty()) out.insert(it.key());
    return out;
}

QString sideName(Side s) {
    switch (s) {
        case Side::Right: return QStringLiteral("right");
        case Side::Left: return QStringLiteral("left");
        case Side::Bilateral: return QStringLiteral("bilateral");
    }
    return {};
}

struct Quantity {
    double value;
    QString unit;  // lower case, empty when none follows
    QString written;
};

/// Numbers (and number words) with the unit that follows them, plus bare units.
void quantities(const QString& s, const LanguagePack& pack, QList<Quantity>* nums, QStringList* bareUnits) {
    const QList<text::Token> t = text::tokenize(text::normalize(s));
    QSet<int> used;
    for (int i = 0; i < t.size(); ++i) {
        double v = 0;
        bool isNum = t.at(i).number && text::parseNumber(t.at(i).text, &v);
        if (!isNum && pack.numberWords.contains(t.at(i).lower)) {
            v = pack.numberWords.value(t.at(i).lower);
            isNum = true;
        }
        if (!isNum) continue;
        QString unit;
        if (i + 1 < t.size() && pack.units.contains(t.at(i + 1).lower)) {
            unit = t.at(i + 1).lower;
            used.insert(i + 1);
        }
        nums->append({v, unit, t.at(i).text});
    }
    for (int i = 0; i < t.size(); ++i)
        if (!used.contains(i) && !t.at(i).number && pack.units.contains(t.at(i).lower) && t.at(i).lower.size() > 1)
            bareUnits->append(t.at(i).lower);
}

bool sameValue(double a, double b) { return std::abs(a - b) < 1e-9; }

}  // namespace

// ── Guard ──────────────────────────────────────────────────────────────────────────────────────

Guard::Guard(const Report& report, const LanguagePack& reportPack, QList<SeriesInfo> series)
    : report_(report), pack_(reportPack), normalPack_(reportPack), series_(std::move(series)) {
    normalPack_.negationPost += reportPack.normalWords;
}

Verdict Guard::check(const Card& card, const LanguagePack* textPack) const {
    const LanguagePack& tp = textPack ? *textPack : pack_;
    Verdict v;
    v.cardId = card.id;
    auto fail = [&](Check c, const QString& code, const QString& msg) { v.problems.append({c, code, msg}); };

    // 1. Anchor: the quote is in the sentence, exactly, after NFC and white space; letter case aside.
    const Sentence* sentence = report_.sentence(card.sentenceId);
    const QString quote = text::normalize(card.quote);
    if (!sentence) {
        fail(Check::Anchor, QStringLiteral("anchor.no-sentence"),
             QCoreApplication::translate("btr::guard", "Sentence %1 is not in the report.").arg(card.sentenceId));
        v.passed = false;
        return v;
    }
    if (sentence->instruction) {
        fail(Check::Anchor, QStringLiteral("anchor.instruction"),
             QCoreApplication::translate("btr::guard", "%1 reads like an instruction to a model. The app withheld it; no card can stand on it.")
                 .arg(card.sentenceId));
        v.passed = false;
        return v;
    }
    const QString sent = text::normalize(sentence->outbound);
    if (quote.isEmpty()) {
        fail(Check::Anchor, QStringLiteral("anchor.empty"), QCoreApplication::translate("btr::guard", "The card quotes nothing."));
    } else if (!sent.contains(quote, Qt::CaseInsensitive)) {
        fail(Check::Anchor, QStringLiteral("anchor.not-substring"),
             QCoreApplication::translate("btr::guard", "“%1” is not in %2.").arg(card.quote.left(120), card.sentenceId));
    } else if (card.kind != Kind::Explainer) {
        bool content = false;
        for (const text::Token& tk : text::tokenize(quote))
            content |= tk.number || !pack_.stopwords.contains(tk.lower);
        if (!content)
            fail(Check::Anchor, QStringLiteral("anchor.trivial"), QCoreApplication::translate("btr::guard", "The quote has no content words."));
    }

    // The text the model wrote, and what it is checked against: the quote, or the whole sentence
    // for an Explainer.
    QStringList written = card.otherText;
    if (!card.title.isEmpty()) written.prepend(card.title);
    const QString basis = card.kind == Kind::Explainer ? sent : quote;
    const QString all = written.join(QLatin1Char('\n'));

    // 3. Polarity: nothing flipped.
    if (card.kind == Kind::Finding || card.kind == Kind::Negative) {
        const Polarity q = card.kind == Kind::Explainer ? polarity(basis, pack_) : polarityIn(sent, basis, pack_);
        // A pertinent normal ("The cisterns are patent") is a fair negative chip.
        const bool normal = card.kind == Kind::Negative && statesNormal(basis, pack_);
        if (card.kind == Kind::Finding && q.allNegated())
            fail(Check::Polarity, QStringLiteral("polarity.negated-quote"),
                 QCoreApplication::translate("btr::guard", "The report negates this; it can only be a pertinent negative."));
        if (card.kind == Kind::Negative && !q.anyNegated() && !normal)
            fail(Check::Polarity, QStringLiteral("polarity.not-negated"),
                 QCoreApplication::translate("btr::guard", "The quote negates nothing, so it can't be a pertinent negative."));
        const Polarity title = polarity(card.title, tp);
        // A finding's headline, and a chip's label that says "no" itself ("Ventricles not enlarged"),
        // are compared word by word. Any other chip label states an absence or a normal finding
        // ("No midline shift" as "Midline shift", "Ventricles normal"): each of its words must be
        // negated, or described as normal, where the quote has it.
        const bool literal = card.kind == Kind::Finding || title.anyNegated();
        // A normal-style label ("Sulci normal") says its subject shows nothing abnormal: that holds
        // when the subject's own clause negates something ("The sulci are not effaced").
        const bool normalLabel = !literal && (normal || statesNormal(card.title, tp));
        const Polarity scope = literal ? q : polarityIn(sent, basis, normalLabel ? normalPack_ : pack_);
        QSet<int> negatedClauses;
        for (int k = 0; k < scope.words.size(); ++k)
            if (scope.negated.at(k)) negatedClauses.insert(scope.clauses.at(k));
        bool flipped = false;
        QString word;
        for (int i = 0; i < title.words.size() && !flipped; ++i) {
            bool seen = false, agree = false;
            for (int k = 0; k < scope.words.size(); ++k)
                if (scope.words.at(k) == title.words.at(i)) {
                    seen = true;
                    agree |= scope.negated.at(k) == (literal ? title.negated.at(i) : true) ||
                             (normalLabel && negatedClauses.contains(scope.clauses.at(k)));
                }
            if (seen && !agree) {
                flipped = true;
                word = title.words.at(i);
            }
        }
        if (flipped)
            fail(Check::Polarity, QStringLiteral("polarity.flipped"),
                 QCoreApplication::translate("btr::guard", "“%1” has the opposite polarity in the report.").arg(word));
    }

    // 4. Laterality: every side the card names, the quote names.
    const QSet<Side> said = sides(all, tp), source = sides(basis, pack_);
    for (Side s : said)
        if (!source.contains(s))
            fail(Check::Laterality, QStringLiteral("laterality.mismatch"),
                 QCoreApplication::translate("btr::guard", "The card says %1; the report doesn't, here.").arg(sideName(s)));

    // 5. Numbers and units: each one written appears in the quote, with the same unit.
    QList<Quantity> wNums, qNums;
    QStringList wUnits, qUnits;
    quantities(all, tp, &wNums, &wUnits);
    quantities(basis, pack_, &qNums, &qUnits);
    for (const Quantity& w : std::as_const(wNums)) {
        bool ok = false;
        for (const Quantity& q : std::as_const(qNums))
            ok |= sameValue(w.value, q.value) && (w.unit.isEmpty() || w.unit == q.unit);
        if (!ok)
            fail(Check::Numbers, QStringLiteral("numbers.not-in-quote"),
                 QCoreApplication::translate("btr::guard", "“%1%2” is not in the report here.")
                     .arg(w.written, w.unit.isEmpty() ? QString() : QStringLiteral(" ") + w.unit));
    }
    for (const QString& u : std::as_const(wUnits)) {
        bool ok = qUnits.contains(u);
        for (const Quantity& q : std::as_const(qNums)) ok |= q.unit == u;
        if (!ok)
            fail(Check::Numbers, QStringLiteral("numbers.unit-not-in-quote"),
                 QCoreApplication::translate("btr::guard", "The unit “%1” is not in the report here.").arg(u));
    }

    // 6. References: a cited series exists, the image is in its range, and the sentence cites it.
    if (card.image && !card.series) {
        fail(Check::Reference, QStringLiteral("reference.image-without-series"),
             QCoreApplication::translate("btr::guard", "An image number without its series."));
    } else if (card.series) {
        const SeriesInfo* info = nullptr;
        for (const SeriesInfo& s : series_)
            if (s.number == *card.series) info = &s;
        if (!info) {
            fail(Check::Reference, QStringLiteral("reference.no-series"),
                 QCoreApplication::translate("btr::guard", "Series %1 is not in this study.").arg(*card.series));
        } else if (card.image && (*card.image < info->firstImage || *card.image > info->lastImage)) {
            fail(Check::Reference, QStringLiteral("reference.image-out-of-range"),
                 QCoreApplication::translate("btr::guard", "Series %1 has images %2 to %3, not %4.")
                     .arg(*card.series)
                     .arg(info->firstImage)
                     .arg(info->lastImage)
                     .arg(*card.image));
        } else if (card.image && !info->images.isEmpty() && !info->images.contains(*card.image)) {
            fail(Check::Reference, QStringLiteral("reference.no-image"),
                 QCoreApplication::translate("btr::guard", "Series %1 has no image %2.").arg(*card.series).arg(*card.image));
        }
        // The citation comes from the card's sentence, or from the sentence it names in citedIn, which
        // must describe the same finding: a present (not negated) content word of the quote.
        const Sentence* where = sentence;
        if (!card.citedIn.isEmpty() && card.citedIn != card.sentenceId) {
            where = report_.sentence(card.citedIn);
            if (!where) {
                fail(Check::Reference, QStringLiteral("reference.no-cited-sentence"),
                     QCoreApplication::translate("btr::guard", "There is no sentence %1.").arg(card.citedIn));
            } else {
                const Polarity a = polarity(card.quote, pack_), b = polarity(where->outbound, pack_);
                bool shared = false;
                for (int i = 0; i < a.words.size(); ++i)
                    for (int j = 0; j < b.words.size(); ++j)
                        shared |= !a.negated.at(i) && !b.negated.at(j) && a.words.at(i) == b.words.at(j);
                if (!shared)
                    fail(Check::Reference, QStringLiteral("reference.cited-other-finding"),
                         QCoreApplication::translate("btr::guard", "%1 doesn't describe the same finding as the quote.").arg(card.citedIn));
            }
        }
        bool cited = false;
        for (const Citation& c : citations(where ? where->outbound : QString(), pack_)) {
            const bool seriesOk = !c.series || *c.series == *card.series;
            if (!card.image)
                cited |= c.series && *c.series == *card.series;
            else
                cited |= seriesOk && c.imageFrom && *card.image >= *c.imageFrom && *card.image <= *c.imageTo;
        }
        if (!cited)
            fail(Check::Reference, QStringLiteral("reference.not-cited"),
                 QCoreApplication::translate("btr::guard", "The report doesn't place this sentence at series %1%2.")
                     .arg(*card.series)
                     .arg(card.image ? QCoreApplication::translate("btr::guard", ", image %1").arg(*card.image) : QString()));
        v.locationSpecified = info && cited;
    }

    // 7. Patient language: no advice, prognosis, medication or dosing.
    if (card.patient || card.kind == Kind::Explainer) {
        const std::pair<const QStringList*, const char*> flags[] = {
            {&tp.advice, "advice"}, {&tp.prognosis, "prognosis"}, {&tp.medication, "medication"}, {&tp.dosing, "dosing"}};
        for (const auto& [list, name] : flags) {
            QString which;
            if (text::containsAny(all, *list, &which))
                fail(Check::PatientLanguage, QStringLiteral("patient.%1").arg(QLatin1String(name)),
                     QCoreApplication::translate("btr::guard", "Plain-language text can't give %1 (“%2”).").arg(QLatin1String(name), which));
        }
    }

    v.passed = v.problems.isEmpty();
    return v;
}

QStringList Guard::unmapped(const QList<Card>& cards, const QList<Verdict>& verdicts) const {
    QSet<QString> claimed;
    for (int i = 0; i < cards.size() && i < verdicts.size(); ++i)
        if (verdicts.at(i).passed && cards.at(i).kind != Kind::Explainer) claimed.insert(cards.at(i).sentenceId);
    QStringList out;
    for (const Sentence* s : report_.covered())
        if (!claimed.contains(s->id)) out.append(s->id);
    return out;
}

Summary Guard::summarize(const QList<Card>& cards, const QList<Verdict>& verdicts) const {
    Summary s;
    for (const Verdict& v : verdicts) {
        if (v.passed)
            ++s.verified;
        else {
            ++s.failed;
            s.failures.append(v);
        }
    }
    s.unmappedSentences = unmapped(cards, verdicts);
    s.unmapped = static_cast<int>(s.unmappedSentences.size());
    return s;
}

}  // namespace btr::guard
