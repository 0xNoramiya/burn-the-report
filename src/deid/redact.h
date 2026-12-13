// SPDX-License-Identifier: MIT
// Report redaction: finds identifiers so the user can confirm them before anything leaves.
#pragma once

#include <QList>
#include <QString>

#include "../lang/languagepack.h"
#include "../report/report.h"

namespace btr::deid {

struct Span {
    qsizetype start = 0, end = 0;  // [start, end) in the report source
    QString type;                  // name, mrn, accession, account, insurance, national-id, digits,
                                   // phone, email, date, address, physician
    bool redact = true;            // the user's decision; on by default
    bool needsDecision = false;    // flagged rather than certain (a long digit run with no label)
    [[nodiscard]] QString placeholder() const;  // "[NAME]", "[MRN]", ...
};

/// Every identifier in `text` the pack's rules find, sorted and not overlapping.
QList<Span> find(const QString& text, const LanguagePack& pack);

/// `text` with every span whose `redact` is set replaced by its placeholder.
QString apply(const QString& text, const QList<Span>& spans);

/// Sets each sentence's `outbound` text: the sentence with the spans inside it applied.
void applyToReport(Report& report, const QList<Span>& spans);

}  // namespace btr::deid
