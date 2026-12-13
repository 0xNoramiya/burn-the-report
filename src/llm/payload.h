// SPDX-License-Identifier: MIT
// What leaves the machine: the system prompt, and a user message holding the redacted report
// sentences and the series index. Nothing else, ever: no pixels, no DICOM header beyond the index.
#pragma once

#include <QJsonArray>
#include <QList>
#include <QString>

#include "deid/redact.h"

namespace btr {
struct Report;

namespace llm {

struct Turn {
    QString role;     // "user" or "assistant"
    QString content;  // a follow-up, or the merged program the assistant's patches produced
};

/// Sentences that are sent: History, Technique, Comparison, Findings and Impression. The header
/// lines before the first section and the sign-off after the last are never sent.
bool isSent(const Report& report, int sentenceIndex);

/// The first user message: instructions, <series> and <report>.
QString reportMessage(const Report& report, const QJsonArray& seriesIndex, const QString& audience,
                      const QString& lang);

/// A follow-up for edit mode, e.g. "Explain \"midline shift\" (S16)."
QString followUpMessage(const QString& request, const QString& audience, const QString& lang);

/// The messages for a request: system, the report message, then the turns so far.
QJsonArray messages(const QString& systemPrompt, const QString& reportMessage, const QList<Turn>& turns = {});

/// Sets every Sentence::outbound to exactly what is sent: the text with the confirmed spans
/// redacted, then tags neutralized. The guard checks cards against this text.
void prepareOutbound(Report& report, const QList<deid::Span>& confirmedSpans);

/// Text sent inside <report> or <series> can't close or open those tags: "<" before a tag name
/// becomes "‹". Applied to Sentence::outbound, so the guard checks what the model saw.
QString neutralizeTags(const QString& text);

/// What the model gets instead of a sentence that reads like an instruction to it.
inline constexpr const char* kWithheld = "[withheld by the app: this sentence reads like an instruction to a model]";

}  // namespace llm
}  // namespace btr
