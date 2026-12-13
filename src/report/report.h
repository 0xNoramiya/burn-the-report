// SPDX-License-Identifier: MIT
// A report as sections and sentences with stable ids and character offsets.
#pragma once

#include <QList>
#include <QString>

#include "../lang/languagepack.h"

namespace btr {

struct Sentence {
    QString id;  // S1, S2, ... in document order
    Section section = Section::Findings;
    qsizetype start = 0, end = 0;  // [start, end) in Report::source
    QString text;                  // source.mid(start, end - start)
    QString outbound;              // what the model sees: `text` with redactions applied (see deid/)
    bool instruction = false;      // reads like an instruction to a model: withheld (instructions.h)
};

struct SectionSpan {
    Section section;
    QString header;                // as written, empty for the preamble
    qsizetype start = 0, end = 0;  // body, after the header
};

struct Report {
    QString source;  // the confirmed transcription, with \n line ends
    QList<SectionSpan> sections;
    QList<Sentence> sentences;
    bool hasFindingsHeader = false, hasImpressionHeader = false;

    /// Splits `text` into sections and sentences with `pack`'s rules. Line ends become \n first.
    static Report parse(const QString& text, const LanguagePack& pack);

    [[nodiscard]] const Sentence* sentence(const QString& id) const;
    /// The sentences that must be claimed by a card: Findings and Impression.
    [[nodiscard]] QList<const Sentence*> covered() const;
};

/// True for sentences the coverage check counts.
bool isCovered(Section s);

}  // namespace btr
