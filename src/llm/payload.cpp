// SPDX-License-Identifier: MIT
#include "payload.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include "report/report.h"

namespace btr::llm {

bool isSent(const Report& report, int i) {
    const Section s = report.sentences.at(i).section;
    return s != Section::Preamble && s != Section::Signoff;
}

QString neutralizeTags(const QString& text) {
    static const QRegularExpression tag(QStringLiteral("<(?=\\s*/?\\s*(?:report|series|system|user|assistant)\\b)"),
                                        QRegularExpression::CaseInsensitiveOption);
    QString out = text;
    out.replace(tag, QStringLiteral("\u2039"));
    return out;
}

void prepareOutbound(Report& report, const QList<deid::Span>& confirmedSpans) {
    deid::applyToReport(report, confirmedSpans);
    for (Sentence& s : report.sentences)
        s.outbound = s.instruction ? QString::fromLatin1(kWithheld) : neutralizeTags(s.outbound);
}

QString reportMessage(const Report& report, const QJsonArray& seriesIndex, const QString& audience,
                      const QString& lang) {
    QStringList lines;
    lines << QStringLiteral("Build the workspace for this report. Audience: %1. Language: %2.").arg(audience, lang)
          << QString() << QStringLiteral("<series>");
    for (const QJsonValue& s : seriesIndex)
        lines << QString::fromUtf8(QJsonDocument(s.toObject()).toJson(QJsonDocument::Compact));
    lines << QStringLiteral("</series>") << QString() << QStringLiteral("<report>");
    for (int i = 0; i < report.sentences.size(); ++i) {
        if (!isSent(report, i)) continue;
        const Sentence& s = report.sentences.at(i);
        lines << QStringLiteral("%1 [%2] %3").arg(s.id, sectionKey(s.section), s.outbound);
    }
    lines << QStringLiteral("</report>");
    return lines.join(QLatin1Char('\n'));
}

QString followUpMessage(const QString& request, const QString& audience, const QString& lang) {
    return QStringLiteral("%1\n\nAudience: %2. Language: %3. Answer with an edit-mode patch.")
        .arg(neutralizeTags(request), audience, lang);
}

QJsonArray messages(const QString& systemPrompt, const QString& reportMessage, const QList<Turn>& turns) {
    QJsonArray out{QJsonObject{{"role", "system"}, {"content", systemPrompt}},
                   QJsonObject{{"role", "user"}, {"content", reportMessage}}};
    for (const Turn& t : turns) out.append(QJsonObject{{"role", t.role}, {"content", t.content}});
    return out;
}

}  // namespace btr::llm
