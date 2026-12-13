// SPDX-License-Identifier: MIT
#include "recording.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QJsonDocument>

namespace btr::llm {

QString Recording::text() const {
    QString out;
    for (const Chunk& c : chunks) out += c.text;
    return out;
}

bool Recording::load(const QString& path, Recording* out, QString* error) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        *error = f.errorString();
        return false;
    }
    return loadData(f.readAll(), out, error);
}

bool Recording::loadData(const QByteArray& data, Recording* out, QString* error) {
    *out = {};
    int lineNo = 0;
    for (const QByteArray& raw : data.split('\n')) {
        ++lineNo;
        const QByteArray line = raw.trimmed();
        if (line.isEmpty()) continue;
        QJsonParseError pe;
        const QJsonDocument doc = QJsonDocument::fromJson(line, &pe);
        if (!doc.isObject()) {
            *error = QCoreApplication::translate("btr::llm", "line %1: %2").arg(lineNo).arg(pe.errorString());
            return false;
        }
        const QJsonObject o = doc.object();
        if (!o.contains(QLatin1String("text"))) {
            if (out->meta.isEmpty()) out->meta = o;
            continue;
        }
        out->chunks.append({qint64(o.value("t").toDouble()), o.value("text").toString()});
    }
    if (out->chunks.isEmpty()) {
        *error = QStringLiteral("no chunks");
        return false;
    }
    return true;
}

Replayer::Replayer(Recording recording, QObject* parent) : QObject(parent), recording_(std::move(recording)) {
    timer_.setTimerType(Qt::PreciseTimer);
    connect(&timer_, &QTimer::timeout, this, [this] {
        emitDue(qint64(double(QDateTime::currentMSecsSinceEpoch() - started_ - delay_) * speed_));
    });
}

void Replayer::start(double speed, qint64 delayMs) {
    speed_ = speed > 0 ? speed : 1;
    delay_ = delayMs;
    started_ = QDateTime::currentMSecsSinceEpoch();
    timer_.start(8);
}

void Replayer::advanceTo(qint64 ms) { emitDue(ms - delay_); }

void Replayer::stop() { timer_.stop(); }

void Replayer::emitDue(qint64 ms) {
    if (ms < 0) return;
    const bool wasDone = done();
    while (next_ < recording_.chunks.size() && recording_.chunks.at(next_).t <= ms) {
        text_ += recording_.chunks.at(next_).text;
        emit delta(recording_.chunks.at(next_).text);
        ++next_;
    }
    if (!wasDone && done()) {
        timer_.stop();
        emit finished(text_, recording_.chunks.first().t, recording_.duration());
    }
}

}  // namespace btr::llm
