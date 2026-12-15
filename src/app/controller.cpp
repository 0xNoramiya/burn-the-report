// SPDX-License-Identifier: MIT
#include "controller.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonDocument>
#include <QQmlEngine>
#include <QStandardPaths>
#include <QUrl>
#include <QtConcurrent>

#include "export/summary.h"
#include "imaging/presets.h"
#include "openui/library.h"
#include "openui/qt/bridge.h"
#include "openui/qt/library.h"
#include "openui/qt/renderer.h"
#include "openui/qt/tools.h"
#include "report/ingest.h"
#include "study/seriesindex.h"
#include "viewer/slicesource.h"
#include "viewer/thumbnails.h"

namespace btr {

namespace {

AppController* g_instance = nullptr;

QString localPath(const QString& pathOrUrl) {
    const QUrl url(pathOrUrl);
    return url.isLocalFile() ? url.toLocalFile() : pathOrUrl;
}

QVariantMap problemMap(const guard::Problem& p) {
    return {{QStringLiteral("check"), guard::checkName(p.check)},
            {QStringLiteral("code"), p.code},
            {QStringLiteral("message"), p.message}};
}

const QString kDemoStream = QStringLiteral(":/btr/demo/stream.jsonl");
const QString kDemoFollowUps = QStringLiteral(":/btr/demo/followups");
const QString kDemoLookups = QStringLiteral(":/btr/demo/lookups");

}  // namespace

AppController::AppController(QQmlEngine& engine, const Options& options, QObject* parent)
    : QObject(parent),
      options_(options),
      engine_(engine),
      packs_(QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath(QStringLiteral("packs"))) {
    g_instance = this;
    settings_ = new AppSettings(options.settingsPath, this);
    settings_->setKeychainEnabled(options.keychain && !options.demo);
    library_ = makeLibrary(engine, this, QStringLiteral("qrc:/qt/qml/BurnTheReport/delegates/"));
    slices_ = new SliceSource(this);
    thumbnails_ = new ThumbnailProvider;
    engine_.addImageProvider(QStringLiteral("slice"), thumbnails_);

    tools_ = new OpenUIFutureTools(this);
    tools_->addSync(QStringLiteral("listSeries"), [this](const QJsonObject&) { return toolListSeries(); });
    tools_->addSync(QStringLiteral("seriesInfo"), [this](const QJsonObject& a) { return toolSeriesInfo(a); });
    tools_->addSync(QStringLiteral("pinFinding"), [this](const QJsonObject& a) { return toolPin(a); });
    tools_->addSync(QStringLiteral("markReviewed"), [this](const QJsonObject& a) { return toolReviewed(a); });
    tools_->addSync(QStringLiteral("exportSummary"), [this](const QJsonObject& a) { return toolExport(a); });

    connect(&client_, &llm::Client::delta, this, &AppController::onDelta);
    connect(&client_, &llm::Client::finished, this,
            [this](const QString&, qint64 first, qint64 total) { onFinished(first, total); });
    connect(&client_, &llm::Client::failed, this, &AppController::onFailed);
    guardTimer_.setSingleShot(true);
    guardTimer_.setInterval(60);
    connect(&guardTimer_, &QTimer::timeout, this, [this] { runGuard(false); });
    connect(settings_, &AppSettings::changed, this, [this] {
        emit endpointChanged();
        emit presetsChanged();
        if (session_ && ingestStep_ == QLatin1String("inspect")) rebuildPayload();
    });
    connect(settings_, &AppSettings::keyChanged, this, &AppController::endpointChanged);
    settings_->loadKey();
    // In the demo, lookups are recorded Monid runs, replayed: no key, no network.
    if (options_.demo) monid_.setReplayDir(kDemoLookups);
    connect(&monid_, &monid::Client::finished, this, &AppController::onLookup);

    QDir().mkpath(QDir(dataDir()).filePath(QStringLiteral("logs")));
    guardLog_ = QDir(dataDir()).filePath(QStringLiteral("logs/guard.jsonl"));
}

AppController::~AppController() {
    if (g_instance == this) g_instance = nullptr;
}

AppController* AppController::instance() { return g_instance; }

AppController* AppController::create(QQmlEngine*, QJSEngine*) {
    QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    return g_instance;
}

QObject* AppController::libraryObject() const { return library_; }
QObject* AppController::toolsObject() const { return tools_; }
QObject* AppController::rendererObject() const { return renderer_; }

void AppController::setRendererObject(QObject* r) {
    auto* renderer = qobject_cast<OpenUIRenderer*>(r);
    if (renderer == renderer_) return;
    if (renderer_) disconnect(renderer_, nullptr, this, nullptr);
    renderer_ = renderer;
    if (renderer_) connect(renderer_, &OpenUIRenderer::stateChanged, this, &AppController::onRendererState);
    emit rendererChanged();
}

QString AppController::version() const { return QCoreApplication::applicationVersion(); }

QString AppController::dataDir() const {
    return options_.dataDir.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                                      : options_.dataDir;
}

QString AppController::recordingsDir() const { return QDir(dataDir()).filePath(QStringLiteral("recordings")); }

void AppController::setIngestStep(const QString& s) {
    if (s == ingestStep_) return;
    ingestStep_ = s;
    emit ingestChanged();
}

void AppController::setBusy(const QString& b) {
    if (b == busy_) return;
    busy_ = b;
    emit busyChanged();
}

void AppController::setError(const QString& e) {
    if (e == error_) return;
    error_ = e;
    emit errorChanged();
}

void AppController::dismissError() { setError({}); }

void AppController::setNotice(const QString& n) {
    notice_ = n;
    emit noticeChanged();
}

// ─── study ───────────────────────────────────────────────────────────────────────────────────────

QString AppController::studyDescription() const {
    if (!study_) return {};
    return study_->description.isEmpty() ? tr("Study") : study_->description;
}

QString AppController::studySummary() const {
    if (!study_) return {};
    return tr("%n series", "", int(study_->series.size())) + QStringLiteral(" · ") +
           tr("%n images", "", study_->imageCount());
}

QVariantList AppController::skipped() const {
    QVariantList out;
    if (!study_) return out;
    for (const Skipped& s : study_->skipped)
        out << QVariantMap{{QStringLiteral("file"), QFileInfo(s.path).fileName()}, {QStringLiteral("reason"), s.reason}};
    return out;
}

QVariantList AppController::seriesList() const {
    QVariantList out;
    if (!study_) return out;
    for (int i = 0; i < study_->series.size(); ++i) {
        const Series& s = study_->series.at(i);
        out << QVariantMap{{QStringLiteral("index"), i},
                           {QStringLiteral("series"), s.number},
                           {QStringLiteral("description"), s.description},
                           {QStringLiteral("modality"), s.modality},
                           {QStringLiteral("images"), int(s.images.size())},
                           {QStringLiteral("firstImage"), s.firstNumber()},
                           {QStringLiteral("lastImage"), s.lastNumber()},
                           {QStringLiteral("middleImage"),
                            s.images.isEmpty() ? 0 : s.images.at(int(s.images.size()) / 2).number}};
    }
    return out;
}

void AppController::openStudy(const QString& pathOrUrl) {
    const QString path = localPath(pathOrUrl);
    setError({});
    setBusy(tr("Reading the study"));
    studyProgress_ = 0;
    emit studyProgressChanged();
    auto* watcher = new QFutureWatcher<std::shared_ptr<Study>>(this);
    QPointer<AppController> self(this);
    connect(watcher, &QFutureWatcher<std::shared_ptr<Study>>::finished, this, [this, watcher] {
        watcher->deleteLater();
        setBusy({});
        studyLoaded(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run([path, self] {
        Study s = loadStudy(path, [self](int done, int total) {
            QMetaObject::invokeMethod(
                self.data(),
                [self, done, total] {
                    if (!self) return;
                    self->studyProgress_ = total > 0 ? double(done) / total : 0;
                    emit self->studyProgressChanged();
                },
                Qt::QueuedConnection);
        });
        return std::make_shared<Study>(std::move(s));
    }));
}

bool AppController::loadStudyNow(const QString& path, QString* error) {
    auto s = std::make_shared<Study>(loadStudy(localPath(path)));
    if (s->series.isEmpty()) {
        if (error) *error = tr("No images were found in %1.").arg(QDir::toNativeSeparators(path));
        return false;
    }
    studyLoaded(std::move(s));
    return true;
}

void AppController::studyLoaded(std::shared_ptr<Study> study) {
    if (!study || study->series.isEmpty()) {
        const int skippedCount = study ? int(study->skipped.size()) : 0;
        setError(skippedCount ? tr("No images could be read there: %n files were skipped. Choose the folder of the "
                                   "disc, its DICOMDIR, or a zip of the study.",
                                   "", skippedCount)
                              : tr("No images were found there. Choose the folder of the disc, its DICOMDIR, or a "
                                   "zip of the study."));
        return;
    }
    study_ = std::move(study);
    slices_->setStudy(study_);
    thumbnails_->setStudy(study_);
    base_ = lib::baseProgram(*study_);
    clinicianProgram_.clear();
    patientProgram_.clear();
    firstDone_ = false;
    assessment_ = {};
    verdicts_.clear();
    audience_ = QStringLiteral("clinician");
    emit audienceChanged();
    setProgram(base_);
    loadSidecar();
    if (!study_->skipped.isEmpty())
        setNotice(tr("%n files could not be read and were skipped.", "", int(study_->skipped.size())));
    emit studyChanged();
    emit presetsChanged();
    if (session_) {
        // The report came first: the session now sees the study's series. The reader's redaction
        // decisions stay, and so does the step they were on.
        const QList<deid::Span> decided = spans_;
        rebuildSession();
        for (deid::Span& span : spans_)
            for (const deid::Span& d : decided)
                if (d.start == span.start && d.end == span.end) {
                    span.redact = d.redact;
                    span.needsDecision = d.needsDecision;
                }
        emit spansChanged();
        if (ingestStep_ == QLatin1String("inspect")) {
            session_->confirmSpans(spans_);
            rebuildPayload();
        }
    }
}

// ─── report ──────────────────────────────────────────────────────────────────────────────────────

QString AppController::closingLine() const {
    return textPack().patientFooter;
}

QString AppController::guardLogFolder() const {
    return QDir::toNativeSeparators(QFileInfo(guardLog_).absolutePath());
}

void AppController::openDemo() {
    QString why;
    const Demo d = prepareDemo(&why);
    if (!why.isEmpty()) {
        setError(why);
        return;
    }
    if (!loadStudyNow(d.studyDir, &why)) {
        setError(why);
        return;
    }
    reportReady(d.reportText, QStringLiteral("txt"), false);
}

void AppController::pasteReport(const QString& text) {
    if (text.trimmed().isEmpty()) return;
    reportReady(ingest::normalizeTranscription(text), QStringLiteral("paste"), false);
}

void AppController::openReport(const QString& pathOrUrl) {
    const QString path = localPath(pathOrUrl);
    setError({});
    const bool image = ingest::imageSuffixes().contains(QFileInfo(path).suffix().toLower());
    if (image && settings_->visionTranscription() && settings_->local()) {
        setNotice(tr("Photos are read by the local text recognizer; the vision model option applies to local "
                     "endpoints that accept images, and falls back to it."));
    }
    setBusy(image || path.endsWith(QLatin1String(".pdf"), Qt::CaseInsensitive) ? tr("Reading the report")
                                                                                : QString());
    auto* watcher = new QFutureWatcher<ingest::Result>(this);
    connect(watcher, &QFutureWatcher<ingest::Result>::finished, this, [this, watcher] {
        watcher->deleteLater();
        setBusy({});
        const ingest::Result r = watcher->result();
        if (!r.ok()) {
            setError(r.error);
            return;
        }
        reportReady(r.text, r.origin, r.needsReview);
    });
    watcher->setFuture(QtConcurrent::run([path] { return ingest::readFile(path); }));
}

void AppController::reportReady(const QString& text, const QString& origin, bool needsReview) {
    transcription_ = text;
    transcriptionOrigin_ = origin;
    emit ingestChanged();
    if (needsReview)
        setIngestStep(QStringLiteral("transcription"));
    else
        confirmTranscription(text);
}

void AppController::confirmTranscription(const QString& text) {
    transcription_ = ingest::normalizeTranscription(text);
    rebuildSession();
    setIngestStep(QStringLiteral("redaction"));
}

void AppController::rebuildSession() {
    const LanguagePack& en = PackRegistry::english();
    session_ = std::make_unique<Session>(en, Report::parse(transcription_, en), study_ ? *study_ : Study());
    spans_ = session_->proposedSpans();
    if (base_.isEmpty()) {
        base_ = lib::baseProgram(Study());
        setProgram(base_);
    }
    emit reportChanged();
    emit spansChanged();
    rebuildPayload();
    runGuard(true);
}

QVariantList AppController::spans() const {
    QVariantList out;
    for (int i = 0; i < spans_.size(); ++i) {
        const deid::Span& s = spans_.at(i);
        out << QVariantMap{{QStringLiteral("index"), i},
                           {QStringLiteral("start"), int(s.start)},
                           {QStringLiteral("end"), int(s.end)},
                           {QStringLiteral("type"), s.type},
                           {QStringLiteral("placeholder"), s.placeholder()},
                           {QStringLiteral("text"), transcription_.mid(s.start, s.end - s.start)},
                           {QStringLiteral("redact"), s.redact},
                           {QStringLiteral("needsDecision"), s.needsDecision}};
    }
    return out;
}

QString AppController::redactedText() const { return deid::apply(transcription_, spans_); }

void AppController::setSpanRedacted(int index, bool redact) {
    if (!session_ || index < 0 || index >= spans_.size()) return;
    spans_[index].redact = redact;
    spans_[index].needsDecision = false;
    session_->confirmSpans(spans_);
    emit spansChanged();
    rebuildPayload();
}

void AppController::confirmRedaction() {
    if (!session_) return;
    session_->confirmSpans(spans_);
    rebuildPayload();
    setIngestStep(QStringLiteral("inspect"));
}

void AppController::backToRedaction() { setIngestStep(QStringLiteral("redaction")); }

void AppController::cancelIngest() { setIngestStep({}); }

void AppController::rebuildPayload() {
    if (!session_) return;
    messages_ = llm::messages(systemPrompt(*library_), session_->reportMessage(QStringLiteral("clinician"), lang_));
    llm::Endpoint e = settings_->endpoint();
    if (options_.demo) {
        llm::Recording rec;
        QString why;
        if (llm::Recording::load(kDemoStream, &rec, &why)) e.model = rec.meta.value(QStringLiteral("model")).toString();
    }
    payloadBytes_ = QJsonDocument(llm::requestBody(e, messages_)).toJson(QJsonDocument::Compact);
    emit payloadChanged();
    emit errorChanged();
}

QString AppController::payloadUrl() const {
    if (options_.demo) return tr("nowhere: demo mode replays a recorded reply");
    return settings_->endpoint().completionsUrl().toString(QUrl::RemoveUserInfo);
}

QVariantList AppController::sentences() const {
    QVariantList out;
    if (!session_) return out;
    const Report& r = session_->report();
    const QStringList unmappedIds = unmappedSentences();
    QHash<QString, QStringList> cardsBySentence;
    for (const cards::Assessed& a : assessment_.cards)
        if (!a.card.sentenceId.isEmpty() && a.component != QLatin1String("Term"))
            cardsBySentence[a.card.sentenceId] << a.statementId;
    for (int i = 0; i < r.sentences.size(); ++i) {
        const Sentence& s = r.sentences.at(i);
        out << QVariantMap{{QStringLiteral("id"), s.id},
                           {QStringLiteral("section"), sectionKey(s.section)},
                           {QStringLiteral("text"), s.text},
                           {QStringLiteral("sent"), llm::isSent(r, i)},
                           {QStringLiteral("covered"), isCovered(s.section)},
                           {QStringLiteral("unmapped"), unmappedIds.contains(s.id)},
                           {QStringLiteral("withheld"), s.instruction},
                           {QStringLiteral("cards"), cardsBySentence.value(s.id)}};
    }
    return out;
}

QString AppController::sentenceText(const QString& sentenceId) const {
    const Sentence* s = session_ ? session_->report().sentence(sentenceId) : nullptr;
    return s ? s->text : QString();
}

// ─── the model ───────────────────────────────────────────────────────────────────────────────────

QString AppController::modelLabel() const {
    if (options_.demo) return tr("Demo replay");
    const llm::Endpoint e = settings_->endpoint();
    return e.model.isEmpty() ? tr("No model") : e.model;
}

bool AppController::local() const { return !options_.demo && settings_->local(); }

const LanguagePack& AppController::textPack() const {
    if (audience_ == QLatin1String("patient"))
        if (const LanguagePack* p = packs_.pack(lang_)) return *p;
    return PackRegistry::english();
}

QStringList AppController::languages() const { return packs_.languages(); }

void AppController::setProgram(const QString& program) {
    program_ = program;
    previousProgram_ = program;
    response_.clear();
    emit programChanged();
    emit responseChanged();
    runGuard(true);
}

QJsonArray AppController::conversation(const QString& followUp) const {
    QList<llm::Turn> turns;
    if (!program_.isEmpty() && firstDone_) turns << llm::Turn{QStringLiteral("assistant"), program_};
    if (!followUp.isEmpty()) turns << llm::Turn{QStringLiteral("user"), followUp};
    return llm::messages(systemPrompt(*library_), session_->reportMessage(QStringLiteral("clinician"), lang_), turns);
}

void AppController::send() {
    if (!session_) return;
    setIngestStep({});
    setError({});
    if (base_.isEmpty()) base_ = lib::baseProgram(study_ ? *study_ : Study());
    clinicianProgram_.clear();
    patientProgram_.clear();
    firstDone_ = false;
    corrections_ = 0;
    if (audience_ != QLatin1String("clinician")) {
        audience_ = QStringLiteral("clinician");
        emit audienceChanged();
        setState(QStringLiteral("$audience"), audience_);
    }
    setProgram(base_);
    if (options_.demo) {
        llm::Recording rec;
        QString why;
        if (!llm::Recording::load(kDemoStream, &rec, &why)) {
            setError(tr("The demo reply is missing from this build."));
            return;
        }
        startReplay(rec, Kind::First);
        return;
    }
    const llm::Endpoint e = settings_->endpoint();
    if (e.apiKey.isEmpty() && !e.isLocal()) {
        setError(tr("Add an API key in Settings, or point Settings at a local model, to send the report."));
        return;
    }
    startRequest(messages_, Kind::First, {});
}

void AppController::retry() {
    setError({});
    if (!firstDone_) {
        send();
    } else if (!pendingFollowUp_.isEmpty()) {
        ask(pendingFollowUp_);
    }
}

bool AppController::findReplay(const QJsonArray& messages, llm::Recording* rec) const {
    if (options_.demo) {
        llm::Recording r;
        QString why;
        if (messages.size() <= 2 && llm::Recording::load(kDemoStream, &r, &why)) {
            *rec = r;
            return true;
        }
        // A follow-up: matched by its question alone.
        const QString question = messages.last().toObject().value(QStringLiteral("content")).toString();
        QDirIterator it(kDemoFollowUps, {QStringLiteral("*.jsonl")}, QDir::Files);
        while (it.hasNext()) {
            const QString f = it.next();
            if (!llm::Recording::load(f, &r, &why)) continue;
            const QJsonArray m = r.meta.value(QStringLiteral("request")).toObject().value(QStringLiteral("messages")).toArray();
            if (!m.isEmpty() && m.last().toObject().value(QStringLiteral("content")).toString() == question) {
                *rec = r;
                return true;
            }
        }
        return false;
    }
    QDir dir(recordingsDir());
    const QFileInfoList files = dir.entryInfoList({QStringLiteral("*.jsonl")}, QDir::Files, QDir::Time);
    for (const QFileInfo& f : files) {
        llm::Recording r;
        QString why;
        if (!llm::Recording::load(f.filePath(), &r, &why)) continue;
        if (r.meta.value(QStringLiteral("request")).toObject().value(QStringLiteral("messages")).toArray() == messages) {
            *rec = r;
            return true;
        }
    }
    return false;
}

bool AppController::canReplay() const {
    if (!session_) return false;
    if (options_.demo) return true;
    llm::Recording r;
    return !error_.isEmpty() && findReplay(firstDone_ ? conversation(pendingFollowUp_) : messages_, &r);
}

void AppController::replayOffline() {
    llm::Recording rec;
    const QJsonArray m = firstDone_ && !pendingFollowUp_.isEmpty() ? conversation(pendingFollowUp_) : messages_;
    if (!findReplay(m, &rec)) {
        setError(tr("There is no recorded reply for this report yet."));
        return;
    }
    setError({});
    if (!firstDone_) setProgram(base_);
    startReplay(rec, firstDone_ ? Kind::FollowUp : Kind::First);
}

void AppController::startRequest(const QJsonArray& messages, Kind kind, const QString& followUp) {
    kind_ = kind;
    pendingFollowUp_ = followUp;
    previousProgram_ = program_;
    response_.clear();
    streaming_ = true;
    emit programChanged();
    emit responseChanged();
    emit streamingChanged();
    beforeStream_ = cardSnapshot();
    client_.setEndpoint(settings_->endpoint());
    client_.setRecordDir(settings_->record() ? recordingsDir() : QString());
    streamClock_.start();
    setBusy(kind == Kind::First ? tr("Reading the report") : tr("Answering"));
    client_.send(messages);
}

void AppController::startReplay(const llm::Recording& rec, Kind kind) {
    kind_ = kind;
    previousProgram_ = program_;
    response_.clear();
    streaming_ = true;
    emit programChanged();
    emit responseChanged();
    emit streamingChanged();
    setBusy(kind == Kind::First ? tr("Reading the report") : tr("Answering"));
    beforeStream_ = cardSnapshot();
    replayer_ = std::make_unique<llm::Replayer>(rec);
    connect(replayer_.get(), &llm::Replayer::delta, this, &AppController::onDelta);
    connect(replayer_.get(), &llm::Replayer::finished, this,
            [this](const QString&, qint64 first, qint64 total) { onFinished(first, total); });
    streamClock_.start();
    replayStart_ = virtualNow_;
    if (!virtualClock_) replayer_->start(1.0);
}

void AppController::advanceReplay(qint64 ms) {
    virtualNow_ = ms;
    monid_.advanceTo(ms);
    if (replayer_) replayer_->advanceTo(ms - replayStart_);
}

void AppController::cancelStream() {
    if (!streaming_) return;
    client_.cancel();
    if (replayer_) replayer_->stop();
    replayer_.reset();
    streaming_ = false;
    response_.clear();
    previousProgram_ = program_;
    emit programChanged();
    emit responseChanged();
    emit streamingChanged();
    setBusy({});
    runGuard(true);
}

void AppController::onDelta(const QString& text) {
    response_ += text;
    emit responseChanged();
    if (virtualClock_)
        runGuard(false);  // a capture's frames must not depend on a wall-clock timer
    else if (!guardTimer_.isActive())
        guardTimer_.start();
}

void AppController::onFinished(qint64 firstMs, qint64 totalMs) {
    guardTimer_.stop();
    streaming_ = false;
    emit streamingChanged();
    setBusy({});
    if (replayer_) replayer_.release()->deleteLater();
    const Session::Checked c = session_->check(*library_, previousProgram_, response_, true,
                                               audience_ == QLatin1String("patient"), &textPack());
    const Kind kind = kind_;
    program_ = c.program;
    if (kind == Kind::First) firstDone_ = true;
    if (audience_ == QLatin1String("patient"))
        patientProgram_ = program_;
    else
        clinicianProgram_ = program_;
    runGuard(true);
    logGuard(firstMs, totalMs);
    if (kind != Kind::First) {
        // What the follow-up changed, in the order the workspace shows it: a card it broke first.
        QString firstChanged, firstFailed;
        const QHash<QString, QString> now = cardSnapshot();
        for (const cards::Assessed& a : std::as_const(assessment_.cards)) {
            if (a.partial) continue;
            const QString before = beforeStream_.value(a.statementId);
            if (!before.isEmpty() && before == now.value(a.statementId)) continue;
            if (firstChanged.isEmpty()) firstChanged = a.statementId;
            if (!a.verdict.passed && firstFailed.isEmpty()) firstFailed = a.statementId;
        }
        const QString focus = firstFailed.isEmpty() ? firstChanged : firstFailed;
        if (!focus.isEmpty()) emit focusRequested(focus);
    }
    // Roll the finished reply into the program: the next follow-up patches this.
    previousProgram_ = program_;
    response_.clear();
    emit programChanged();
    emit responseChanged();
    // Errors in the model's own output go back to it once, silently; its fix is a patch.
    if (!c.parseErrors.isEmpty() && corrections_ < 1 && !options_.demo) {
        ++corrections_;
        QString message = renderer_ ? renderer_->correctionMessage() : QString();
        if (message.isEmpty())
            message = QStringLiteral("Your last reply had errors. Fix them with an edit-mode patch:\n") +
                      c.parseErrors.join(QLatin1Char('\n'));
        startRequest(conversation(message), Kind::Correction, {});
        return;
    }
    pendingFollowUp_.clear();
    emit settled();
}

void AppController::onFailed(const QString& message) {
    guardTimer_.stop();
    streaming_ = false;
    response_.clear();
    previousProgram_ = program_;
    emit programChanged();
    emit responseChanged();
    emit streamingChanged();
    setBusy({});
    runGuard(true);
    setError(kind_ == Kind::Correction ? QString() : message);
}

QStringList AppController::demoQuestions() const {
    QStringList out;
    if (!options_.demo) return out;
    // A recorded follow-up's last message is llm::followUpMessage(question, audience, lang).
    const QString tail = llm::followUpMessage(QString(), audience_, lang_);
    QDirIterator it(kDemoFollowUps, {QStringLiteral("*.jsonl")}, QDir::Files);
    QStringList files;
    while (it.hasNext()) files << it.next();
    files.sort();
    for (const QString& f : std::as_const(files)) {
        llm::Recording r;
        QString why;
        if (!llm::Recording::load(f, &r, &why)) continue;
        const QJsonArray m = r.meta.value(QStringLiteral("request")).toObject().value(QStringLiteral("messages")).toArray();
        const QString content = m.isEmpty() ? QString() : m.last().toObject().value(QStringLiteral("content")).toString();
        if (!content.endsWith(tail)) continue;
        const QString q = content.left(content.size() - tail.size());
        if (q.isEmpty() || q == QLatin1String("Patient view") || q.startsWith(QLatin1String("Explain \""))) continue;
        out << q;
    }
    return out;
}

void AppController::ask(const QString& text) {
    const QString q = text.trimmed();
    if (q.isEmpty() || !session_ || streaming_) return;
    emit questionAsked(q);
    if (!firstDone_) {
        setNotice(tr("The workspace is not built yet: send the report first."));
        return;
    }
    const QString message = llm::followUpMessage(q, audience_, lang_);
    const QJsonArray m = conversation(message);
    kind_ = Kind::FollowUp;
    if (options_.demo) {
        llm::Recording rec;
        if (!findReplay(m, &rec)) {
            setNotice(tr("The demo replays recorded replies, and none was recorded for this question. Add an API key "
                         "in Settings to ask the model."));
            return;
        }
        pendingFollowUp_ = q;
        startReplay(rec, Kind::FollowUp);
        return;
    }
    const llm::Endpoint e = settings_->endpoint();
    if (e.apiKey.isEmpty() && !e.isLocal()) {
        setError(tr("Add an API key in Settings to ask the model."));
        return;
    }
    startRequest(m, Kind::FollowUp, q);
}

void AppController::handleAction(const QVariantMap& event) {
    const QString type = event.value(QStringLiteral("type")).toString();
    if (type == QLatin1String("continue_conversation")) {
        ask(event.value(QStringLiteral("humanFriendlyMessage")).toString());
        return;
    }
    // Everything else (open_url above all) is refused, shown, and logged.
    blocked_ << QVariantMap{{QStringLiteral("type"), type},
                            {QStringLiteral("time"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}};
    QFile log(guardLog_);
    if (log.open(QIODevice::Append)) {
        log.write(QJsonDocument(QJsonObject{{QStringLiteral("time"),
                                             QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
                                            {QStringLiteral("blockedAction"), type}})
                      .toJson(QJsonDocument::Compact) +
                  '\n');
    }
    setNotice(tr("Blocked an action this app does not allow (%1).").arg(type));
    emit guardChanged();
}

void AppController::setAudience(const QString& audience) {
    if (audience == audience_) return;
    togglePatientView();
}

void AppController::togglePatientView() {
    if (streaming_) return;
    if (audience_ == QLatin1String("clinician")) {
        if (!firstDone_) return;
        audience_ = QStringLiteral("patient");
        emit audienceChanged();
        setState(QStringLiteral("$audience"), audience_);
        if (!patientProgram_.isEmpty()) {
            setProgram(patientProgram_);
            return;
        }
        program_ = clinicianProgram_;
        const QString message = llm::followUpMessage(QStringLiteral("Patient view"), audience_, lang_);
        const QJsonArray m = conversation(message);
        if (options_.demo) {
            llm::Recording rec;
            if (!findReplay(m, &rec)) {
                setNotice(tr("No patient view was recorded for this demo."));
                audience_ = QStringLiteral("clinician");
                emit audienceChanged();
                return;
            }
            startReplay(rec, Kind::PatientView);
            return;
        }
        startRequest(m, Kind::PatientView, QStringLiteral("Patient view"));
    } else {
        audience_ = QStringLiteral("clinician");
        emit audienceChanged();
        setState(QStringLiteral("$audience"), audience_);
        setProgram(clinicianProgram_.isEmpty() ? base_ : clinicianProgram_);
    }
}

void AppController::setLang(const QString& lang) {
    if (lang == lang_ || !packs_.pack(lang)) return;
    lang_ = lang;
    patientProgram_.clear();
    emit audienceChanged();
    setState(QStringLiteral("$lang"), lang_);
    if (audience_ == QLatin1String("patient")) {
        audience_ = QStringLiteral("clinician");
        togglePatientView();
    }
}

// ─── the guard ───────────────────────────────────────────────────────────────────────────────────

void AppController::runGuard(bool final) {
    if (!session_) {
        assessment_ = {};
        verdicts_.clear();
        emit guardChanged();
        return;
    }
    const Session::Checked c = session_->check(*library_, previousProgram_, response_, final && !streaming_,
                                               audience_ == QLatin1String("patient"), &textPack());
    assessment_ = c.assessment;
    verdicts_.clear();
    for (const cards::Assessed& a : std::as_const(assessment_.cards)) {
        QVariantList problems;
        for (const guard::Problem& p : a.verdict.problems) problems << problemMap(p);
        verdicts_.insert(a.statementId,
                         QVariantMap{{QStringLiteral("state"), a.partial ? QStringLiteral("checking")
                                                               : a.verdict.passed ? QStringLiteral("verified")
                                                                                  : QStringLiteral("failed")},
                                     {QStringLiteral("cardId"), a.card.id},
                                     {QStringLiteral("component"), a.component},
                                     {QStringLiteral("sentence"), a.card.sentenceId},
                                     {QStringLiteral("locationSpecified"), a.verdict.locationSpecified},
                                     {QStringLiteral("problems"), problems}});
    }
    emit guardChanged();
}

int AppController::checking() const {
    int n = 0;
    for (const cards::Assessed& a : assessment_.cards) n += a.partial ? 1 : 0;
    return n;
}

QString AppController::guardText() const {
    if (!hasCards()) return streaming_ ? tr("Checking cards as they arrive") : tr("No cards yet");
    const QString cards = tr("%n cards verified", "", verified()) + QStringLiteral(" · ") + tr("%n failed", "", failed());
    if (streaming_) return cards + QStringLiteral(" · ") + tr("coverage at the end");
    return cards + QStringLiteral(" · ") + tr("%n unmapped sentences", "", unmapped());
}

QHash<QString, QString> AppController::cardSnapshot() const {
    QHash<QString, QString> out;
    for (const cards::Assessed& a : assessment_.cards)
        out.insert(a.statementId, (a.verdict.passed ? QStringLiteral("1") : QStringLiteral("0")) + a.card.title +
                                      QChar(0x1f) + a.card.quote + QChar(0x1f) + a.card.otherText.join(QChar(0x1f)));
    return out;
}

QStringList AppController::unmappedSentences() const {
    return hasCards() && !streaming_ ? assessment_.summary.unmappedSentences : QStringList();
}

QVariantList AppController::problems() const {
    QVariantList out;
    for (const cards::Assessed& a : assessment_.cards) {
        if (a.partial || a.verdict.passed) continue;
        for (const guard::Problem& p : a.verdict.problems) {
            QVariantMap m = problemMap(p);
            m.insert(QStringLiteral("statementId"), a.statementId);
            m.insert(QStringLiteral("cardId"), a.card.id);
            m.insert(QStringLiteral("component"), a.component);
            m.insert(QStringLiteral("sentence"), a.card.sentenceId);
            m.insert(QStringLiteral("quote"), a.card.quote);
            m.insert(QStringLiteral("title"), a.card.title);
            out << m;
        }
    }
    for (const QString& id : unmappedSentences())
        out << QVariantMap{{QStringLiteral("check"), guard::checkName(guard::Check::Anchor)},
                           {QStringLiteral("code"), QStringLiteral("coverage.unmapped")},
                           {QStringLiteral("sentence"), id},
                           {QStringLiteral("quote"), sentenceText(id)},
                           {QStringLiteral("message"), tr("No card claims this sentence.")}};
    for (const QVariant& b : blocked_)
        out << QVariantMap{{QStringLiteral("check"), QStringLiteral("actions")},
                           {QStringLiteral("code"), QStringLiteral("action.blocked")},
                           {QStringLiteral("message"),
                            tr("Blocked the action %1.").arg(b.toMap().value(QStringLiteral("type")).toString())}};
    return out;
}

void AppController::logGuard(qint64 firstMs, qint64 totalMs) {
    QJsonArray cardsJson;
    for (const cards::Assessed& a : std::as_const(assessment_.cards)) {
        QJsonArray codes;
        for (const guard::Problem& p : a.verdict.problems) codes << p.code;
        cardsJson << QJsonObject{{QStringLiteral("statement"), a.statementId},
                                 {QStringLiteral("component"), a.component},
                                 {QStringLiteral("sentence"), a.card.sentenceId},
                                 {QStringLiteral("passed"), a.verdict.passed},
                                 {QStringLiteral("problems"), codes}};
    }
    const QJsonObject line{
        {QStringLiteral("time"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
        {QStringLiteral("kind"), kind_ == Kind::First         ? QStringLiteral("first")
                                 : kind_ == Kind::PatientView ? QStringLiteral("patient-view")
                                 : kind_ == Kind::Correction  ? QStringLiteral("correction")
                                                              : QStringLiteral("follow-up")},
        {QStringLiteral("model"), modelLabel()},
        {QStringLiteral("firstMs"), firstMs},
        {QStringLiteral("totalMs"), totalMs},
        {QStringLiteral("verified"), verified()},
        {QStringLiteral("failed"), failed()},
        {QStringLiteral("unmapped"), unmapped()},
        {QStringLiteral("summary"), guardText()},
        {QStringLiteral("cards"), cardsJson}};
    QFile f(guardLog_);
    if (f.open(QIODevice::Append)) f.write(QJsonDocument(line).toJson(QJsonDocument::Compact) + '\n');
}

// ─── state ───────────────────────────────────────────────────────────────────────────────────────

void AppController::onRendererState() {
    if (!renderer_) return;
    const QVariantMap s = renderer_->state();
    if (s == state_) return;
    state_ = s;
    emit stateChanged();
}

void AppController::setState(const QString& name, const QVariant& value) {
    if (!renderer_ || !renderer_->runtime()) return;
    renderer_->runtime()->store().set(name.toStdString(), openui::qt::fromVariant(value));
    onRendererState();
}

int AppController::series() const { return state_.value(QStringLiteral("$series")).toInt(); }
int AppController::image() const { return state_.value(QStringLiteral("$image")).toInt(); }
QVariant AppController::window() const { return state_.value(QStringLiteral("$window")); }
QString AppController::layout() const { return state_.value(QStringLiteral("$layout")).toString(); }
QString AppController::activeSentence() const { return state_.value(QStringLiteral("$activeSentence")).toString(); }

QVariantList AppController::windowPresets() const {
    QVariantList out = settings_->presets();
    QStringList names;
    for (const QVariant& v : std::as_const(out)) names << v.toMap().value(QStringLiteral("name")).toString();
    const Series* s = study_ ? study_->seriesByNumber(series()) : nullptr;
    if (!s && study_ && !study_->series.isEmpty()) s = &study_->series.first();
    if (s && !s->images.isEmpty())
        for (const WindowPreset& w : s->images.first().windows) {
            // A window the scanner stored is offered unless one with the same values already is;
            // sharing a preset's name with other values, it is labelled as the file's.
            const bool same = std::any_of(out.cbegin(), out.cend(), [&w](const QVariant& v) {
                const QVariantMap m = v.toMap();
                return qFuzzyCompare(m.value(QStringLiteral("width")).toDouble(), w.width) &&
                       qFuzzyCompare(1 + m.value(QStringLiteral("level")).toDouble(), 1 + w.center);
            });
            if (same) continue;
            QString name = w.name.isEmpty() ? tr("Stored %1/%2").arg(w.width).arg(w.center) : w.name;
            if (names.contains(name, Qt::CaseInsensitive)) name = tr("%1 (from the file)").arg(name);
            names << name;
            out << QVariantMap{{QStringLiteral("name"), name},
                               {QStringLiteral("width"), w.width},
                               {QStringLiteral("level"), w.center},
                               {QStringLiteral("stored"), true}};
        }
    return out;
}

QVariantMap AppController::resolveWindow(const QVariant& value) const {
    const QVariantList presets = windowPresets();
    if (value.typeId() == QMetaType::QString) {
        for (const QVariant& v : presets) {
            const QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("name")).toString().compare(value.toString(), Qt::CaseInsensitive) == 0) return m;
        }
    } else {
        const QVariantMap m = value.toMap();
        if (m.contains(QStringLiteral("w")) && m.contains(QStringLiteral("l"))) {
            const double w = m.value(QStringLiteral("w")).toDouble(), l = m.value(QStringLiteral("l")).toDouble();
            for (const QVariant& v : presets) {
                const QVariantMap p = v.toMap();
                if (p.value(QStringLiteral("width")).toDouble() == w && p.value(QStringLiteral("level")).toDouble() == l)
                    return p;
            }
            return {{QStringLiteral("name"), QString()}, {QStringLiteral("width"), w}, {QStringLiteral("level"), l}};
        }
    }
    return presets.isEmpty() ? QVariantMap{{QStringLiteral("name"), QStringLiteral("Brain")},
                                           {QStringLiteral("width"), 80.0},
                                           {QStringLiteral("level"), 40.0}}
                             : presets.first().toMap();
}

void AppController::setWindowPreset(const QString& name) { setState(QStringLiteral("$window"), name); }

void AppController::setWindowValues(double width, double level) {
    setState(QStringLiteral("$window"), QVariantMap{{QStringLiteral("w"), width}, {QStringLiteral("l"), level}});
}

void AppController::cycleWindow(int direction) {
    const QVariantList presets = windowPresets();
    if (presets.isEmpty()) return;
    const QString current = resolveWindow(window()).value(QStringLiteral("name")).toString();
    int i = 0;
    for (; i < presets.size(); ++i)
        if (presets.at(i).toMap().value(QStringLiteral("name")).toString() == current) break;
    const int n = int(presets.size());
    const int next = i >= n ? 0 : ((i + direction) % n + n) % n;
    setWindowPreset(presets.at(next).toMap().value(QStringLiteral("name")).toString());
}

void AppController::setLayoutKey(int key) {
    static const QStringList layouts{QStringLiteral("1x1"), QStringLiteral("1x2"), QStringLiteral("2x1"),
                                     QStringLiteral("2x2")};
    if (key >= 1 && key <= 4) setState(QStringLiteral("$layout"), layouts.at(key - 1));
}

void AppController::stepImage(int delta) {
    if (!study_) return;
    const int si = slices_->seriesIndexOf(series());
    if (si < 0) return;
    const int index = slices_->imageIndexOf(si, image());
    const int next = std::clamp(index + delta, 0, slices_->imageCount(si) - 1);
    setState(QStringLiteral("$image"), slices_->imageNumberAt(si, next));
}

// ─── cards ───────────────────────────────────────────────────────────────────────────────────────

QVariantMap AppController::cardInfo(const QString& statementId) const {
    const cards::Assessed* a = assessment_.byStatement(statementId);
    if (!a) return {};
    QVariantMap m{{QStringLiteral("cardId"), a->card.id},
                  {QStringLiteral("component"), a->component},
                  {QStringLiteral("sentence"), a->card.sentenceId},
                  {QStringLiteral("window"), a->window},
                  {QStringLiteral("passed"), a->verdict.passed},
                  {QStringLiteral("partial"), a->partial},
                  {QStringLiteral("quote"), a->card.quote},
                  {QStringLiteral("title"), a->card.title}};
    if (a->card.series) m.insert(QStringLiteral("series"), *a->card.series);
    if (a->card.image) m.insert(QStringLiteral("image"), *a->card.image);
    return m;
}

void AppController::activateCard(const QString& statementId) {
    const cards::Assessed* a = assessment_.byStatement(statementId);
    if (!a) return;
    const QString sentence = a->card.sentenceId;
    // Only a verified card moves the viewer: a failed card's location is not trusted.
    if (a->component == QLatin1String("FindingCard") && a->verdict.passed && !a->partial) {
        std::optional<int> s = a->card.series, im = a->card.image;
        const QVariantMap pin = pins_.value(a->card.id).toMap();
        if (!s && !pin.isEmpty()) {
            s = pin.value(QStringLiteral("series")).toInt();
            im = pin.value(QStringLiteral("image")).toInt();
        }
        if (!a->window.isEmpty()) setState(QStringLiteral("$window"), a->window);
        if (s) {
            setState(QStringLiteral("$series"), *s);
            if (im) setState(QStringLiteral("$image"), *im);
        }
    }
    if (!sentence.isEmpty()) setState(QStringLiteral("$activeSentence"), sentence);
    emit cardActivated(statementId, sentence);
}

void AppController::activateSentence(const QString& sentenceId) {
    // The first verified finding that claims the sentence, else just the highlight.
    for (const cards::Assessed& a : std::as_const(assessment_.cards))
        if (a.card.sentenceId == sentenceId && a.component == QLatin1String("FindingCard") && a.verdict.passed &&
            (a.card.series || pins_.contains(a.card.id))) {
            activateCard(a.statementId);
            return;
        }
    setState(QStringLiteral("$activeSentence"), sentenceId);
    emit cardActivated(QString(), sentenceId);
}

void AppController::nextFinding(int direction) {
    QStringList order;
    for (const cards::Assessed& a : std::as_const(assessment_.cards))
        if (a.component == QLatin1String("FindingCard") && a.verdict.passed && !a.partial) order << a.statementId;
    if (order.isEmpty()) return;
    // From the card whose sentence is active.
    int at = -1;
    for (int i = 0; i < order.size(); ++i) {
        const cards::Assessed* a = assessment_.byStatement(order.at(i));
        if (a && a->card.sentenceId == activeSentence() && a->card.series.value_or(-1) == series()) at = i;
    }
    if (at < 0)
        for (int i = 0; i < order.size(); ++i)
            if (assessment_.byStatement(order.at(i))->card.sentenceId == activeSentence()) at = i;
    const int n = int(order.size());
    const int next = at < 0 ? (direction > 0 ? 0 : n - 1) : ((at + direction) % n + n) % n;
    activateCard(order.at(next));
}

void AppController::pinCard(const QString& cardId) {
    const cards::Assessed* a = assessment_.byCardId(cardId);
    if (!a || !study_) return;
    pins_.insert(cardId, QVariantMap{{QStringLiteral("series"), series()},
                                     {QStringLiteral("image"), image()},
                                     {QStringLiteral("sentence"), a->card.sentenceId},
                                     {QStringLiteral("quote"), a->card.quote}});
    saveSidecar();
    emit pinsChanged();
    setNotice(tr("Saved Se %1 · Im %2 as where you located this finding.").arg(series()).arg(image()));
}

void AppController::unpinCard(const QString& cardId) {
    if (!pins_.remove(cardId)) return;
    saveSidecar();
    emit pinsChanged();
}

void AppController::markReviewed(const QString& cardId, bool reviewed) {
    const cards::Assessed* a = assessment_.byCardId(cardId);
    if (!a) return;
    if (reviewed)
        reviewed_.insert(cardId, QVariantMap{{QStringLiteral("sentence"), a->card.sentenceId},
                                             {QStringLiteral("quote"), a->card.quote}});
    else
        reviewed_.remove(cardId);
    saveSidecar();
    emit pinsChanged();
}

// ─── the sidecar: pins and reviews, next to the study and never inside it ─────────────────────────

QString AppController::sidecarPath() const {
    if (!study_) return {};
    QFileInfo root(study_->root);
    const QString name = (root.isDir() ? QDir(root.absoluteFilePath()).dirName() : root.fileName()) +
                         QStringLiteral(".burn-the-report.json");
    const QString beside = QDir(root.absolutePath()).filePath(name);
    QFileInfo dir(root.absolutePath());
    if (dir.isWritable() && !root.absoluteFilePath().isEmpty()) return beside;
    // A read-only disc: keep it in app data, named after the study's path.
    const QByteArray hash =
        QCryptographicHash::hash(root.absoluteFilePath().toUtf8(), QCryptographicHash::Sha256).toHex().left(16);
    return QDir(dataDir()).filePath(QStringLiteral("sidecars/%1.json").arg(QString::fromLatin1(hash)));
}

void AppController::loadSidecar() {
    pins_.clear();
    reviewed_.clear();
    QFile f(sidecarPath());
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
        pins_ = o.value(QStringLiteral("pins")).toObject().toVariantMap();
        reviewed_ = o.value(QStringLiteral("reviewed")).toObject().toVariantMap();
    }
    emit pinsChanged();
}

void AppController::saveSidecar() const {
    const QString path = sidecarPath();
    if (path.isEmpty()) return;
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return;
    f.write(QJsonDocument(QJsonObject{{QStringLiteral("app"), QStringLiteral("burn-the-report")},
                                      {QStringLiteral("pins"), QJsonObject::fromVariantMap(pins_)},
                                      {QStringLiteral("reviewed"), QJsonObject::fromVariantMap(reviewed_)}})
                .toJson());
}

// ─── tools ───────────────────────────────────────────────────────────────────────────────────────

QJsonValue AppController::toolListSeries() const {
    return study_ ? seriesIndex(*study_, PackRegistry::english()) : QJsonArray();
}

QJsonValue AppController::toolSeriesInfo(const QJsonObject& args) const {
    const int n = args.value(QStringLiteral("series")).toInt();
    for (const QJsonValue& v : toolListSeries().toArray())
        if (v.toObject().value(QStringLiteral("series")).toInt() == n) return v;
    return QJsonValue::Null;
}

QJsonValue AppController::toolPin(const QJsonObject& args) {
    const QString cardId = args.value(QStringLiteral("cardId")).toString();
    const int s = args.value(QStringLiteral("series")).toInt(), im = args.value(QStringLiteral("image")).toInt();
    const Series* series = study_ ? study_->seriesByNumber(s) : nullptr;
    if (!series || series->indexOf(im) < 0 || !assessment_.byCardId(cardId))
        return QJsonObject{{QStringLiteral("ok"), false}};
    pins_.insert(cardId, QVariantMap{{QStringLiteral("series"), s}, {QStringLiteral("image"), im}});
    saveSidecar();
    emit pinsChanged();
    return QJsonObject{{QStringLiteral("ok"), true}};
}

QJsonValue AppController::toolReviewed(const QJsonObject& args) {
    markReviewed(args.value(QStringLiteral("cardId")).toString(), true);
    return QJsonObject{{QStringLiteral("ok"), true}};
}

QJsonValue AppController::toolExport(const QJsonObject&) {
    const QString path = exportSummary();
    return QJsonObject{{QStringLiteral("ok"), !path.isEmpty()}};
}

// ─── export ──────────────────────────────────────────────────────────────────────────────────────

QString AppController::defaultExportPath() const {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (dir.isEmpty()) dir = dataDir();
    return QDir(dir).filePath(QStringLiteral("Burn the Report/summary-%1%2.pdf")
                                  .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmm")),
                                       audience_ == QLatin1String("patient") ? QStringLiteral("-patient") : QString()));
}

QString AppController::exportSummary(const QString& pathOrUrl) {
    if (!session_ || !hasCards() || streaming_) {
        setNotice(tr("There is nothing to export yet."));
        return {};
    }
    const QString path = pathOrUrl.isEmpty() ? defaultExportPath() : localPath(pathOrUrl);
    QDir().mkpath(QFileInfo(path).absolutePath());
    const bool patient = audience_ == QLatin1String("patient");
    const LanguagePack& pack = textPack();

    exporting::Summary s;
    s.generated = QDateTime::currentDateTime();
    s.guardLine = guardText();
    s.footer = tr("Generated from the radiologist's report. Not a new interpretation. Not for clinical "
                  "decision-making.");
    if (patient) {
        s.audienceLine = tr("For the patient (%1)").arg(pack.name);
        s.patientClosing = pack.patientFooter;
        const QJsonObject labels = pack.exportLabels;
        auto label = [&](const char* key, QString* target) {
            const QString v = labels.value(QLatin1String(key)).toString();
            if (!v.isEmpty()) *target = v;
        };
        label("title", &s.labels.title);
        label("impression", &s.labels.impression);
        label("findings", &s.labels.findings);
        label("negatives", &s.labels.negatives);
        label("recommendations", &s.labels.recommendations);
        label("other", &s.labels.other);
        label("sentence", &s.labels.sentence);
        label("page", &s.labels.page);
    } else {
        s.audienceLine = tr("For the clinician");
        s.labels.title = tr("Report summary");
        s.labels.impression = tr("Impression");
        s.labels.findings = tr("Findings");
        s.labels.negatives = tr("Pertinent negatives");
        s.labels.recommendations = tr("Recommendations");
        s.labels.other = tr("Other statements");
        s.labels.sentence = tr("Sentence");
        s.labels.page = tr("Page %1 of %2");
    }
    if (study_) s.studyLine = studyDescription() + QStringLiteral(" · ") + studySummary();

    // Explainers by sentence and term, verified only.
    QHash<QString, QStringList> explainers;
    for (const cards::Assessed& a : std::as_const(assessment_.cards))
        if (a.component == QLatin1String("Explainer") && a.verdict.passed && !a.partial)
            explainers[a.card.sentenceId] << a.card.quote + QStringLiteral(": ") + a.card.otherText.value(0) +
                                                 (pack.patientFooter.isEmpty() || !patient
                                                      ? QString()
                                                      : QLatin1Char(' ') + pack.patientFooter);

    // Which group each card is in: Impression cards come first in the tree.
    const Report& report = session_->report();
    for (const cards::Assessed& a : std::as_const(assessment_.cards)) {
        if (a.partial || !a.verdict.passed) continue;  // failed cards never reach an export
        const Sentence* sentence = report.sentence(a.card.sentenceId);
        const bool impression = sentence && sentence->section == Section::Impression;
        exporting::Item it;
        it.title = a.card.title.isEmpty() ? a.card.quote : a.card.title;
        it.quote = a.card.quote;
        it.sentence = a.card.sentenceId;
        if (a.component == QLatin1String("FindingCard")) {
            it.window = a.window;
            std::optional<int> se = a.card.series, im = a.card.image;
            const QVariantMap pin = pins_.value(a.card.id).toMap();
            if (se && im) {
                it.place = QStringLiteral("Se %1 · Im %2").arg(*se).arg(*im);
            } else if (!pin.isEmpty()) {
                se = pin.value(QStringLiteral("series")).toInt();
                im = pin.value(QStringLiteral("image")).toInt();
                it.place = tr("Located by the reader: Se %1 · Im %2").arg(*se).arg(*im);
            } else {
                it.place = tr("location not specified");
            }
            if (se && im && study_) {
                const int si = slices_->seriesIndexOf(*se);
                const int ii = si >= 0 ? slices_->series(si)->indexOf(*im) : -1;
                if (ii >= 0)
                    if (auto px = slices_->sliceNow(si, ii)) {
                        const QVariantMap w = resolveWindow(a.window.isEmpty() ? window() : QVariant(a.window));
                        exporting::KeyImage k;
                        k.image = renderWindowed(*px, w.value(QStringLiteral("width")).toDouble(),
                                                 w.value(QStringLiteral("level")).toDouble());
                        k.label = QStringLiteral("Se %1 · Im %2").arg(*se).arg(*im) +
                                  (w.value(QStringLiteral("name")).toString().isEmpty()
                                       ? QString()
                                       : QStringLiteral(" · ") + w.value(QStringLiteral("name")).toString());
                        it.image = int(s.images.size());
                        s.images << k;
                    }
            }
            it.explainers = explainers.value(a.card.sentenceId);
            (impression ? s.impression : s.findings) << it;
        } else if (a.component == QLatin1String("NegativeChip")) {
            s.negatives << it;
        } else if (a.component == QLatin1String("Recommendation")) {
            it.title = a.card.quote;
            s.recommendations << it;
        } else if (a.component == QLatin1String("Note")) {
            s.other << it;
        }
    }
    QString why;
    if (!exporting::writePdf(s, path, &why)) {
        setError(why);
        return {};
    }
    setNotice(tr("Exported %1").arg(QDir::toNativeSeparators(path)));
    emit exported(path);
    return path;
}

void AppController::reset() {
    cancelStream();
    session_.reset();
    study_.reset();
    slices_->setStudy(nullptr);
    base_.clear();
    transcription_.clear();
    spans_.clear();
    payloadBytes_.clear();
    setProgram(QString());
    setIngestStep({});
    monid_.cancel();
    lookups_.clear();
    lookupDraft_.clear();
    emit lookupsChanged();
    emit studyChanged();
    emit reportChanged();
}

// ─── Monid lookups ───────────────────────────────────────────────────────────────────────────────

namespace {
QString lookupKey(monid::Source s, const QString& term) { return monid::sourceKey(s) + QLatin1Char(':') + term; }
}  // namespace

void AppController::prepareLookup(const QString& source, const QString& statementId) {
    const auto src = monid::sourceFromKey(source);
    if (!src) return;
    // Only a term the guard has checked: a Term or Explainer whose term is, word for word, in the
    // redacted sentence it names.
    const cards::Assessed* a = assessment_.byStatement(statementId);
    if (!a || a->partial || !a->verdict.passed ||
        (a->component != QLatin1String("Term") && a->component != QLatin1String("Explainer"))) {
        setNotice(tr("Only a term on a verified card can be looked up."));
        return;
    }
    const QString term = a->card.quote.trimmed();
    QString why;
    if (!monid::termAllowed(term, &why)) {
        setNotice(why);
        return;
    }
    if (!monid_.replaying() && !settings_->hasMonidKey()) {
        setNotice(tr("Add a Monid key in Settings to look terms up."));
        return;
    }
    // The term is in the report's language: the Wikipedia edition and Scholar's language follow it.
    const QString lang = session_ ? session_->pack().lang : QStringLiteral("en");
    lookupRequest_ = monid::makeRequest(*src, term, settings_->monidBaseUrl(), lang);
    lookupDraft_ = {{QStringLiteral("source"), monid::sourceKey(*src)},
                    {QStringLiteral("sourceName"), monid::sourceName(*src)},
                    {QStringLiteral("term"), term},
                    {QStringLiteral("url"), lookupRequest_.url.toString()},
                    {QStringLiteral("body"), QString::fromUtf8(lookupRequest_.body)},
                    {QStringLiteral("bytes"), int(lookupRequest_.body.size())},
                    {QStringLiteral("price"), monid::kPrice}};
    emit lookupsChanged();
}

void AppController::confirmLookup() {
    if (lookupDraft_.isEmpty()) return;
    // One lookup at a time: one still waiting is dropped.
    for (auto it = lookups_.begin(); it != lookups_.end();) {
        if (it->toMap().value(QStringLiteral("state")) == QLatin1String("loading"))
            it = lookups_.erase(it);
        else
            ++it;
    }
    lookups_.insert(lookupKey(lookupRequest_.source, lookupRequest_.term),
                    QVariantMap{{QStringLiteral("state"), QStringLiteral("loading")},
                                {QStringLiteral("source"), monid::sourceKey(lookupRequest_.source)},
                                {QStringLiteral("sourceName"), monid::sourceName(lookupRequest_.source)},
                                {QStringLiteral("term"), lookupRequest_.term}});
    lookupDraft_.clear();
    emit lookupsChanged();
    monid_.setKey(settings_->monidKey());
    monid_.run(lookupRequest_);
}

void AppController::cancelLookup() {
    if (lookupDraft_.isEmpty()) return;
    lookupDraft_.clear();
    emit lookupsChanged();
}

void AppController::onLookup(const monid::Result& r) {
    QVariantList papers;
    for (const monid::Paper& p : r.papers)
        papers << QVariantMap{{QStringLiteral("title"), p.title},
                              {QStringLiteral("link"), p.link},
                              {QStringLiteral("info"), p.info},
                              {QStringLiteral("citedBy"), p.citedBy}};
    lookups_.insert(lookupKey(r.source, r.term),
                    QVariantMap{{QStringLiteral("state"), r.ok() ? QStringLiteral("done") : QStringLiteral("failed")},
                                {QStringLiteral("source"), monid::sourceKey(r.source)},
                                {QStringLiteral("sourceName"), monid::sourceName(r.source)},
                                {QStringLiteral("term"), r.term},
                                {QStringLiteral("title"), r.title},
                                {QStringLiteral("link"), r.link},
                                {QStringLiteral("text"), r.text},
                                {QStringLiteral("papers"), papers},
                                {QStringLiteral("error"), r.error},
                                {QStringLiteral("cost"), r.cost}});
    emit lookupsChanged();
}

}  // namespace btr
