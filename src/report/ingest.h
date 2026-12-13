// SPDX-License-Identifier: MIT
// Getting a report in: pasted text, a .txt file, a PDF (its text layer, or OCR when it has none)
// or a photo (local OCR with the tesseract program). OCR output always goes to the user to confirm
// before anything uses it: the guard checks against the confirmed transcription, never raw OCR.
#pragma once

#include <QString>
#include <QStringList>

namespace btr::ingest {

struct Result {
    QString text;
    /// paste, txt, pdf-text, pdf-ocr, photo-ocr, photo-vision
    QString origin;
    bool needsReview = false;  // OCR: the user confirms the transcription
    QString error;
    [[nodiscard]] bool ok() const { return error.isEmpty(); }
};

/// Line ends to \n, form feeds and no-break spaces to plain ones, trailing spaces trimmed.
QString normalizeTranscription(const QString& text);

/// The `tesseract` program on PATH (or $BTR_TESSERACT), empty when there is none.
QString tesseractProgram();

/// Image suffixes read by OCR.
const QStringList& imageSuffixes();

/// Reads a .txt/.md, .pdf or image file. `ocrLanguage` is Tesseract's code ("eng").
Result readFile(const QString& path, const QString& ocrLanguage = QStringLiteral("eng"));
Result readText(const QString& path);
Result readPdf(const QString& path, const QString& ocrLanguage = QStringLiteral("eng"));
Result ocrImage(const QString& path, const QString& ocrLanguage = QStringLiteral("eng"));

}  // namespace btr::ingest
