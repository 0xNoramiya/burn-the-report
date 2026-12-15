// SPDX-License-Identifier: MIT
// Looking a term up through Monid (monid.ai): Wikipedia for what a word means, Google Scholar for
// papers about it. Only the term is sent: a few words the guard found verbatim in a verified card's
// sentence, letters only. Nothing else from the report, no images, no numbers. The request is shown
// byte for byte and confirmed before it goes, and what comes back is never checked by the guard,
// because it is not from the report: the app labels it that way wherever it is shown.
#pragma once

#include <QElapsedTimer>
#include <QJsonObject>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QUrl>
#include <optional>

class QNetworkReply;

namespace btr::monid {

enum class Source { Wikipedia, Scholar };
QString sourceKey(Source s);  // "wikipedia", "scholar"
std::optional<Source> sourceFromKey(const QString& key);
/// "Wikipedia", "Google Scholar": names of the sources, as text.
QString sourceName(Source s);

inline constexpr const char* kBaseUrl = "https://api.monid.ai";
/// The most one lookup may cost, in US dollars. Monid refuses a run estimated above it.
inline constexpr double kMaxCost = 0.001;
/// What each lookup costs, from Monid's catalog (litescrape, per call), in US dollars.
inline constexpr double kPrice = 0.00015;

/// Whether `term` may be sent: letters (any script), spaces, hyphens and apostrophes; 2 to 60
/// characters; at most 6 words. No digits, so no sizes, dates, image numbers or record numbers.
bool termAllowed(const QString& term, QString* why = nullptr);

struct Request {
    Source source = Source::Wikipedia;
    QString term;
    QUrl url;          // POST <base>/v1/run
    QByteArray body;   // exactly what is posted
    QString provider;  // litescrape
    QString endpoint;  // /wikipedia/article, /google/scholar
};
/// `lang`: the Wikipedia edition, and Google Scholar's interface language.
Request makeRequest(Source source, const QString& term, const QString& baseUrl = QString::fromLatin1(kBaseUrl),
                    const QString& lang = QStringLiteral("en"));

struct Paper {
    QString title, link, info;  // info: "MR Bullock, R Chesnut… - Neurosurgery, 2006 - academic.oup.com"
    int citedBy = -1;
};

struct Result {
    Source source = Source::Wikipedia;
    QString term;
    QString title, link, text;  // Wikipedia: the article and its lead paragraph
    QList<Paper> papers;        // Google Scholar: the first three
    QString runId;
    double cost = 0;  // as Monid billed it, in US dollars
    QString error;    // empty: it worked
    [[nodiscard]] bool ok() const { return error.isEmpty(); }
};

/// Reads a Monid run: the body of a completed POST /v1/run or GET /v1/runs/:id.
Result parseRun(Source source, const QString& term, const QJsonObject& run);

/// The first paragraph of a Wikipedia article, cut at the end of a sentence to at most `max`
/// characters.
QString lead(const QString& articleText, int max = 600);

/// Runs lookups against Monid, or replays recorded runs (the demo: no key, no network).
class Client : public QObject {
    Q_OBJECT

public:
    explicit Client(QObject* parent = nullptr);
    void setKey(const QString& key) { key_ = key; }
    /// Recorded runs, as `<source>-<term with dashes>.json` (the demo). Empty: live.
    void setReplayDir(const QString& dir) { replayDir_ = dir; }
    [[nodiscard]] bool replaying() const { return !replayDir_.isEmpty(); }
    /// In a replay, how long the recorded answer takes to arrive.
    void setReplayDelay(qint64 ms) { replayDelay_ = ms; }
    /// Replays wait for advanceTo() instead of a timer (--capture).
    void setVirtualClock(bool on) { virtualClock_ = on; }
    void advanceTo(qint64 ms);
    /// How often an unfinished run is asked about, and how long the app waits in all.
    void setPolling(int intervalMs, int timeoutMs);
    [[nodiscard]] bool busy() const { return busy_; }
    QNetworkAccessManager* network() { return &nam_; }

    void run(const Request& request);
    void cancel();

signals:
    void finished(const btr::monid::Result& result);
    void busyChanged();

private:
    void replay(const Request& request);
    void onReply(QNetworkReply* reply);
    void poll();
    void finish(const Result& result);
    QNetworkAccessManager nam_;
    QPointer<QNetworkReply> reply_;
    QString key_, replayDir_;
    qint64 replayDelay_ = 1500;
    bool virtualClock_ = false;
    qint64 virtualNow_ = 0, dueAt_ = -1;
    Result pending_;  // a replayed result, waiting for its time
    Request current_;
    QString runId_;
    QTimer pollTimer_;
    QElapsedTimer started_;
    int pollInterval_ = 2000, timeout_ = 90000;
    bool busy_ = false;
    int generation_ = 0;  // which run a replay timer belongs to
};

}  // namespace btr::monid
