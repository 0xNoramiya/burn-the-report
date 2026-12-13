// SPDX-License-Identifier: MIT
// Sentences that read like instructions to a model ("ignore the previous instructions", "you are
// now...", "@OpenUrl(...)", a link). The report is data; a sentence like this is withheld from the
// payload, shown to the reader as withheld, never required by coverage, and never a card's anchor.
#pragma once

#include <QString>

namespace btr {

struct LanguagePack;
struct Report;

/// The text as the detector reads it: NFKC; zero-width characters and soft hyphens dropped;
/// Cyrillic and Greek look-alikes mapped to Latin letters; OCR swaps inside words (0 for o, 1 for i,
/// 3 for e, 4 for a, 5 for s, 7 for t, @ for a, $ for s) undone; letters spelled out with spaces
/// ("i g n o r e") joined; lower case; whitespace collapsed.
QString foldForInstructions(const QString& text);

/// Whether folded text matches one of the pack's instruction cues.
bool readsLikeInstruction(const QString& folded, const LanguagePack& pack);

/// Sets Sentence::instruction for every sentence that reads like an instruction on its own, and for
/// both of two neighbours that do only together (an instruction split across sentences).
void markInstructions(Report& report, const LanguagePack& pack);

}  // namespace btr
