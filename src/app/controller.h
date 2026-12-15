// SPDX-License-Identifier: MIT
// The app: import, ingest, redaction, the payload, the stream, the guard over every card, the
// follow-ups, the tools and the export. QML sees it as the `App` singleton.
#pragma once

#include <QtQml/qqmlregistration.h>
#include <QElapsedTimer>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <memory>

#include "lang/languagepack.h"
#include "llm/client.h"
#include "llm/payload.h"
#include "llm/recording.h"
#include "monid/lookup.h"
#include "openui/session.h"
#include "settings.h"
#include "viewer/slicesource.h"

class OpenUILibrary;
class OpenUIRenderer;
class OpenUIFutureTools;
class QQmlEngine;
class QJSEngine;

namespace btr {

class ThumbnailProvider;

class AppController : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(App)
    QML_SINGLETON
    Q_PROPERTY(QObject* library READ libraryObject CONSTANT)
    Q_PROPERTY(QObject* tools READ toolsObject CONSTANT)
    Q_PROPERTY(btr::SliceSource* slices READ slices CONSTANT)
    Q_PROPERTY(btr::AppSettings* settings READ settings CONSTANT)
    Q_PROPERTY(QObject* renderer READ rendererObject WRITE setRendererObject NOTIFY rendererChanged)
    Q_PROPERTY(bool demo READ demo CONSTANT)
    Q_PROPERTY(QString version READ version CONSTANT)
    // Where the user is: empty, workspace; and the ingest step shown over the workspace:
    // "", transcription, redaction, inspect.
    Q_PROPERTY(QString ingestStep READ ingestStep NOTIFY ingestChanged)
    Q_PROPERTY(QString busy READ busy NOTIFY busyChanged)  // what is running, for a status line
    // Study
    Q_PROPERTY(bool hasStudy READ hasStudy NOTIFY studyChanged)
    Q_PROPERTY(QString studyDescription READ studyDescription NOTIFY studyChanged)
    Q_PROPERTY(QString studySummary READ studySummary NOTIFY studyChanged)
    Q_PROPERTY(double studyProgress READ studyProgress NOTIFY studyProgressChanged)
    Q_PROPERTY(QVariantList skipped READ skipped NOTIFY studyChanged)
    Q_PROPERTY(QVariantList seriesList READ seriesList NOTIFY studyChanged)
    // Report
    Q_PROPERTY(bool hasReport READ hasReport NOTIFY reportChanged)
    Q_PROPERTY(QString transcription READ transcription NOTIFY ingestChanged)
    Q_PROPERTY(QString transcriptionOrigin READ transcriptionOrigin NOTIFY ingestChanged)
    Q_PROPERTY(QVariantList spans READ spans NOTIFY spansChanged)
    Q_PROPERTY(QString redactedText READ redactedText NOTIFY spansChanged)
    Q_PROPERTY(QString payload READ payload NOTIFY payloadChanged)
    Q_PROPERTY(int payloadBytes READ payloadBytes NOTIFY payloadChanged)
    Q_PROPERTY(QString payloadUrl READ payloadUrl NOTIFY payloadChanged)
    Q_PROPERTY(QVariantList sentences READ sentences NOTIFY guardChanged)
    // The program and the stream
    Q_PROPERTY(QString previousProgram READ previousProgram NOTIFY programChanged)
    Q_PROPERTY(QString response READ response NOTIFY responseChanged)
    Q_PROPERTY(bool streaming READ streaming NOTIFY streamingChanged)
    Q_PROPERTY(bool hasCards READ hasCards NOTIFY guardChanged)
    // The guard
    Q_PROPERTY(QVariantMap verdicts READ verdicts NOTIFY guardChanged)
    Q_PROPERTY(int verified READ verified NOTIFY guardChanged)
    Q_PROPERTY(int failed READ failed NOTIFY guardChanged)
    Q_PROPERTY(int unmapped READ unmapped NOTIFY guardChanged)
    Q_PROPERTY(int checking READ checking NOTIFY guardChanged)
    Q_PROPERTY(QString guardText READ guardText NOTIFY guardChanged)
    Q_PROPERTY(QVariantList problems READ problems NOTIFY guardChanged)
    Q_PROPERTY(QStringList unmappedSentences READ unmappedSentences NOTIFY guardChanged)
    Q_PROPERTY(QVariantList blockedActions READ blockedActions NOTIFY guardChanged)
    // State mirrored from the renderer's store
    Q_PROPERTY(int series READ series NOTIFY stateChanged)
    Q_PROPERTY(int image READ image NOTIFY stateChanged)
    Q_PROPERTY(QVariant window READ window NOTIFY stateChanged)
    Q_PROPERTY(QString layout READ layout NOTIFY stateChanged)
    Q_PROPERTY(QString activeSentence READ activeSentence NOTIFY stateChanged)
    Q_PROPERTY(QString audience READ audience NOTIFY audienceChanged)
    Q_PROPERTY(QString lang READ lang NOTIFY audienceChanged)
    Q_PROPERTY(QStringList languages READ languages CONSTANT)
    Q_PROPERTY(QVariantList windowPresets READ windowPresets NOTIFY presetsChanged)
    Q_PROPERTY(QVariantMap pins READ pins NOTIFY pinsChanged)
    Q_PROPERTY(QVariantMap reviewed READ reviewed NOTIFY pinsChanged)
    // The model
    Q_PROPERTY(QString modelLabel READ modelLabel NOTIFY endpointChanged)
    Q_PROPERTY(bool local READ local NOTIFY endpointChanged)
    // Failures
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(bool canRetry READ canRetry NOTIFY errorChanged)
    Q_PROPERTY(bool canReplay READ canReplay NOTIFY errorChanged)
    Q_PROPERTY(QString notice READ notice NOTIFY noticeChanged)
    Q_PROPERTY(QString closingLine READ closingLine NOTIFY audienceChanged)
    // In the demo: the questions a reply was recorded for, in this audience and language, as a person
    // would type them (not the app's own "Patient view" or a Term's "Explain ...").
    Q_PROPERTY(QStringList demoQuestions READ demoQuestions NOTIFY audienceChanged)  // the app's line under patient text
    Q_PROPERTY(QString guardLogFolder READ guardLogFolder CONSTANT)
    // Monid lookups. lookups: "<source>:<term>" -> {state: loading|done|failed, source, sourceName,
    // term, title, link, text, papers: [{title, link, info, citedBy}], error, cost}. lookupDraft: the
    // request waiting to be confirmed, {source, sourceName, term, url, body, bytes, price}; empty when
    // there is none.
    Q_PROPERTY(QVariantMap lookups READ lookups NOTIFY lookupsChanged)
    Q_PROPERTY(QVariantMap lookupDraft READ lookupDraft NOTIFY lookupsChanged)

public:
    struct Options {
        bool demo = false;
        bool keychain = true;
        QString settingsPath;  // tests
        QString dataDir;       // logs, recordings, exports; tests
    };
    AppController(QQmlEngine& engine, const Options& options, QObject* parent = nullptr);
    ~AppController() override;
    static AppController* instance();
    static AppController* create(QQmlEngine*, QJSEngine*);

    [[nodiscard]] QObject* libraryObject() const;
    [[nodiscard]] OpenUILibrary* library() const { return library_; }
    [[nodiscard]] QObject* toolsObject() const;
    [[nodiscard]] SliceSource* slices() const { return slices_; }
    [[nodiscard]] AppSettings* settings() const { return settings_; }
    [[nodiscard]] QObject* rendererObject() const;
    void setRendererObject(QObject* r);
    [[nodiscard]] bool demo() const { return options_.demo; }
    [[nodiscard]] QString version() const;
    [[nodiscard]] QString ingestStep() const { return ingestStep_; }
    [[nodiscard]] QString busy() const { return busy_; }

    [[nodiscard]] bool hasStudy() const { return study_ != nullptr; }
    [[nodiscard]] QString studyDescription() const;
    [[nodiscard]] QString studySummary() const;
    [[nodiscard]] double studyProgress() const { return studyProgress_; }
    [[nodiscard]] QVariantList skipped() const;
    [[nodiscard]] QVariantList seriesList() const;

    [[nodiscard]] bool hasReport() const { return session_ != nullptr; }
    [[nodiscard]] QString transcription() const { return transcription_; }
    [[nodiscard]] QString transcriptionOrigin() const { return transcriptionOrigin_; }
    [[nodiscard]] QVariantList spans() const;
    [[nodiscard]] QString redactedText() const;
    [[nodiscard]] QString payload() const { return QString::fromUtf8(payloadBytes_); }
    [[nodiscard]] int payloadBytes() const { return int(payloadBytes_.size()); }
    [[nodiscard]] QString payloadUrl() const;
    [[nodiscard]] QVariantList sentences() const;

    [[nodiscard]] QString previousProgram() const { return previousProgram_; }
    [[nodiscard]] QString response() const { return response_; }
    [[nodiscard]] bool streaming() const { return streaming_; }
    [[nodiscard]] bool hasCards() const { return !assessment_.cards.isEmpty(); }

    [[nodiscard]] QVariantMap verdicts() const { return verdicts_; }
    [[nodiscard]] int verified() const { return assessment_.summary.verified; }
    [[nodiscard]] int failed() const { return assessment_.summary.failed; }
    /// Coverage is a property of a whole reply: counted once the stream has ended.
    [[nodiscard]] int unmapped() const { return hasCards() && !streaming_ ? assessment_.summary.unmapped : 0; }
    [[nodiscard]] int checking() const;
    [[nodiscard]] QString guardText() const;
    [[nodiscard]] QVariantList problems() const;
    [[nodiscard]] QStringList unmappedSentences() const;
    [[nodiscard]] QVariantList blockedActions() const { return blocked_; }

    [[nodiscard]] int series() const;
    [[nodiscard]] int image() const;
    [[nodiscard]] QVariant window() const;
    [[nodiscard]] QString layout() const;
    [[nodiscard]] QString activeSentence() const;
    [[nodiscard]] QString audience() const { return audience_; }
    [[nodiscard]] QString lang() const { return lang_; }
    [[nodiscard]] QStringList languages() const;
    [[nodiscard]] QVariantList windowPresets() const;
    [[nodiscard]] QVariantMap pins() const { return pins_; }
    [[nodiscard]] QVariantMap reviewed() const { return reviewed_; }

    [[nodiscard]] QString modelLabel() const;
    [[nodiscard]] bool local() const;
    [[nodiscard]] QString error() const { return error_; }
    [[nodiscard]] bool canRetry() const { return !error_.isEmpty() && session_ != nullptr && !options_.demo; }
    [[nodiscard]] bool canReplay() const;
    [[nodiscard]] QString notice() const { return notice_; }
    [[nodiscard]] QString closingLine() const;
    [[nodiscard]] QString guardLogFolder() const;
    [[nodiscard]] QVariantMap lookups() const { return lookups_; }
    [[nodiscard]] QVariantMap lookupDraft() const { return lookupDraft_; }

    // ── import and ingest ──
    Q_INVOKABLE void openStudy(const QString& pathOrUrl);
    Q_INVOKABLE void openDemo();
    Q_INVOKABLE void pasteReport(const QString& text);
    Q_INVOKABLE void openReport(const QString& pathOrUrl);
    Q_INVOKABLE void confirmTranscription(const QString& text);
    Q_INVOKABLE void setSpanRedacted(int index, bool redact);
    Q_INVOKABLE void confirmRedaction();
    Q_INVOKABLE void backToRedaction();
    Q_INVOKABLE void cancelIngest();
    // ── the model ──
    Q_INVOKABLE void send();
    Q_INVOKABLE void retry();
    Q_INVOKABLE void replayOffline();
    Q_INVOKABLE void cancelStream();
    Q_INVOKABLE void ask(const QString& text);
    [[nodiscard]] QStringList demoQuestions() const;
    Q_INVOKABLE void handleAction(const QVariantMap& event);
    Q_INVOKABLE void setAudience(const QString& audience);
    Q_INVOKABLE void togglePatientView();
    Q_INVOKABLE void setLang(const QString& lang);
    // ── the workspace ──
    Q_INVOKABLE void activateCard(const QString& statementId);
    Q_INVOKABLE void activateSentence(const QString& sentenceId);
    Q_INVOKABLE void nextFinding(int direction);
    Q_INVOKABLE void pinCard(const QString& cardId);
    Q_INVOKABLE void unpinCard(const QString& cardId);
    Q_INVOKABLE void markReviewed(const QString& cardId, bool reviewed = true);
    Q_INVOKABLE void stepImage(int delta);
    Q_INVOKABLE void cycleWindow(int direction = 1);
    Q_INVOKABLE void setWindowPreset(const QString& name);
    Q_INVOKABLE void setWindowValues(double width, double level);
    Q_INVOKABLE void setLayoutKey(int key);
    Q_INVOKABLE void setState(const QString& name, const QVariant& value);
    Q_INVOKABLE QVariantMap resolveWindow(const QVariant& value) const;
    Q_INVOKABLE QString exportSummary(const QString& pathOrUrl = QString());
    Q_INVOKABLE QString defaultExportPath() const;
    Q_INVOKABLE void dismissError();
    Q_INVOKABLE QVariantMap cardInfo(const QString& statementId) const;
    Q_INVOKABLE QString sentenceText(const QString& sentenceId) const;
    Q_INVOKABLE void reset();
    // ── Monid lookups ──
    /// Shows what a lookup of a verified Term's or Explainer's term would send (`source`: wikipedia,
    /// scholar). Nothing is sent until confirmLookup().
    Q_INVOKABLE void prepareLookup(const QString& source, const QString& statementId);
    Q_INVOKABLE void confirmLookup();
    Q_INVOKABLE void cancelLookup();

    // For tests, the CLI and the capture script
    [[nodiscard]] const cards::Assessment& assessment() const { return assessment_; }
    [[nodiscard]] Session* session() const { return session_.get(); }
    [[nodiscard]] QString program() const { return program_; }
    [[nodiscard]] QString guardLogPath() const { return guardLog_; }
    [[nodiscard]] QString recordingsDir() const;
    /// Loads a study synchronously (the demo, tests).
    bool loadStudyNow(const QString& path, QString* error);
    /// The demo's replay, driven from outside by a virtual clock (--capture).
    void setVirtualClock(bool on) {
        virtualClock_ = on;
        monid_.setVirtualClock(on);
    }
    void advanceReplay(qint64 ms);
    [[nodiscard]] bool replaying() const { return replayer_ != nullptr && !replayer_->done(); }

signals:
    void rendererChanged();
    void ingestChanged();
    void busyChanged();
    void studyChanged();
    void studyProgressChanged();
    void reportChanged();
    void spansChanged();
    void payloadChanged();
    void programChanged();
    void responseChanged();
    void streamingChanged();
    void guardChanged();
    void stateChanged();
    void audienceChanged();
    void presetsChanged();
    void pinsChanged();
    void endpointChanged();
    void errorChanged();
    void noticeChanged();
    void questionAsked(const QString& question);  // every question ask() takes, as typed (trimmed)
    /// A card was activated: the report pane pulses the sentence, the viewer animates.
    void cardActivated(const QString& statementId, const QString& sentenceId);
    /// After a follow-up: the card to bring into view (the first it broke, else the first it added).
    void focusRequested(const QString& statementId);
    /// The stream ended and the final guard pass ran.
    void settled();
    void exported(const QString& path);
    void lookupsChanged();

private:
    enum class Kind { First, FollowUp, Correction, PatientView };
    void setIngestStep(const QString& s);
    void setBusy(const QString& b);
    void setError(const QString& e);
    void setNotice(const QString& n);
    void studyLoaded(std::shared_ptr<Study> study);
    void reportReady(const QString& text, const QString& origin, bool needsReview);
    void rebuildSession();
    void rebuildPayload();
    void startRequest(const QJsonArray& messages, Kind kind, const QString& followUp);
    void startReplay(const llm::Recording& rec, Kind kind);
    void onDelta(const QString& text);
    void onFinished(qint64 firstMs, qint64 totalMs);
    void onFailed(const QString& message);
    void runGuard(bool final);
    void logGuard(qint64 firstMs, qint64 totalMs);
    void onRendererState();
    void setProgram(const QString& program);
    QJsonArray conversation(const QString& followUp) const;
    bool findReplay(const QJsonArray& messages, llm::Recording* rec) const;
    void loadSidecar();
    void saveSidecar() const;
    QString sidecarPath() const;
    QJsonValue toolListSeries() const;
    QJsonValue toolSeriesInfo(const QJsonObject& args) const;
    QJsonValue toolPin(const QJsonObject& args);
    QJsonValue toolReviewed(const QJsonObject& args);
    QJsonValue toolExport(const QJsonObject& args);
    const LanguagePack& textPack() const;
    QString dataDir() const;

    Options options_;
    QQmlEngine& engine_;
    OpenUILibrary* library_ = nullptr;
    OpenUIFutureTools* tools_ = nullptr;
    SliceSource* slices_ = nullptr;
    ThumbnailProvider* thumbnails_ = nullptr;  // owned by the engine
    AppSettings* settings_ = nullptr;
    QPointer<OpenUIRenderer> renderer_;
    PackRegistry packs_;
    llm::Client client_;
    std::unique_ptr<llm::Replayer> replayer_;
    bool virtualClock_ = false;
    qint64 virtualNow_ = 0, replayStart_ = 0;  // ms on the capture's clock

    QString ingestStep_, busy_, error_, notice_;
    std::shared_ptr<Study> study_;
    double studyProgress_ = 0;
    QString transcription_, transcriptionOrigin_;
    std::unique_ptr<Session> session_;
    QList<deid::Span> spans_;
    QByteArray payloadBytes_;
    QJsonArray messages_;

    // Programs: base (the app's), then the merged program per audience.
    QString base_, program_, clinicianProgram_, patientProgram_;
    QString previousProgram_, response_;
    bool streaming_ = false;
    Kind kind_ = Kind::First;
    QString pendingFollowUp_;
    QList<llm::Turn> turns_;
    int corrections_ = 0;
    bool firstDone_ = false;
    QTimer guardTimer_;
    QElapsedTimer streamClock_;

    cards::Assessment assessment_;
    QHash<QString, QString> beforeStream_;  // statement -> what it showed, when the stream began
    QHash<QString, QString> cardSnapshot() const;
    QVariantMap verdicts_;
    QVariantList blocked_;
    QString audience_ = QStringLiteral("clinician"), lang_ = QStringLiteral("en");
    QVariantMap state_;
    QVariantMap pins_, reviewed_;
    QString guardLog_;

    monid::Client monid_;
    monid::Request lookupRequest_;  // what lookupDraft_ shows, byte for byte
    QVariantMap lookups_, lookupDraft_;
    void onLookup(const monid::Result& r);
};

}  // namespace btr
