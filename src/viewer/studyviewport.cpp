// SPDX-License-Identifier: MIT
#include "studyviewport.h"

#include <QVector3D>
#include <cmath>

#include "slicepane.h"
#include "slicesource.h"

namespace btr {

StudyViewport::StudyViewport(QQuickItem* parent) : QQuickItem(parent) {
    setFlag(ItemIsFocusScope);
    animation_.setEasingCurve(QEasingCurve::OutCubic);
    connect(&animation_, &QVariantAnimation::valueChanged, this,
            [this](const QVariant& v) { showIndex(int(std::lround(v.toDouble()))); });
    rebuild();
}

void StudyViewport::setSource(SliceSource* s) {
    if (s == source_) return;
    if (source_) disconnect(source_, nullptr, this, nullptr);
    source_ = s;
    if (source_) connect(source_, &SliceSource::studyChanged, this, &StudyViewport::assign);
    for (SlicePane* p : std::as_const(panes_)) p->setSource(s);
    assign();
    emit sourceChanged();
}

void StudyViewport::setSeries(int number) {
    if (number == series_) return;
    series_ = number;
    animation_.stop();
    shownIndex_ = -1;
    assign();
    emit seriesChanged();
}

void StudyViewport::setImage(int number) {
    if (number == image_) return;
    image_ = number;
    const int s = boundSeriesIndex();
    const int target = source_ && s >= 0 ? source_->imageIndexOf(s, number) : -1;
    if (target >= 0 && animate_ && shownIndex_ >= 0 && std::abs(target - shownIndex_) > 1 && isVisible()) {
        // A jump: run through the slices in between, quickly, so the eye follows the move.
        animation_.stop();
        animation_.setStartValue(double(shownIndex_));
        animation_.setEndValue(double(target));
        animation_.setDuration(int(std::clamp(120 + 12 * std::abs(target - shownIndex_), 160, 420)));
        animation_.start();
    } else {
        animation_.stop();
        showIndex(target);
    }
    emit imageChanged();
}

void StudyViewport::setWindowWidth(double w) {
    if (qFuzzyCompare(w, windowWidth_)) return;
    windowWidth_ = w;
    for (SlicePane* p : std::as_const(panes_)) p->setWindowWidth(w);
    emit windowChanged();
}

void StudyViewport::setWindowLevel(double l) {
    if (qFuzzyCompare(1 + l, 1 + windowLevel_)) return;
    windowLevel_ = l;
    for (SlicePane* p : std::as_const(panes_)) p->setWindowLevel(l);
    emit windowChanged();
}

void StudyViewport::setLayout(const QString& layout) {
    if (layout == layout_) return;
    layout_ = layout;
    rebuild();
    emit layoutChanged();
}

void StudyViewport::setAnimate(bool a) {
    if (a == animate_) return;
    animate_ = a;
    emit animateChanged();
}

void StudyViewport::setSpacing(qreal s) {
    if (qFuzzyCompare(s, spacing_)) return;
    spacing_ = s;
    arrange();
    emit layoutChanged();
}

QList<QObject*> StudyViewport::panes() const {
    QList<QObject*> out;
    for (SlicePane* p : panes_) out << p;
    return out;
}

QObject* StudyViewport::mainPane() const { return panes_.isEmpty() ? nullptr : panes_.first(); }

int StudyViewport::paneCount(const QString& layout) {
    if (layout == QLatin1String("1x2") || layout == QLatin1String("2x1")) return 2;
    if (layout == QLatin1String("2x2")) return 4;
    return 1;
}

int StudyViewport::boundSeriesIndex() const {
    if (!source_ || source_->seriesCount() == 0) return -1;
    const int i = source_->seriesIndexOf(series_);
    return i >= 0 ? i : 0;
}

void StudyViewport::rebuild() {
    const int n = paneCount(layout_);
    while (panes_.size() > n) delete panes_.takeLast();
    while (panes_.size() < n) {
        auto* p = new SlicePane(this);
        p->setSource(source_);
        p->setWindowWidth(windowWidth_);
        p->setWindowLevel(windowLevel_);
        const int k = int(panes_.size());
        connect(p, &SlicePane::windowRequested, this, &StudyViewport::windowRequested);
        connect(p, &SlicePane::stepRequested, this, [this, k](int delta) {
            if (k >= panes_.size() || !source_) return;
            SlicePane* pane = panes_.at(k);
            const int count = source_->imageCount(pane->seriesIndex());
            const int next = std::clamp(pane->imageIndex() + delta, 0, std::max(0, count - 1));
            const int main = k == 0 ? next : linkedIndex(pane->seriesIndex(), next, boundSeriesIndex());
            if (main >= 0) emit imageRequested(source_->imageNumberAt(boundSeriesIndex(), main));
        });
        connect(p, &SlicePane::activated, this, [this, k] {
            for (int i = 0; i < panes_.size(); ++i) panes_.at(i)->setActive(i == k);
        });
        panes_.append(p);
    }
    for (int i = 0; i < panes_.size(); ++i) panes_.at(i)->setActive(i == 0 && panes_.size() > 1);
    arrange();
    assign();
    emit panesChanged();
}

void StudyViewport::arrange() {
    const int n = int(panes_.size());
    const int cols = layout_ == QLatin1String("2x1") ? 1 : (n >= 2 ? 2 : 1);
    const int rows = n == 4 || layout_ == QLatin1String("2x1") ? 2 : 1;
    const qreal w = (width() - spacing_ * (cols - 1)) / cols, h = (height() - spacing_ * (rows - 1)) / rows;
    for (int i = 0; i < n; ++i) {
        const int r = i / cols, c = i % cols;
        panes_.at(i)->setPosition(QPointF(c * (w + spacing_), r * (h + spacing_)));
        panes_.at(i)->setSize(QSizeF(std::max<qreal>(w, 0), std::max<qreal>(h, 0)));
    }
}

void StudyViewport::assign() {
    const int s = boundSeriesIndex();
    const int count = source_ ? source_->seriesCount() : 0;
    for (int i = 0; i < panes_.size(); ++i)
        panes_.at(i)->setSeriesIndex(s < 0 ? -1 : (count > 0 ? (s + i) % count : -1));
    if (s < 0) {
        showIndex(-1);
        return;
    }
    showIndex(animating() ? shownIndex_ : source_->imageIndexOf(s, image_));
}

void StudyViewport::showIndex(int index) {
    shownIndex_ = index;
    if (panes_.isEmpty()) return;
    panes_.first()->setImageIndex(index);
    const int s = boundSeriesIndex();
    for (int i = 1; i < panes_.size(); ++i) {
        SlicePane* p = panes_.at(i);
        p->setImageIndex(index < 0 ? -1 : linkedIndex(s, index, p->seriesIndex()));
    }
}

void StudyViewport::step(int delta) {
    const int s = boundSeriesIndex();
    if (s < 0) return;
    const int current = source_->imageIndexOf(s, image_);
    const int next = std::clamp(current + delta, 0, source_->imageCount(s) - 1);
    if (next != current) emit imageRequested(source_->imageNumberAt(s, next));
}

int StudyViewport::linkedIndex(int seriesIndex, int index, int otherSeriesIndex) const {
    if (!source_) return -1;
    const Series* a = source_->series(seriesIndex);
    const Series* b = source_->series(otherSeriesIndex);
    if (!a || !b || b->images.isEmpty() || index < 0 || index >= a->images.size()) return -1;
    if (seriesIndex == otherSeriesIndex) return index;
    const Image& from = a->images.at(index);
    if (from.position && from.orientation && b->images.first().position) {
        const auto& o = *from.orientation;
        const QVector3D normal =
            QVector3D::crossProduct(QVector3D(float(o[0]), float(o[1]), float(o[2])),
                                    QVector3D(float(o[3]), float(o[4]), float(o[5])));
        const float at = QVector3D::dotProduct(*from.position, normal);
        int best = 0;
        float bestDistance = std::numeric_limits<float>::max();
        for (int i = 0; i < b->images.size(); ++i) {
            if (!b->images.at(i).position) continue;
            const float distance = std::abs(QVector3D::dotProduct(*b->images.at(i).position, normal) - at);
            if (distance < bestDistance) {
                bestDistance = distance;
                best = i;
            }
        }
        return best;
    }
    const double fraction = a->images.size() > 1 ? double(index) / (a->images.size() - 1) : 0;
    return int(std::lround(fraction * (b->images.size() - 1)));
}

void StudyViewport::geometryChange(const QRectF& now, const QRectF& before) {
    QQuickItem::geometryChange(now, before);
    arrange();
}

}  // namespace btr
