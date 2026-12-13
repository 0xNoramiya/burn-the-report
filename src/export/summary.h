// SPDX-License-Identifier: MIT
// The PDF summary: verified cards only, with their exact quotes and sentence ids, key images in the
// cited window labelled the way reports cite them, pertinent negatives and the guard summary.
// Failed cards never reach this module: the caller passes only cards the guard verified.
#pragma once

#include <QDateTime>
#include <QImage>
#include <QList>
#include <QString>
#include <QStringList>

namespace btr::exporting {

struct Item {
    QString title;     // the card's headline (title or label), as verified
    QString quote;     // exact text from the report
    QString sentence;  // "S14"
    QString place;     // "Se 2 · Im 20", "location not specified", "Pinned by you: Se 2 · Im 15"
    QString window;    // "Subdural"
    QStringList explainers;  // verified Explainer texts for this card's terms ("term: text")
    int image = -1;    // index into Summary::images
};

struct KeyImage {
    QImage image;   // windowed
    QString label;  // "Se 2 · Im 20 · Subdural"
};

struct Labels {
    // Every heading the PDF prints, so the patient export prints them in its language.
    QString title = QStringLiteral("Report summary");
    QString impression = QStringLiteral("Impression");
    QString findings = QStringLiteral("Findings");
    QString negatives = QStringLiteral("Pertinent negatives");
    QString recommendations = QStringLiteral("Recommendations");
    QString other = QStringLiteral("Other statements");
    QString keyImages = QStringLiteral("Key images");
    QString sentence = QStringLiteral("Sentence");
    QString page = QStringLiteral("Page %1 of %2");
};

struct Summary {
    Labels labels;
    QString studyLine;   // "CT HEAD · 2 series" (no identifiers)
    QString guardLine;   // "16 cards verified · 0 failed · 0 unmapped sentences"
    QString audienceLine;  // "For the clinician" / "For the patient (English)"
    QList<Item> impression, findings, negatives, recommendations, other;
    QList<KeyImage> images;
    QString footer;          // the fixed footer, on every page
    QString patientClosing;  // patient exports: the language pack's closing line
    QDateTime generated;
};

/// Writes `s` as an A4 PDF. False with a reason on failure.
bool writePdf(const Summary& s, const QString& path, QString* error);

}  // namespace btr::exporting
