// SPDX-License-Identifier: MIT
#include "slicesource.h"

#include <QPointer>
#include <cstdlib>

namespace btr {

SliceSource::SliceSource(QObject* parent) : QObject(parent) {
    pool_.setMaxThreadCount(std::max(2, QThread::idealThreadCount() / 2));
}

SliceSource::~SliceSource() {
    pool_.clear();
    pool_.waitForDone();
}

void SliceSource::setStudy(std::shared_ptr<const Study> study) {
    pool_.clear();
    {
        QMutexLocker lock(&mutex_);
        ++generation_;
        cache_.clear();
        order_.clear();
        pending_.clear();
        bytes_ = 0;
    }
    study_ = std::move(study);
    emit studyChanged();
}

const Series* SliceSource::series(int index) const {
    if (!study_ || index < 0 || index >= study_->series.size()) return nullptr;
    return &study_->series.at(index);
}

int SliceSource::seriesIndexOf(int number) const {
    if (!study_) return -1;
    for (int i = 0; i < study_->series.size(); ++i)
        if (study_->series.at(i).number == number) return i;
    return -1;
}

int SliceSource::imageIndexOf(int seriesIndex, int number) const {
    const Series* s = series(seriesIndex);
    if (!s || s->images.isEmpty()) return -1;
    int best = 0, bestDistance = std::numeric_limits<int>::max();
    for (int i = 0; i < s->images.size(); ++i) {
        const int d = std::abs(s->images.at(i).number - number);
        if (d < bestDistance) {
            best = i;
            bestDistance = d;
        }
    }
    return best;
}

int SliceSource::imageNumberAt(int seriesIndex, int imageIndex) const {
    const Series* s = series(seriesIndex);
    return s && imageIndex >= 0 && imageIndex < s->images.size() ? s->images.at(imageIndex).number : 0;
}

int SliceSource::imageCount(int seriesIndex) const {
    const Series* s = series(seriesIndex);
    return s ? int(s->images.size()) : 0;
}

std::shared_ptr<const Pixels> SliceSource::slice(int seriesIndex, int imageIndex) {
    const quint64 k = key(seriesIndex, imageIndex);
    {
        QMutexLocker lock(&mutex_);
        const auto it = cache_.constFind(k);
        if (it != cache_.constEnd()) {
            order_.removeOne(k);
            order_.append(k);
            return *it;
        }
    }
    queue(seriesIndex, imageIndex);
    return nullptr;
}

void SliceSource::prefetch(int seriesIndex, int imageIndex, int radius) {
    const int n = imageCount(seriesIndex);
    for (int d = 1; d <= radius; ++d)
        for (const int i : {imageIndex + d, imageIndex - d})
            if (i >= 0 && i < n) {
                QMutexLocker lock(&mutex_);
                if (cache_.contains(key(seriesIndex, i))) continue;
                lock.unlock();
                queue(seriesIndex, i);
            }
}

std::shared_ptr<const Pixels> SliceSource::sliceNow(int seriesIndex, int imageIndex, QString* error) {
    if (auto p = slice(seriesIndex, imageIndex)) return p;
    const Series* s = series(seriesIndex);
    if (!s || imageIndex < 0 || imageIndex >= s->images.size()) return nullptr;
    QString why;
    Pixels p = decoder_.decode(s->images.at(imageIndex), &why);
    if (p.isNull()) {
        if (error) *error = why;
        return nullptr;
    }
    auto shared = std::make_shared<const Pixels>(std::move(p));
    insert(key(seriesIndex, imageIndex), shared);
    return shared;
}

qint64 SliceSource::cachedBytes() const {
    QMutexLocker lock(&mutex_);
    return bytes_;
}

void SliceSource::queue(int seriesIndex, int imageIndex) {
    const Series* s = series(seriesIndex);
    if (!s || imageIndex < 0 || imageIndex >= s->images.size()) return;
    const quint64 k = key(seriesIndex, imageIndex);
    quint64 generation = 0;
    {
        QMutexLocker lock(&mutex_);
        if (pending_.contains(k) || cache_.contains(k)) return;
        pending_.insert(k);
        generation = generation_;
    }
    const Image image = s->images.at(imageIndex);
    QPointer<SliceSource> self(this);
    pool_.start([this, self, image, k, generation, seriesIndex, imageIndex] {
        QString why;
        Pixels p = decoder_.decode(image, &why);
        auto shared = p.isNull() ? nullptr : std::make_shared<const Pixels>(std::move(p));
        QMetaObject::invokeMethod(
            this,
            [this, shared, k, generation, seriesIndex, imageIndex, why] {
                {
                    QMutexLocker lock(&mutex_);
                    if (generation != generation_) return;
                    pending_.remove(k);
                }
                if (!shared) {
                    emit sliceFailed(seriesIndex, imageIndex, why);
                    return;
                }
                insert(k, shared);
                emit sliceReady(seriesIndex, imageIndex);
            },
            Qt::QueuedConnection);
    });
}

void SliceSource::insert(quint64 k, std::shared_ptr<const Pixels> p) {
    QMutexLocker lock(&mutex_);
    if (cache_.contains(k)) return;
    bytes_ += p->values.size() * qint64(sizeof(float));
    cache_.insert(k, std::move(p));
    order_.append(k);
    ++decoded_;
    while (bytes_ > budget_ && order_.size() > 1) {
        const quint64 old = order_.takeFirst();
        const auto it = cache_.find(old);
        if (it == cache_.end()) continue;
        bytes_ -= (*it)->values.size() * qint64(sizeof(float));
        cache_.erase(it);
    }
}

}  // namespace btr
