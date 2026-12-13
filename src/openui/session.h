// SPDX-License-Identifier: MIT
// One report and its study, as the app and the command-line tools both use them: the redacted
// report, the series index, the system prompt, the payload, and the guard's view of a reply.
#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <memory>

#include "cards.h"
#include "deid/redact.h"
#include "guard/guard.h"
#include "llm/payload.h"
#include "report/report.h"
#include "study/study.h"

class OpenUILibrary;
class QQmlEngine;

namespace btr {

struct LanguagePack;

/// The library: the default library plus the domain components. `delegates` as for
/// lib::registerComponents.
OpenUILibrary* makeLibrary(QQmlEngine& engine, QObject* parent, const QString& delegates);
QString systemPrompt(const OpenUILibrary& library);

class Session {
public:
    Session(const LanguagePack& pack, Report report, Study study);
    /// Replaces the redaction with the spans the user confirmed (every proposed span by default).
    void confirmSpans(const QList<deid::Span>& spans);
    [[nodiscard]] const QList<deid::Span>& proposedSpans() const { return proposed_; }
    [[nodiscard]] const QList<deid::Span>& confirmedSpans() const { return confirmed_; }

    [[nodiscard]] const Report& report() const { return report_; }
    [[nodiscard]] const Study& study() const { return study_; }
    [[nodiscard]] const LanguagePack& pack() const { return pack_; }
    [[nodiscard]] QJsonArray seriesIndex() const;
    [[nodiscard]] const guard::Guard& guard() const { return *guard_; }

    [[nodiscard]] QString reportMessage(const QString& audience = QStringLiteral("clinician"),
                                        const QString& lang = QStringLiteral("en")) const;
    [[nodiscard]] QString baseProgram() const;

    /// Merges a reply (or a streaming part of one) into `previous` and checks it. `complete`: the
    /// stream has ended. The schema comes from the library.
    struct Checked {
        QString program;  // merged
        cards::Assessment assessment;
        QStringList parseErrors;
        /// The "fix these errors" turn openui-qt's runtime would send for this program; empty when
        /// there is nothing to fix.
        QString correction;
        bool hasRoot = false;
    };
    Checked check(const OpenUILibrary& library, const QString& previous, const QString& reply, bool complete,
                  bool patient = false, const LanguagePack* textPack = nullptr) const;

private:
    const LanguagePack& pack_;
    Report report_;
    Study study_;
    QList<deid::Span> proposed_, confirmed_;
    std::unique_ptr<guard::Guard> guard_;
};

/// The bundled demo: the phantom (written once into the cache) and its fictional report.
struct Demo {
    QString studyDir, reportText, streamPath;
};
Demo prepareDemo(QString* error);

}  // namespace btr
