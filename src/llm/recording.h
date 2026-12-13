// SPDX-License-Identifier: MIT
// Recorded exchanges (.jsonl: a metadata line, then {"t": ms, "text": chunk} per chunk) and their
// replay, in real time or driven by a virtual clock for frame-exact capture.
#pragma once

#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>

namespace btr::llm {

struct Chunk {
    qint64 t = 0;
    QString text;
};

struct Recording {
    QJsonObject meta;
    QList<Chunk> chunks;
    [[nodiscard]] QString text() const;
    [[nodiscard]] qint64 duration() const { return chunks.isEmpty() ? 0 : chunks.last().t; }
    /// Reads a recording; false with a reason when the file is not one.
    static bool load(const QString& path, Recording* out, QString* error);
    static bool loadData(const QByteArray& data, Recording* out, QString* error);
};

/// Plays a recording's chunks. start() runs on a real timer; with a virtual clock, call
/// advanceTo(ms) instead and chunks due by then are emitted at once.
class Replayer : public QObject {
    Q_OBJECT

public:
    explicit Replayer(Recording recording, QObject* parent = nullptr);
    /// `speed` > 1 plays faster. The first chunk comes after `delayMs`.
    void start(double speed = 1.0, qint64 delayMs = 0);
    void advanceTo(qint64 ms);
    void stop();
    [[nodiscard]] bool done() const { return next_ >= recording_.chunks.size(); }

signals:
    void delta(const QString& text);
    void finished(const QString& text, qint64 firstMs, qint64 totalMs);

private:
    void emitDue(qint64 ms);
    Recording recording_;
    int next_ = 0;
    double speed_ = 1;
    qint64 delay_ = 0, started_ = 0;
    QTimer timer_;
    QString text_;
};

}  // namespace btr::llm
