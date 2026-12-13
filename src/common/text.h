// SPDX-License-Identifier: MIT
// Text helpers shared by the report parser, the redactor and the guard.
#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace btr::text {

/// Unicode NFC, every run of white space (including no-break and other Unicode spaces) as one
/// ASCII space, trimmed. Nothing else: case, punctuation and look-alike characters are kept.
QString normalize(const QString& s);

struct Token {
    QString text;   // as written
    QString lower;  // lower case, NFC
    qsizetype start = 0, end = 0;
    bool number = false;  // digits, with an optional decimal part
};

/// Words and numbers. A word is letters, digits and inner apostrophes or hyphens ("mgy-cm",
/// "fronto-parietal"); a number is digits with an optional "." or "," decimal part. "%" is a token
/// of its own. Everything else separates tokens.
QList<Token> tokenize(const QString& s);

/// Where `phrase` (already lower case) occurs in `tokens` as whole tokens, as [first, last] token
/// indexes. Matching is case-insensitive.
QList<QPair<int, int>> findPhrase(const QList<Token>& tokens, const QString& phrase);

/// True when a phrase from `phrases` occurs in `s` as whole words.
bool containsAny(const QString& s, const QStringList& phrases, QString* which = nullptr);

/// A number as a value: "12", "12.5" and "12,5" are numbers; "1,500" is 1500.
bool parseNumber(const QString& token, double* value);

}  // namespace btr::text
