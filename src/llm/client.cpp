// SPDX-License-Identifier: MIT
#include "client.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QNetworkRequest>

namespace btr::llm {

bool Endpoint::isLocal() const {
    const QString host = QUrl(baseUrl).host();
    if (host.compare(QLatin1String("localhost"), Qt::CaseInsensitive) == 0) return true;
    const QHostAddress a(host);
    return !a.isNull() && a.isLoopback();
}

QUrl Endpoint::completionsUrl() const {
    QString base = baseUrl.trimmed();
    while (base.endsWith(QLatin1Char('/'))) base.chop(1);
    return QUrl(base + QStringLiteral("/chat/completions"));
}

QJsonObject requestBody(const Endpoint& endpoint, const QJsonArray& messages) {
    QJsonObject body{{"model", endpoint.model}, {"messages", messages}, {"stream", true}};
    if (endpoint.temperature) body.insert(QStringLiteral("temperature"), *endpoint.temperature);
    return body;
}

Client::Client(QObject* parent) : QObject(parent) {
    // Every request goes to the configured endpoint, and nowhere else.
    nam_.setRedirectPolicy(QNetworkRequest::ManualRedirectPolicy);
}

void Client::send(const QJsonArray& messages) {
    cancel();
    chunks_ = {};
    buffer_.clear();
    text_.clear();
    streamError_.clear();
    first_ = -1;
    const QUrl url = endpoint_.completionsUrl();
    if (!url.isValid() || (url.scheme() != QLatin1String("https") && url.scheme() != QLatin1String("http"))) {
        emit failed(tr("The endpoint address is not a valid http or https URL."));
        return;
    }
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setRawHeader("Accept", "text/event-stream");
    req.setTransferTimeout(120000);
    if (!endpoint_.apiKey.isEmpty()) req.setRawHeader("Authorization", "Bearer " + endpoint_.apiKey.toUtf8());
    const QJsonObject body = requestBody(endpoint_, messages);
    reply_ = nam_.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    clock_.start();
    emit busyChanged();
    connect(reply_, &QNetworkReply::readyRead, this, &Client::readEvents);
    connect(reply_, &QNetworkReply::finished, this, [this, r = reply_, body] {
        if (r != reply_) return;  // cancelled
        readEvents();
        const int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QUrl redirect = r->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
        if (status >= 300 && status < 400) {
            emit failed(tr("The endpoint answered with a redirect to %1. Burn the Report only talks to the "
                           "endpoint you configured, so it did not follow it.")
                            .arg(redirect.toString()));
        } else if (r->error() != QNetworkReply::NoError || status >= 400) {
            const QByteArray rest = buffer_ + r->readAll();
            emit failed(tr("HTTP %1: %2 %3").arg(status).arg(r->errorString(), QString::fromUtf8(rest.left(400))));
        } else if (!streamError_.isEmpty()) {
            // Some endpoints answer 200 and put the error in the stream (no credits, a bad model name).
            emit failed(tr("The endpoint reported an error: %1").arg(streamError_));
        } else if (text_.isEmpty()) {
            emit failed(tr("The model sent an empty reply."));
        } else {
            if (!recordDir_.isEmpty()) save(body);
            emit finished(text_, first_, clock_.elapsed());
        }
        r->deleteLater();
        reply_ = nullptr;
        emit busyChanged();
    });
}

void Client::readEvents() {
    if (!reply_) return;
    buffer_ += reply_->readAll();
    // Server-sent events: `data: {...}` lines; `data: [DONE]` ends the stream.
    qsizetype nl;
    while ((nl = buffer_.indexOf('\n')) >= 0) {
        QByteArray line = buffer_.left(nl).trimmed();
        buffer_.remove(0, nl + 1);
        if (!line.startsWith("data:")) continue;
        line = line.mid(5).trimmed();
        if (line == "[DONE]") continue;
        const QJsonObject o = QJsonDocument::fromJson(line).object();
        if (o.contains(QLatin1String("error")) && streamError_.isEmpty()) {
            const QJsonValue e = o.value("error");
            streamError_ = (e.isObject() ? e.toObject().value("message").toString() : e.toString()).left(400);
            if (streamError_.isEmpty()) streamError_ = QString::fromUtf8(line.left(400));
            continue;
        }
        const QString piece =
            o.value("choices").toArray().at(0).toObject().value("delta").toObject().value("content").toString();
        if (piece.isEmpty()) continue;
        if (first_ < 0) first_ = clock_.elapsed();
        text_ += piece;
        chunks_.append(QJsonObject{{"t", clock_.elapsed()}, {"text", piece}});
        emit delta(piece);
    }
}

void Client::cancel() {
    if (!reply_) return;
    QNetworkReply* r = reply_;
    reply_ = nullptr;
    r->abort();
    r->deleteLater();
    emit busyChanged();
}

void Client::save(const QJsonObject& body) {
    if (!QDir().mkpath(recordDir_)) {
        qWarning("burn-the-report: cannot create %s", qPrintable(recordDir_));
        return;
    }
    const QDateTime now = QDateTime::currentDateTimeUtc();
    QString path = QDir(recordDir_).filePath(now.toString(QStringLiteral("'stream-'yyyyMMdd-HHmmss'.jsonl'")));
    for (int n = 2; QFile::exists(path); ++n)
        path = QDir(recordDir_).filePath(now.toString(QStringLiteral("'stream-'yyyyMMdd-HHmmss'-%1.jsonl'")).arg(n));
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        qWarning("burn-the-report: cannot write %s", qPrintable(path));
        return;
    }
    // A recording holds what was sent (already redacted) and what came back: never the key, never
    // the original report.
    const QJsonObject meta{{"app", "burn-the-report"},
                           {"model", endpoint_.model},
                           {"local", endpoint_.isLocal()},
                           {"recorded", now.toString(Qt::ISODate)},
                           {"request", body}};
    f.write(QJsonDocument(meta).toJson(QJsonDocument::Compact) + '\n');
    for (const QJsonValue& c : std::as_const(chunks_))
        f.write(QJsonDocument(c.toObject()).toJson(QJsonDocument::Compact) + '\n');
    f.close();
    emit recorded(path);
}

}  // namespace btr::llm
