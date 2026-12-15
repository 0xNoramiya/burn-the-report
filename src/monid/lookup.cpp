// SPDX-License-Identifier: MIT
#include "lookup.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QUuid>

namespace btr::monid {

namespace {
QString tr(const char* s) { return QCoreApplication::translate("btr::monid", s); }

const QStringList kUnfinished{QStringLiteral("READY"), QStringLiteral("RUNNING"), QStringLiteral("STOPPING")};

QString replayFile(Source s, const QString& term) {
    QString slug = term.toLower().trimmed();
    slug.replace(QRegularExpression(QStringLiteral("[\\s']+")), QStringLiteral("-"));
    return sourceKey(s) + QLatin1Char('-') + slug + QStringLiteral(".json");
}

/// The cost Monid reports for a run, in US dollars.
double billed(const QJsonObject& run) {
    const QJsonObject reported = run.value("billing").toObject().value("reportedCost").toObject();
    if (reported.contains(QLatin1String("value"))) {
        const double v = reported.value("value").toDouble();
        return reported.value("unit").toString() == QLatin1String("MICRO_DOLLAR") ? v / 1e6 : v;
    }
    return run.value("price").toObject().value("amount").toObject().value("value").toDouble();
}

QString message(const QJsonObject& o) {
    QString m = o.value("message").toString();
    if (m.isEmpty()) m = o.value("error").toObject().value("message").toString();
    if (m.isEmpty()) m = o.value("error").toString();
    return m.left(300);
}
}  // namespace

QString sourceKey(Source s) {
    return s == Source::Wikipedia ? QStringLiteral("wikipedia") : QStringLiteral("scholar");
}

std::optional<Source> sourceFromKey(const QString& key) {
    if (key == QLatin1String("wikipedia")) return Source::Wikipedia;
    if (key == QLatin1String("scholar")) return Source::Scholar;
    return std::nullopt;
}

QString sourceName(Source s) {
    return s == Source::Wikipedia ? QStringLiteral("Wikipedia") : QStringLiteral("Google Scholar");
}

bool termAllowed(const QString& term, QString* why) {
    auto no = [why](const QString& w) {
        if (why) *why = w;
        return false;
    };
    const QString t = term.trimmed();
    if (t.size() < 2) return no(tr("The term is too short to look up."));
    if (t.size() > 60) return no(tr("Only a term of up to 60 characters is looked up."));
    for (const QChar c : t) {
        if (c.isLetter() || c == QLatin1Char(' ') || c == QLatin1Char('-') || c == QLatin1Char('\'') ||
            c == QChar(0x2019) || c.category() == QChar::Mark_NonSpacing)
            continue;
        if (c.isDigit()) return no(tr("A term with a number in it is not looked up: numbers stay on this computer."));
        return no(tr("Only letters, spaces, hyphens and apostrophes are looked up."));
    }
    if (t.split(QLatin1Char(' '), Qt::SkipEmptyParts).size() > 6) return no(tr("Only a term of up to six words is looked up."));
    return true;
}

Request makeRequest(Source source, const QString& term, const QString& baseUrl, const QString& lang) {
    Request r;
    r.source = source;
    r.term = term.trimmed();
    QString base = baseUrl.trimmed();
    while (base.endsWith(QLatin1Char('/'))) base.chop(1);
    r.url = QUrl(base + QStringLiteral("/v1/run"));
    r.provider = QStringLiteral("litescrape");
    QJsonObject query;
    if (source == Source::Wikipedia) {
        r.endpoint = QStringLiteral("/wikipedia/article");
        query = {{"title", r.term}, {"language", lang}};
    } else {
        r.endpoint = QStringLiteral("/google/scholar");
        query = {{"q", r.term}, {"hl", lang}, {"limit", 3}};
    }
    const QJsonObject body{{"provider", r.provider},
                           {"endpoint", r.endpoint},
                           {"input", QJsonObject{{"queryParams", query}}},
                           {"maxCost", kMaxCost},
                           {"tag", "burn-the-report"}};
    r.body = QJsonDocument(body).toJson(QJsonDocument::Compact);
    return r;
}

QString lead(const QString& articleText, int max) {
    QString p = articleText.section(QLatin1Char('\n'), 0, 0, QString::SectionSkipEmpty).simplified();
    if (p.size() <= max) return p;
    // The last sentence end that fits; failing that, the last space.
    static const QRegularExpression end(QStringLiteral("[.!?](?=\\s)"));
    qsizetype cut = -1;
    for (auto it = end.globalMatch(p); it.hasNext();) {
        const auto m = it.next();
        if (m.capturedEnd() > max) break;
        cut = m.capturedEnd();
    }
    if (cut > max / 3) return p.left(cut);
    const qsizetype space = p.lastIndexOf(QLatin1Char(' '), max - 1);
    return p.left(space > 0 ? space : max) + QChar(0x2026);
}

Result parseRun(Source source, const QString& term, const QJsonObject& run) {
    Result r;
    r.source = source;
    r.term = term;
    r.runId = run.value("runId").toString();
    r.cost = billed(run);
    const QString status = run.value("status").toString();
    if (status == QLatin1String("BLOCKED")) {
        r.error = tr("A spending limit on your Monid workspace blocked this lookup.");
        return r;
    }
    if (status == QLatin1String("TIMED_OUT")) {
        r.error = tr("%1 took too long to answer. Monid does not charge for that.").arg(sourceName(source));
        r.cost = 0;
        return r;
    }
    if (status != QLatin1String("COMPLETED")) {
        const QString m = message(run);
        r.error = m.isEmpty() ? tr("The lookup ended as %1.").arg(status.isEmpty() ? tr("unknown") : status.toLower())
                              : tr("The lookup failed: %1").arg(m);
        return r;
    }
    const QJsonObject out = run.value("output").toObject();
    if (source == Source::Wikipedia) {
        const QJsonObject a = out.value("article").toObject();
        r.title = a.value("title").toString();
        r.link = a.value("link").toString();
        r.text = lead(a.value("text").toString());
        if (r.text.isEmpty()) r.error = tr("Wikipedia has no article for “%1”.").arg(term);
    } else {
        const QJsonArray list = out.value("articles").toArray();
        for (const QJsonValue& v : list) {
            const QJsonObject a = v.toObject();
            Paper p;
            p.title = a.value("title").toString().simplified();
            p.link = a.value("link").toString();
            if (p.link.isEmpty()) p.link = a.value("full_text_url").toString();
            p.info = a.value("publication_info").toString().simplified();
            if (a.value("cited_by_count").isDouble()) p.citedBy = a.value("cited_by_count").toInt();
            if (!p.title.isEmpty()) r.papers << p;
            if (r.papers.size() == 3) break;
        }
        if (r.papers.isEmpty()) r.error = tr("Google Scholar found no papers for “%1”.").arg(term);
    }
    // Only web links are kept: the app opens them in the browser.
    auto web = [](const QString& u) {
        const QUrl url(u);
        return url.isValid() && (url.scheme() == QLatin1String("https") || url.scheme() == QLatin1String("http")) ? u : QString();
    };
    r.link = web(r.link);
    for (Paper& p : r.papers) p.link = web(p.link);
    return r;
}

Client::Client(QObject* parent) : QObject(parent) {
    // Every request goes to Monid, and nowhere else.
    nam_.setRedirectPolicy(QNetworkRequest::ManualRedirectPolicy);
    pollTimer_.setSingleShot(true);
    connect(&pollTimer_, &QTimer::timeout, this, &Client::poll);
}

void Client::setPolling(int intervalMs, int timeoutMs) {
    pollInterval_ = intervalMs;
    timeout_ = timeoutMs;
}

void Client::run(const Request& request) {
    cancel();
    ++generation_;
    current_ = request;
    runId_.clear();
    busy_ = true;
    emit busyChanged();
    if (replaying()) {
        replay(request);
        return;
    }
    if (key_.isEmpty()) {
        Result r;
        r.source = request.source;
        r.term = request.term;
        r.error = tr("Add a Monid key in Settings to look terms up.");
        finish(r);
        return;
    }
    QNetworkRequest req(request.url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setRawHeader("Authorization", "Bearer " + key_.toUtf8());
    // A retry of the same lookup is never charged twice.
    req.setRawHeader("idempotency-key", "burn-the-report-" + QUuid::createUuid().toByteArray(QUuid::WithoutBraces));
    req.setTransferTimeout(timeout_);
    started_.start();
    reply_ = nam_.post(req, request.body);
    connect(reply_, &QNetworkReply::finished, this, [this, r = reply_] { onReply(r); });
}

void Client::replay(const Request& request) {
    Result r;
    r.source = request.source;
    r.term = request.term;
    QFile f(QDir(replayDir_).filePath(replayFile(request.source, request.term)));
    if (!f.open(QIODevice::ReadOnly)) {
        r.error = tr("The demo has no recorded lookup for “%1”.").arg(request.term);
    } else {
        r = parseRun(request.source, request.term, QJsonDocument::fromJson(f.readAll()).object());
    }
    pending_ = r;
    if (virtualClock_) {
        dueAt_ = virtualNow_ + replayDelay_;
    } else {
        dueAt_ = -1;
        QTimer::singleShot(replayDelay_, this, [this, g = generation_] {
            if (busy_ && g == generation_) finish(pending_);
        });
    }
}

void Client::advanceTo(qint64 ms) {
    virtualNow_ = ms;
    if (busy_ && dueAt_ >= 0 && ms >= dueAt_) {
        dueAt_ = -1;
        finish(pending_);
    }
}

void Client::onReply(QNetworkReply* reply) {
    reply->deleteLater();
    if (reply != reply_) return;  // cancelled
    reply_ = nullptr;
    Result r;
    r.source = current_.source;
    r.term = current_.term;
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray bytes = reply->readAll();
    const QJsonObject o = QJsonDocument::fromJson(bytes).object();
    if (status >= 300 && status < 400) {
        r.error = tr("Monid answered with a redirect. Burn the Report only talks to Monid, so it did not follow it.");
    } else if (status == 401 || status == 403) {
        r.error = tr("Monid did not accept the key. Check it in Settings.");
    } else if (status == 402) {
        r.error = tr("Your Monid wallet is empty. Top it up at app.monid.ai/wallet.");
    } else if (status == 408) {
        r.error = tr("%1 took too long to answer. Monid does not charge for that.").arg(sourceName(current_.source));
    } else if (status == 429) {
        const QByteArray after = reply->rawHeader("Retry-After");
        r.error = after.isEmpty() ? tr("Monid is busy. Try again in a moment.")
                                  : tr("Monid is busy. Try again in %1 s.").arg(QString::fromLatin1(after));
    } else if (reply->error() != QNetworkReply::NoError && status == 0) {
        r.error = tr("Monid could not be reached: %1").arg(reply->errorString());
    } else if (status >= 400) {
        const QString m = message(o);
        r.error = tr("Monid answered HTTP %1: %2").arg(status).arg(m.isEmpty() ? reply->errorString() : m);
    } else if (status == 202 || kUnfinished.contains(o.value("status").toString())) {
        runId_ = o.value("runId").toString();
        if (runId_.isEmpty()) {
            r.error = tr("Monid started the lookup but gave no run to follow.");
        } else {
            pollTimer_.start(pollInterval_);
            return;
        }
    } else {
        r = parseRun(current_.source, current_.term, o);
    }
    finish(r);
}

void Client::poll() {
    if (!busy_ || runId_.isEmpty()) return;
    if (started_.elapsed() > timeout_) {
        Result r;
        r.source = current_.source;
        r.term = current_.term;
        r.error = tr("%1 took too long to answer.").arg(sourceName(current_.source));
        finish(r);
        return;
    }
    QUrl url = current_.url;
    url.setPath(url.path().replace(QRegularExpression(QStringLiteral("/v1/run$")), QStringLiteral("/v1/runs/")) + runId_);
    QNetworkRequest req(url);
    req.setRawHeader("Authorization", "Bearer " + key_.toUtf8());
    req.setTransferTimeout(30000);
    reply_ = nam_.get(req);
    connect(reply_, &QNetworkReply::finished, this, [this, r = reply_] { onReply(r); });
}

void Client::cancel() {
    pollTimer_.stop();
    dueAt_ = -1;
    if (reply_) {
        QNetworkReply* r = reply_;
        reply_ = nullptr;
        r->abort();
        r->deleteLater();
    }
    if (busy_) {
        busy_ = false;
        emit busyChanged();
    }
}

void Client::finish(const Result& result) {
    pollTimer_.stop();
    busy_ = false;
    emit busyChanged();
    emit finished(result);
}

}  // namespace btr::monid
