// SPDX-License-Identifier: MIT
#include "report.h"

#include "instructions.h"

#include <QRegularExpression>

#include "../common/text.h"

namespace btr {

bool isCovered(Section s) { return s == Section::Findings || s == Section::Impression; }

namespace {

struct Line {
    qsizetype start, end;  // without the \n
};

QList<Line> lines(const QString& s) {
    QList<Line> out;
    qsizetype a = 0;
    for (qsizetype i = 0; i <= s.size(); ++i)
        if (i == s.size() || s.at(i) == QLatin1Char('\n')) {
            out.append({a, i});
            a = i + 1;
        }
    return out;
}

/// "FINDINGS:", "Findings", "Impression: text". Returns the section and where the body starts
/// on this line, or false.
bool headerOf(const QString& src, const Line& l, const LanguagePack& pack, Section* section, qsizetype* bodyStart,
              QString* written) {
    const QString line = src.mid(l.start, l.end - l.start);
    static const QRegularExpression re(QStringLiteral("^\\s*([^\\W\\d_][\\w /&'-]{0,40}?)\\s*(:|-\\s|$)"),
                                       QRegularExpression::UseUnicodePropertiesOption);
    const QRegularExpressionMatch m = re.match(line);
    if (!m.hasMatch()) return false;
    const QString label = text::normalize(m.captured(1)).toLower();
    const bool colon = !m.captured(2).isEmpty();
    // Without a colon the line must be the header alone.
    if (!colon && line.trimmed().compare(m.captured(1).trimmed(), Qt::CaseInsensitive) != 0) return false;
    for (auto it = pack.sectionHeaders.constBegin(); it != pack.sectionHeaders.constEnd(); ++it)
        if (it.value().contains(label)) {
            *section = it.key();
            *bodyStart = l.start + m.capturedEnd(0);
            *written = m.captured(1).trimmed();
            return true;
        }
    return false;
}

bool isLabelLine(const QString& line, const LanguagePack& pack) {
    // "Patient: ...", "MRN 123": an identifier label opens the line.
    const QString t = text::normalize(line).toLower();
    for (auto it = pack.identifiers.constBegin(); it != pack.identifiers.constEnd(); ++it)
        for (const QString& label : it.value())
            if (t.startsWith(label) &&
                (t.size() == label.size() || !t.at(label.size()).isLetterOrNumber() || label.endsWith('.')))
                return true;
    return false;
}

bool endsWithAbbreviation(const QString& s, qsizetype dot, const LanguagePack& pack) {
    qsizetype b = dot;
    while (b > 0 && (s.at(b - 1).isLetter() || s.at(b - 1) == QLatin1Char('.'))) --b;
    const QString cand = s.mid(b, dot - b + 1).toLower();
    if (cand.size() <= 1) return false;
    return pack.abbreviations.contains(cand);
}

struct Range {
    qsizetype start, end;
};

/// Sentences in [a, b) of `src`.
QList<Range> splitSentences(const QString& src, qsizetype a, qsizetype b, const LanguagePack& pack) {
    QList<Range> out;
    qsizetype start = a;
    auto push = [&](qsizetype end) {
        qsizetype s = start, e = end;
        while (s < e && src.at(s).isSpace()) ++s;
        // A list marker at the start ("1.", "-", "•") is not part of the sentence.
        for (;;) {
            const QRegularExpressionMatch m = pack.enumerator.match(src.mid(s, e - s));
            if (!m.hasMatch() || m.capturedStart(0) != 0 || m.capturedLength(0) == 0) break;
            s += m.capturedLength(0);
        }
        while (e > s && src.at(e - 1).isSpace()) --e;
        bool content = false;
        for (qsizetype i = s; i < e && !content; ++i) content = src.at(i).isLetterOrNumber();
        if (content) out.append({s, e});
        start = end;
    };
    auto nextNonSpace = [&](qsizetype i) {
        while (i < b && (src.at(i) == QLatin1Char(' ') || src.at(i) == QLatin1Char('\t'))) ++i;
        return i;
    };
    for (qsizetype i = a; i < b; ++i) {
        const QChar c = src.at(i);
        if (c == QLatin1Char('\n')) {
            // A blank line, or a next line that opens with a list marker, ends the sentence.
            const qsizetype j = nextNonSpace(i + 1);
            const bool blank = j >= b || src.at(j) == QLatin1Char('\n');
            qsizetype lineEnd = src.indexOf(QLatin1Char('\n'), i + 1);
            if (lineEnd < 0 || lineEnd > b) lineEnd = b;
            const QString next = src.mid(i + 1, lineEnd - i - 1);
            const QRegularExpressionMatch em = pack.enumerator.match(next);
            const bool listItem = em.hasMatch() && em.capturedStart(0) == 0;
            const bool label = isLabelLine(next, pack);
            qsizetype ls = i;
            while (ls > a && src.at(ls - 1) != QLatin1Char('\n')) --ls;
            const bool labelHere = isLabelLine(src.mid(ls, i - ls), pack);
            if (blank || listItem || label || labelHere) push(i);
            continue;
        }
        if (c != QLatin1Char('.') && c != QLatin1Char('!') && c != QLatin1Char('?')) continue;
        if (c == QLatin1Char('.')) {
            // 12.5, an abbreviation, or a list marker's dot.
            if (i > a && i + 1 < b && src.at(i - 1).isDigit() && src.at(i + 1).isDigit()) continue;
            if (endsWithAbbreviation(src, i, pack)) continue;
            qsizetype ls = i;
            while (ls > a && src.at(ls - 1) != QLatin1Char('\n')) --ls;
            const QRegularExpressionMatch em = pack.enumerator.match(src.mid(ls, i - ls + 2));
            if (em.hasMatch() && em.capturedStart(0) == 0 && em.capturedEnd(0) >= i - ls + 1) continue;
        }
        qsizetype j = i + 1;
        while (j < b && QStringLiteral(".!?\"')]”’").contains(src.at(j))) ++j;
        if (j < b && !src.at(j).isSpace()) continue;  // "e.g.x", "3.x"
        const qsizetype k = nextNonSpace(j);
        if (k < b && src.at(k).isLower()) continue;  // "approx. the" style continuations
        push(j);
        i = j - 1;
    }
    push(b);
    return out;
}

}  // namespace

Report Report::parse(const QString& input, const LanguagePack& pack) {
    Report r;
    r.source = input;
    r.source.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    r.source.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    const QString& src = r.source;

    // Sections: a header line starts one, and it runs to the next header.
    SectionSpan cur{Section::Preamble, {}, 0, 0};
    for (const Line& l : lines(src)) {
        Section s;
        qsizetype body;
        QString written;
        if (headerOf(src, l, pack, &s, &body, &written)) {
            cur.end = l.start;
            r.sections.append(cur);
            cur = {s, written, body, body};
            if (s == Section::Findings) r.hasFindingsHeader = true;
            if (s == Section::Impression) r.hasImpressionHeader = true;
        }
    }
    cur.end = src.size();
    r.sections.append(cur);

    int n = 0;
    for (const SectionSpan& sec : std::as_const(r.sections)) {
        for (const Range& range : splitSentences(src, sec.start, sec.end, pack)) {
            Sentence s;
            s.id = QStringLiteral("S%1").arg(++n);
            s.section = sec.section;
            s.start = range.start;
            s.end = range.end;
            s.text = src.mid(range.start, range.end - range.start);
            s.outbound = s.text;
            // Without a Findings header, the body before the first header is the findings,
            // except lines that carry identifiers ("Patient: ...").
            if (s.section == Section::Preamble && !r.hasFindingsHeader && !isLabelLine(s.text, pack))
                s.section = Section::Findings;
            r.sentences.append(s);
        }
    }
    markInstructions(r, pack);
    return r;
}

const Sentence* Report::sentence(const QString& id) const {
    for (const Sentence& s : sentences)
        if (s.id == id) return &s;
    return nullptr;
}

QList<const Sentence*> Report::covered() const {
    QList<const Sentence*> out;
    // A withheld sentence (one that reads like an instruction to a model) is never asked for.
    for (const Sentence& s : sentences)
        if (isCovered(s.section) && !s.instruction) out.append(&s);
    return out;
}

}  // namespace btr
