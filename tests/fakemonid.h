// SPDX-License-Identifier: MIT
// A stand-in for the Monid API on the loopback interface: each request takes the next queued reply.
#pragma once

#include <QByteArray>
#include <QFile>
#include <QHash>
#include <QHostAddress>
#include <QList>
#include <QObject>
#include <QTcpServer>
#include <QTcpSocket>

class FakeMonid : public QObject {
public:
    struct Request {
        QByteArray method, path, head, body;
    };
    struct Reply {
        int status = 200;
        QByteArray body;
        QByteArray headers;  // extra header lines, each ending in \r\n
    };
    QList<Request> requests;
    QList<Reply> replies;

    bool listen() {
        connect(&server_, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* s = server_.nextPendingConnection()) {
                connect(s, &QTcpSocket::readyRead, this, [this, s] { onRead(s); });
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            }
        });
        return server_.listen(QHostAddress::LocalHost);
    }
    [[nodiscard]] QString base() const { return QStringLiteral("http://127.0.0.1:%1").arg(server_.serverPort()); }

    static QByteArray file(const QString& path) {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
    void reply(int status, const QByteArray& body, const QByteArray& headers = {}) { replies << Reply{status, body, headers}; }

private:
    void onRead(QTcpSocket* s) {
        QByteArray& buf = buffers_[s];
        buf += s->readAll();
        const qsizetype end = buf.indexOf("\r\n\r\n");
        if (end < 0) return;
        const QByteArray head = buf.left(end);
        qsizetype length = 0;
        for (const QByteArray& line : head.split('\n'))
            if (line.toLower().startsWith("content-length:")) length = line.mid(15).trimmed().toLongLong();
        if (buf.size() < end + 4 + length) return;
        const QList<QByteArray> first = head.left(head.indexOf('\r')).split(' ');
        requests << Request{first.value(0), first.value(1), head, buf.mid(end + 4, length)};
        buffers_.remove(s);
        const Reply r = replies.isEmpty() ? Reply{500, R"({"code":"EMPTY","message":"no reply queued"})", {}} : replies.takeFirst();
        s->write("HTTP/1.1 " + QByteArray::number(r.status) + " X\r\nContent-Type: application/json\r\nContent-Length: " +
                 QByteArray::number(r.body.size()) + "\r\nConnection: close\r\n" + r.headers + "\r\n" + r.body);
        s->disconnectFromHost();
    }
    QTcpServer server_;
    QHash<QTcpSocket*, QByteArray> buffers_;
};
