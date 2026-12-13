// SPDX-License-Identifier: MIT
#include "session.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QQmlEngine>
#include <QStandardPaths>

#include "lang/languagepack.h"
#include "library.h"
#include "openui/edit.hpp"
#include "openui/errors.hpp"
#include "openui/parser.hpp"
#include "openui/qt/library.h"
#include "study/phantom.h"
#include "study/seriesindex.h"

namespace btr {

OpenUILibrary* makeLibrary(QQmlEngine& engine, QObject* parent, const QString& delegates) {
    auto* library = new OpenUILibrary(parent);
    library->setBase(engine.singletonInstance<OpenUILibrary*>("OpenUI", "DefaultLibrary"));
    lib::registerComponents(*library, delegates);
    library->setPromptOptions(lib::promptOptions());
    return library;
}

QString systemPrompt(const OpenUILibrary& library) {
    // openui-qt's generator puts an em dash between each signature and its description; the prompt is
    // shown byte for byte in the payload inspector, and this project's text uses none.
    QString prompt = library.systemPrompt();
    prompt.replace(QStringLiteral(" \u2014 "), QStringLiteral(" - "));
    prompt.replace(QChar(0x2014), QLatin1Char('-'));
    return prompt;
}

Session::Session(const LanguagePack& pack, Report report, Study study)
    : pack_(pack), report_(std::move(report)), study_(std::move(study)) {
    proposed_ = deid::find(report_.source, pack_);
    confirmSpans(proposed_);
}

void Session::confirmSpans(const QList<deid::Span>& spans) {
    confirmed_ = spans;
    llm::prepareOutbound(report_, confirmed_);
    guard_ = std::make_unique<guard::Guard>(report_, pack_, seriesInfo(study_));
}

QJsonArray Session::seriesIndex() const { return btr::seriesIndex(study_, pack_); }

QString Session::reportMessage(const QString& audience, const QString& lang) const {
    return llm::reportMessage(report_, seriesIndex(), audience, lang);
}

QString Session::baseProgram() const { return lib::baseProgram(study_); }

Session::Checked Session::check(const OpenUILibrary& library, const QString& previous, const QString& reply,
                                bool complete, bool patient, const LanguagePack* textPack) const {
    Checked out;
    const std::string patch = complete ? reply.toStdString() : openui::completeStatements(reply.toStdString());
    out.program = QString::fromStdString(openui::mergeStatements(previous.toStdString(), patch));
    const auto runtime = library.runtimeLibrary();
    const openui::Parser parser(runtime->compiled, runtime->root);
    const openui::ParseResultPtr r = parser.parse(out.program.toStdString());
    for (const openui::ValidationError& e : r->meta.errors)
        if (!e.warning)
            out.parseErrors << QStringLiteral("%1 %2: %3")
                                   .arg(QString::fromStdString(e.statementId.value_or(e.component)),
                                        QString::fromStdString(e.code), QString::fromStdString(e.message));
    if (complete) {
        // As openui-qt's runtime reports it: an unparseable reply, then the enriched validation errors.
        std::vector<openui::OpenUIError> errors;
        if (!reply.trimmed().isEmpty() && r->meta.statementCount == 0) {
            openui::OpenUIError e;
            e.source = "parser";
            e.code = "parse-failed";
            e.message = "Response could not be parsed as valid openui-lang";
            e.hint = "The entire response must be valid openui-lang code starting with root = " + runtime->root + "(...)";
            errors.push_back(std::move(e));
        }
        const auto enriched = openui::enrichErrors(r->meta.errors, runtime->schema, runtime->componentNames);
        errors.insert(errors.end(), enriched.begin(), enriched.end());
        out.correction = QString::fromStdString(openui::formatCorrectionMessage(errors));
    }
    if (r->root) {
        out.hasRoot = true;
        out.assessment = cards::assess(*r->root, *guard_, patient, textPack, complete);
    }
    return out;
}

Demo prepareDemo(QString* error) {
    Demo d;
    const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    d.studyDir = QDir(cache).filePath(QStringLiteral("phantom-v1"));
    if (!QFile::exists(QDir(d.studyDir).filePath(QStringLiteral("DICOMDIR")))) {
        QDir(d.studyDir).removeRecursively();
        if (!phantom::write(d.studyDir, error)) return {};
    }
    QFile report(QStringLiteral(":/btr/demo/report.txt"));
    if (!report.open(QIODevice::ReadOnly)) {
        *error = QCoreApplication::translate("btr::session", "the demo report is missing from the build");
        return {};
    }
    d.reportText = QString::fromUtf8(report.readAll());
    d.streamPath = QStringLiteral(":/btr/demo/stream.jsonl");
    return d;
}

}  // namespace btr
