// SPDX-License-Identifier: MIT
// From the parsed program to guard verdicts: every card component in the tree becomes a
// guard::Card, and anything in the rail that is not a report card is flagged, never trusted.
#pragma once

#include <QList>
#include <QString>

#include "guard/guard.h"

namespace openui {
struct Element;
}

namespace btr {
struct LanguagePack;

namespace cards {

struct Assessed {
    guard::Card card;
    guard::Verdict verdict;
    QString component;    // "FindingCard", ...
    QString statementId;  // the openui statement, the key delegates look their verdict up by
    bool partial = false;  // still streaming: shown as "checking"
    QString window;       // FindingCard: the window it asks for
    QString location;     // FindingCard: where, in words
};

struct Assessment {
    QList<Assessed> cards;
    guard::Summary summary;  // complete cards only
    [[nodiscard]] const Assessed* byStatement(const QString& id) const;
    [[nodiscard]] const Assessed* byCardId(const QString& id) const;
};

/// Walks `root` and checks every card. `patient`: the cards are written for the patient (the
/// patient-language rules apply to all of them). `textPack`: the language of the card text.
/// `final`: the stream has ended, so checks across cards run too (a FindingCard whose quote also
/// negates something needs a NegativeChip showing that negative).
Assessment assess(const openui::Element& root, const guard::Guard& guard, bool patient = false,
                  const LanguagePack* textPack = nullptr, bool final = true);

/// Components the rail may hold besides cards (containers and app-written parts).
const QStringList& structuralComponents();

}  // namespace cards
}  // namespace btr
