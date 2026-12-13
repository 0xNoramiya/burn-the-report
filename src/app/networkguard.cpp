// SPDX-License-Identifier: MIT
#include "networkguard.h"

#include <QMutex>
#include <QNetworkRequest>

namespace btr {

namespace {
QAtomicInt g_refused;
QMutex g_mutex;
QStringList g_urls;
}  // namespace

int LocalOnlyNetwork::refused() { return g_refused.loadRelaxed(); }

QStringList LocalOnlyNetwork::refusedUrls() {
    QMutexLocker lock(&g_mutex);
    return g_urls;
}

QNetworkReply* LocalOnlyNetwork::createRequest(Operation op, const QNetworkRequest& request, QIODevice* data) {
    const QString scheme = request.url().scheme();
    if (scheme == QLatin1String("qrc") || scheme == QLatin1String("file") || scheme.isEmpty())
        return QNetworkAccessManager::createRequest(op, request, data);
    g_refused.ref();
    {
        QMutexLocker lock(&g_mutex);
        g_urls << request.url().toString(QUrl::RemoveUserInfo | QUrl::RemoveQuery);
    }
    qWarning("burn-the-report: refused a network request from the interface to %s",
             qPrintable(request.url().host()));
    // An unsupported scheme makes Qt answer with an error reply, without opening a connection.
    QNetworkRequest blocked(request);
    blocked.setUrl(QUrl(QStringLiteral("blocked:")));
    return QNetworkAccessManager::createRequest(op, blocked, data);
}

}  // namespace btr
