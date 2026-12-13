// SPDX-License-Identifier: MIT
#include "text.h"

#include <QHash>

#include <QRegularExpression>

namespace btr::text {

QString normalize(const QString& s) {
    const QString nfc = s.normalized(QString::NormalizationForm_C);
    QString out;
    out.reserve(nfc.size());
    bool space = false;
    for (const QChar c : nfc) {
        if (c.isSpace() || c == QChar(0x200B) || c == QChar(0xFEFF)) {
            space = true;
            continue;
        }
        if (space && !out.isEmpty()) out += QLatin1Char(' ');
        space = false;
        out += c;
    }
    return out;
}

namespace {
bool isWordChar(QChar c) { return c.isLetterOrNumber() || c.category() == QChar::Mark_NonSpacing; }
}  // namespace

QList<Token> tokenize(const QString& s) {
    QList<Token> out;
    const qsizetype n = s.size();
    qsizetype i = 0;
    while (i < n) {
        const QChar c = s.at(i);
        if (c == QLatin1Char('%')) {
            out.append({QStringLiteral("%"), QStringLiteral("%"), i, i + 1, false});
            ++i;
            continue;
        }
        if (!isWordChar(c)) {
            ++i;
            continue;
        }
        const qsizetype start = i;
        if (c.isDigit()) {
            // A number: digits, then optionally [.,] digits (once), then thousands groups.
            while (i < n && s.at(i).isDigit()) ++i;
            while (i + 1 < n && (s.at(i) == QLatin1Char('.') || s.at(i) == QLatin1Char(',')) && s.at(i + 1).isDigit()) {
                ++i;
                while (i < n && s.at(i).isDigit()) ++i;
            }
            if (i < n && s.at(i).isLetter()) {
                // "12mm": the number, then the unit as its own token.
                const QString num = s.mid(start, i - start);
                out.append({num, num, start, i, true});
                continue;
            }
            const QString num = s.mid(start, i - start);
            out.append({num, num, start, i, true});
            continue;
        }
        while (i < n) {
            const QChar d = s.at(i);
            if (isWordChar(d)) {
                ++i;
                continue;
            }
            const bool inner = (d == QLatin1Char('\'') || d == QChar(0x2019) || d == QLatin1Char('-')) && i + 1 < n &&
                               isWordChar(s.at(i + 1)) && i > start;
            if (!inner) break;
            ++i;
        }
        const QString w = s.mid(start, i - start);
        out.append({w, w.toLower().normalized(QString::NormalizationForm_C), start, i, false});
    }
    return out;
}

QList<QPair<int, int>> findPhrase(const QList<Token>& tokens, const QString& phrase) {
    QList<QPair<int, int>> hits;
    const QList<Token> p = tokenize(phrase);
    if (p.isEmpty()) return hits;
    for (int i = 0; i + p.size() <= tokens.size(); ++i) {
        bool ok = true;
        for (int k = 0; k < p.size() && ok; ++k) ok = tokens.at(i + k).lower == p.at(k).lower;
        if (ok) hits.append({i, i + static_cast<int>(p.size()) - 1});
    }
    return hits;
}

QList<QPair<int, int>> findPhrase(const QList<Token>& tokens, const QStringList& words) {
    QList<QPair<int, int>> hits;
    const qsizetype n = words.size();
    if (n == 0) return hits;
    for (qsizetype i = 0; i + n <= tokens.size(); ++i) {
        bool ok = true;
        for (qsizetype k = 0; k < n && ok; ++k) ok = tokens.at(i + k).lower == words.at(k);
        if (ok) hits.append({int(i), int(i + n - 1)});
    }
    return hits;
}

QRegularExpression regex(const QString& pattern, QRegularExpression::PatternOptions options) {
    thread_local QHash<QString, QRegularExpression> cache;
    const QString key = QString::number(options.toInt()) + QLatin1Char('\x1f') + pattern;
    auto it = cache.find(key);
    if (it == cache.end()) {
        if (cache.size() > 1024) cache.clear();  // patterns come from a few packs; this never fills
        it = cache.insert(key, QRegularExpression(pattern, options));
        it->optimize();
    }
    return *it;
}

bool containsAny(const QString& s, const QStringList& phrases, QString* which) {
    const QList<Token> t = tokenize(s);
    for (const QString& p : phrases)
        if (!findPhrase(t, p).isEmpty()) {
            if (which) *which = p;
            return true;
        }
    return false;
}

bool parseNumber(const QString& token, double* value) {
    static const QRegularExpression thousands(QStringLiteral("^\\d{1,3}(,\\d{3})+$"));
    QString t = token;
    if (thousands.match(t).hasMatch())
        t.remove(QLatin1Char(','));
    else
        t.replace(QLatin1Char(','), QLatin1Char('.'));
    bool ok = false;
    const double v = t.toDouble(&ok);
    if (ok && value) *value = v;
    return ok;
}

}  // namespace btr::text
