// SPDX-License-Identifier: MIT
// StudyViewport: the viewer the OpenUI component of the same name shows. It lays out one, two or
// four SlicePanes. The first pane shows the bound series and image; the others show the study's
// other series at the same position in the patient, so scrolling one scrolls all. A jump of more
// than one image (a card click) animates through the slices in between.
#pragma once

#include <QtQml/qqmlregistration.h>
#include <QPointer>
#include <QQuickItem>
#include <QVariantAnimation>

#include "slicesource.h"

namespace btr {

class SlicePane;

class StudyViewport : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(btr::SliceSource* source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(int series READ series WRITE setSeries NOTIFY seriesChanged)  // series number
    Q_PROPERTY(int image READ image WRITE setImage NOTIFY imageChanged)      // image number
    Q_PROPERTY(double windowWidth READ windowWidth WRITE setWindowWidth NOTIFY windowChanged)
    Q_PROPERTY(double windowLevel READ windowLevel WRITE setWindowLevel NOTIFY windowChanged)
    Q_PROPERTY(QString layout READ layout WRITE setLayout NOTIFY layoutChanged)  // 1x1, 1x2, 2x1, 2x2
    Q_PROPERTY(bool animate READ animate WRITE setAnimate NOTIFY animateChanged)
    Q_PROPERTY(QList<QObject*> panes READ panes NOTIFY panesChanged)
    Q_PROPERTY(qreal spacing READ spacing WRITE setSpacing NOTIFY layoutChanged)

public:
    explicit StudyViewport(QQuickItem* parent = nullptr);

    [[nodiscard]] SliceSource* source() const { return source_; }
    void setSource(SliceSource* s);
    [[nodiscard]] int series() const { return series_; }
    void setSeries(int number);
    [[nodiscard]] int image() const { return image_; }
    void setImage(int number);
    [[nodiscard]] double windowWidth() const { return windowWidth_; }
    void setWindowWidth(double w);
    [[nodiscard]] double windowLevel() const { return windowLevel_; }
    void setWindowLevel(double l);
    [[nodiscard]] QString layout() const { return layout_; }
    void setLayout(const QString& layout);
    [[nodiscard]] bool animate() const { return animate_; }
    void setAnimate(bool a);
    [[nodiscard]] QList<QObject*> panes() const;
    [[nodiscard]] qreal spacing() const { return spacing_; }
    void setSpacing(qreal s);

    /// Panes per layout name; 1 for anything unknown.
    static int paneCount(const QString& layout);
    /// The image index in `other` nearest in the patient to image `index` of `series`: along the
    /// slice normal when positions are known, else at the same fraction of the stack.
    int linkedIndex(int seriesIndex, int index, int otherSeriesIndex) const;
    /// The pane showing the bound series (tests).
    Q_INVOKABLE QObject* mainPane() const;
    /// Steps the bound image by `delta` images (keys).
    Q_INVOKABLE void step(int delta);
    [[nodiscard]] bool animating() const { return animation_.state() == QAbstractAnimation::Running; }

signals:
    void sourceChanged();
    void seriesChanged();
    void imageChanged();
    void windowChanged();
    void layoutChanged();
    void animateChanged();
    void panesChanged();
    /// Requests for the bound state.
    void imageRequested(int number);
    void seriesRequested(int number);
    void windowRequested(double width, double level);

protected:
    void geometryChange(const QRectF& now, const QRectF& before) override;

private:
    void rebuild();
    void arrange();
    void assign();
    void showIndex(int index);
    int boundSeriesIndex() const;

    QPointer<SliceSource> source_;
    int series_ = 0, image_ = 0;
    double windowWidth_ = 80, windowLevel_ = 40;
    QString layout_ = QStringLiteral("1x1");
    bool animate_ = true;
    qreal spacing_ = 2;
    QList<SlicePane*> panes_;
    int shownIndex_ = -1;  // pane 0's image index, which the animation moves
    QVariantAnimation animation_;
};

}  // namespace btr
