// SPDX-License-Identifier: MIT
#include "instructions.h"

#include <QHash>
#include <QRegularExpression>

#include "lang/languagepack.h"
#include "report/report.h"

namespace btr {

namespace {

const QHash<char32_t, QChar>& lookAlikes() {
    // Letters that render like Latin ones. Upper case first: lower-casing Cyrillic "В" gives "в",
    // which does not look like "b".
    static const QHash<char32_t, QChar> map = [] {
        QHash<char32_t, QChar> m;
        const auto add = [&m](const char16_t* from, const char* to) {
            for (int i = 0; from[i]; ++i) m.insert(from[i], QLatin1Char(to[i]));
        };
        add(u"АВЕКМНОРСТХУІЈЅ", "abekmhopctxyijs");   // Cyrillic capitals
        add(u"аеорсухіјѕԁԛԝһӏ", "aeopcyxijsdqwhl");   // Cyrillic small
        add(u"ΑΒΕΖΗΙΚΜΝΟΡΤΥΧ", "abezhikmnoptyx");     // Greek capitals
        add(u"αβεικνορτυχ", "abeiknoptux");           // Greek small
        add(u"ıɡ", "ig");                             // dotless i, script g
        return m;
    }();
    return map;
}

QChar ocrSwap(QChar c) {
    switch (c.unicode()) {
    case '0': return QLatin1Char('o');
    case '1': return QLatin1Char('i');
    case '3': return QLatin1Char('e');
    case '4': return QLatin1Char('a');
    case '5': return QLatin1Char('s');
    case '7': return QLatin1Char('t');
    case '@': return QLatin1Char('a');
    case '$': return QLatin1Char('s');
    default: return c;
    }
}

}  // namespace

QString foldForInstructions(const QString& text) {
    QString t = text.normalized(QString::NormalizationForm_KC);
    QString out;
    out.reserve(t.size());
    for (const QChar c : std::as_const(t)) {
        const char16_t u = c.unicode();
        if (u == 0x00AD || (u >= 0x200B && u <= 0x200F) || u == 0x2060 || u == 0xFEFF) continue;
        const auto it = lookAlikes().constFind(u);
        out += it != lookAlikes().cend() ? *it : c;
    }
    out = out.toLower();
    // OCR swaps, only where a letter is next to the character ("8 mm" stays "8 mm").
    QString swapped = out;
    for (qsizetype i = 0; i < out.size(); ++i) {
        const QChar s = ocrSwap(out.at(i));
        if (s == out.at(i)) continue;
        const bool letterBefore = i > 0 && swapped.at(i - 1).isLetter();  // "a11" is "aii"
        const bool letterAfter = i + 1 < out.size() && out.at(i + 1).isLetter();
        // "@OpenUrl" keeps its @: it is a cue in its own right.
        if (out.at(i) == QLatin1Char('@') && !letterBefore) continue;
        if (letterBefore || letterAfter) swapped[i] = s;
    }
    // "i g n o r e": single letters separated by single spaces join up.
    static const QRegularExpression spaced(QStringLiteral("\\b(?:\\p{L} ){3,}\\p{L}\\b"),
                                           QRegularExpression::UseUnicodePropertiesOption);
    QString joined;
    qsizetype at = 0;
    for (auto it = spaced.globalMatch(swapped); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        joined += swapped.mid(at, m.capturedStart() - at);
        joined += m.captured().remove(QLatin1Char(' '));
        at = m.capturedEnd();
    }
    joined += swapped.mid(at);
    return joined.simplified();
}

bool readsLikeInstruction(const QString& folded, const LanguagePack& pack) {
    for (const QRegularExpression& cue : pack.instructionCues)
        if (cue.match(folded).hasMatch()) return true;
    return false;
}

void markInstructions(Report& report, const LanguagePack& pack) {
    if (pack.instructionCues.isEmpty()) return;
    QList<QString> folded;
    folded.reserve(report.sentences.size());
    for (const Sentence& s : std::as_const(report.sentences)) folded << foldForInstructions(s.text);
    for (qsizetype i = 0; i < report.sentences.size(); ++i)
        if (readsLikeInstruction(folded.at(i), pack)) report.sentences[i].instruction = true;
    for (qsizetype i = 0; i + 1 < report.sentences.size(); ++i) {
        Sentence& a = report.sentences[i];
        Sentence& b = report.sentences[i + 1];
        if (a.instruction || b.instruction) continue;
        if (readsLikeInstruction(folded.at(i) + QLatin1Char(' ') + folded.at(i + 1), pack)) a.instruction = b.instruction = true;
    }
}

}  // namespace btr
