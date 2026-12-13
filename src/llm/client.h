// SPDX-License-Identifier: MIT
// A streaming client for OpenAI-compatible Chat Completions (server-sent events), after
// openui-qt's examples/chat. It talks to one endpoint only: redirects are refused, not followed.
#pragma once

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QUrl>
#include <optional>

namespace btr::llm {

/// Chosen from EVAL.md (checkpoint 3): the most faithful of the fast models.
inline constexpr const char* kDefaultModel = "google/gemini-3.5-flash-free";
/// The most faithful in EVAL.md, but about 26 s to its first card; Settings names it.
inline constexpr const char* kFaithfulModel = "google/gemini-4-hydrogen-free";

struct Endpoint {
    QString baseUrl = QStringLiteral("https://api.thesys.dev/v1");  // OpenUI Cloud
    QString model;
    QString apiKey;  // from the keychain or OPENUI_API_KEY; never written anywhere
    std::optional<double> temperature;  // unset: the model's default
    /// True for localhost and loopback addresses: nothing leaves the machine.
    [[nodiscard]] bool isLocal() const;
    [[nodiscard]] QUrl completionsUrl() const;
};

/// The request body as sent: what the payload inspector shows and what a recording keeps.
QJsonObject requestBody(const Endpoint& endpoint, const QJsonArray& messages);

class Client : public QObject {
    Q_OBJECT

public:
    explicit Client(QObject* parent = nullptr);
    void setEndpoint(const Endpoint& e) { endpoint_ = e; }
    [[nodiscard]] const Endpoint& endpoint() const { return endpoint_; }
    /// Where each exchange is saved as .jsonl (empty: not recorded).
    void setRecordDir(const QString& dir) { recordDir_ = dir; }
    [[nodiscard]] bool busy() const { return reply_ != nullptr; }
    /// The network manager, for tests that count requests.
    QNetworkAccessManager* network() { return &nam_; }

    void send(const QJsonArray& messages);
    void cancel();

signals:
    void delta(const QString& text);
    /// `firstMs`: time to the first chunk; `totalMs`: to the end.
    void finished(const QString& text, qint64 firstMs, qint64 totalMs);
    void failed(const QString& message);
    void recorded(const QString& path);
    void busyChanged();

private:
    void readEvents();
    void save(const QJsonObject& body);
    QNetworkAccessManager nam_;
    QPointer<QNetworkReply> reply_;
    Endpoint endpoint_;
    QString recordDir_;
    QByteArray buffer_;
    QString text_;
    QString streamError_;  // an error the endpoint sent inside the stream
    QElapsedTimer clock_;
    qint64 first_ = -1;
    QJsonArray chunks_;
};

}  // namespace btr::llm
