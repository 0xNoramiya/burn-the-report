// SPDX-License-Identifier: MIT
// The QML engine gets no network: images, fonts and anything a delegate might load come from the
// app's resources or local files. Every other request fails, and is counted and logged, so a test
// can assert that nothing went anywhere.
#pragma once

#include <QAtomicInt>
#include <QNetworkAccessManager>
#include <QQmlNetworkAccessManagerFactory>
#include <QStringList>

namespace btr {

class LocalOnlyNetwork : public QNetworkAccessManager {
    Q_OBJECT
public:
    using QNetworkAccessManager::QNetworkAccessManager;
    /// Requests refused so far, across every instance.
    static int refused();
    static QStringList refusedUrls();

protected:
    QNetworkReply* createRequest(Operation op, const QNetworkRequest& request, QIODevice* data) override;
};

class LocalOnlyNetworkFactory : public QQmlNetworkAccessManagerFactory {
public:
    QNetworkAccessManager* create(QObject* parent) override { return new LocalOnlyNetwork(parent); }
};

}  // namespace btr
