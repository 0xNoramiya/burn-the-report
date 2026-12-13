// SPDX-License-Identifier: MIT
// Decoded slices for the viewer: decoded on worker threads, kept in a memory-bounded cache, and
// prefetched around the slice on screen so scrolling never waits on the disk.
#pragma once

#include <QtQml/qqmlregistration.h>
#include <QHash>
#include <QMutex>
#include <QObject>
#include <QSet>
#include <QThreadPool>
#include <memory>

#include "imaging/decode.h"
#include "study/study.h"

namespace btr {

class SliceSource : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("The app owns the slice source")
    Q_PROPERTY(int seriesCount READ seriesCount NOTIFY studyChanged)

public:
    explicit SliceSource(QObject* parent = nullptr);
    ~SliceSource() override;

    void setStudy(std::shared_ptr<const Study> study);
    [[nodiscard]] std::shared_ptr<const Study> study() const { return study_; }
    [[nodiscard]] int seriesCount() const { return study_ ? int(study_->series.size()) : 0; }
    [[nodiscard]] const Series* series(int index) const;
    /// The index of the series numbered `number`, or -1.
    Q_INVOKABLE int seriesIndexOf(int number) const;
    /// The index of the image numbered `number` in a series; the nearest number when absent.
    Q_INVOKABLE int imageIndexOf(int seriesIndex, int number) const;
    Q_INVOKABLE int imageNumberAt(int seriesIndex, int imageIndex) const;
    Q_INVOKABLE int imageCount(int seriesIndex) const;

    /// The slice when it is decoded; otherwise null, and it is queued.
    std::shared_ptr<const Pixels> slice(int seriesIndex, int imageIndex);
    /// Queues the slices within `radius` of `imageIndex`, nearest first.
    void prefetch(int seriesIndex, int imageIndex, int radius = 6);
    /// Decodes on the calling thread (export, tests).
    std::shared_ptr<const Pixels> sliceNow(int seriesIndex, int imageIndex, QString* error = nullptr);

    void setBudgetBytes(qint64 bytes) { budget_ = bytes; }
    [[nodiscard]] qint64 cachedBytes() const;
    [[nodiscard]] int decodedCount() const { return decoded_; }

signals:
    void studyChanged();
    void sliceReady(int seriesIndex, int imageIndex);
    void sliceFailed(int seriesIndex, int imageIndex, const QString& reason);

private:
    static quint64 key(int s, int i) { return (quint64(quint32(s)) << 32) | quint32(i); }
    void queue(int seriesIndex, int imageIndex);
    void insert(quint64 k, std::shared_ptr<const Pixels> p);

    std::shared_ptr<const Study> study_;
    Decoder decoder_{4};
    QThreadPool pool_;
    mutable QMutex mutex_;
    QHash<quint64, std::shared_ptr<const Pixels>> cache_;
    QList<quint64> order_;  // most recent last
    QSet<quint64> pending_;
    qint64 bytes_ = 0, budget_ = 768ll << 20;
    quint64 generation_ = 0;
    int decoded_ = 0;
};

}  // namespace btr
