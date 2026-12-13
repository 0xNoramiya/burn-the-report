// SPDX-License-Identifier: MIT
// SlicePane: one image of a series on the GPU. The slice is a float texture of modality values
// (R16F, or R32F where half floats are not available) and window/level runs in the fragment
// shader, so dragging the window re-uploads nothing. Like examples/custom-item in openui-qt, the
// pane never changes the bound state itself: scrolling and window drags emit requests, and the
// owner of the state ($series, $image, $window) answers them.
#pragma once

#include <QtQml/qqmlregistration.h>
#include <QImage>
#include <QPointF>
#include <QPointer>
#include <QQuickItem>
#include <memory>

#include "imaging/decode.h"
#include "orientation.h"
#include "slicesource.h"

namespace btr {


class SlicePane : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(btr::SliceSource* source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(int seriesIndex READ seriesIndex WRITE setSeriesIndex NOTIFY sliceChanged)
    Q_PROPERTY(int imageIndex READ imageIndex WRITE setImageIndex NOTIFY sliceChanged)
    Q_PROPERTY(double windowWidth READ windowWidth WRITE setWindowWidth NOTIFY windowChanged)
    Q_PROPERTY(double windowLevel READ windowLevel WRITE setWindowLevel NOTIFY windowChanged)
    Q_PROPERTY(qreal zoom READ zoom WRITE setZoom NOTIFY viewChanged)  // 1 fits the image
    Q_PROPERTY(QPointF pan READ pan WRITE setPan NOTIFY viewChanged)   // in image widths/heights
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    // For the overlay
    Q_PROPERTY(bool hasImage READ hasImage NOTIFY imageChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY imageChanged)
    Q_PROPERTY(QString failure READ failure NOTIFY imageChanged)
    Q_PROPERTY(int seriesNumber READ seriesNumber NOTIFY sliceChanged)
    Q_PROPERTY(int imageNumber READ imageNumber NOTIFY sliceChanged)
    Q_PROPERTY(int imageCount READ imageCount NOTIFY sliceChanged)
    Q_PROPERTY(QString seriesDescription READ seriesDescription NOTIFY sliceChanged)
    Q_PROPERTY(QString unit READ unit NOTIFY imageChanged)
    Q_PROPERTY(QString labelLeft READ labelLeft NOTIFY sliceChanged)
    Q_PROPERTY(QString labelRight READ labelRight NOTIFY sliceChanged)
    Q_PROPERTY(QString labelTop READ labelTop NOTIFY sliceChanged)
    Q_PROPERTY(QString labelBottom READ labelBottom NOTIFY sliceChanged)
    Q_PROPERTY(bool hasSpacing READ hasSpacing NOTIFY sliceChanged)
    Q_PROPERTY(QString textureFormat READ textureFormat NOTIFY textureFormatChanged)
    Q_PROPERTY(int uploads READ uploads NOTIFY uploadsChanged)
    // The distance ruler, in image pixels: shift-drag draws it.
    Q_PROPERTY(QPointF rulerFrom READ rulerFrom NOTIFY rulerChanged)
    Q_PROPERTY(QPointF rulerTo READ rulerTo NOTIFY rulerChanged)
    Q_PROPERTY(bool hasRuler READ hasRuler NOTIFY rulerChanged)
    Q_PROPERTY(double rulerMm READ rulerMm NOTIFY rulerChanged)
    // The value under the pointer
    Q_PROPERTY(bool pointerInside READ pointerInside NOTIFY pointerChanged)
    Q_PROPERTY(double pointerValue READ pointerValue NOTIFY pointerChanged)

public:
    explicit SlicePane(QQuickItem* parent = nullptr);
    ~SlicePane() override;

    [[nodiscard]] SliceSource* source() const { return source_; }
    void setSource(SliceSource* s);
    [[nodiscard]] int seriesIndex() const { return seriesIndex_; }
    void setSeriesIndex(int i);
    [[nodiscard]] int imageIndex() const { return imageIndex_; }
    void setImageIndex(int i);
    [[nodiscard]] double windowWidth() const { return windowWidth_; }
    void setWindowWidth(double w);
    [[nodiscard]] double windowLevel() const { return windowLevel_; }
    void setWindowLevel(double l);
    [[nodiscard]] qreal zoom() const { return zoom_; }
    void setZoom(qreal z);
    [[nodiscard]] QPointF pan() const { return pan_; }
    void setPan(QPointF p);
    [[nodiscard]] bool active() const { return active_; }
    void setActive(bool a);

    [[nodiscard]] bool hasImage() const { return shown_ != nullptr; }
    [[nodiscard]] bool loading() const { return loading_; }
    [[nodiscard]] QString failure() const { return failure_; }
    [[nodiscard]] int seriesNumber() const;
    [[nodiscard]] int imageNumber() const;
    [[nodiscard]] int imageCount() const;
    [[nodiscard]] QString seriesDescription() const;
    [[nodiscard]] QString unit() const { return shown_ ? shown_->unit : QString(); }
    [[nodiscard]] QString labelLeft() const { return labels_.left; }
    [[nodiscard]] QString labelRight() const { return labels_.right; }
    [[nodiscard]] QString labelTop() const { return labels_.top; }
    [[nodiscard]] QString labelBottom() const { return labels_.bottom; }
    [[nodiscard]] bool hasSpacing() const { return spacing_.width() > 0 && spacing_.height() > 0; }
    [[nodiscard]] QString textureFormat() const { return textureFormat_; }
    [[nodiscard]] int uploads() const { return uploads_; }
    [[nodiscard]] QPointF rulerFrom() const { return rulerFrom_; }
    [[nodiscard]] QPointF rulerTo() const { return rulerTo_; }
    [[nodiscard]] bool hasRuler() const { return hasRuler_; }
    [[nodiscard]] double rulerMm() const;
    [[nodiscard]] bool pointerInside() const { return pointerInside_; }
    [[nodiscard]] double pointerValue() const { return pointerValue_; }

    /// Image pixel coordinates to item coordinates and back.
    Q_INVOKABLE QPointF imageToItem(QPointF p) const;
    Q_INVOKABLE QPointF itemToImage(QPointF p) const;
    Q_INVOKABLE void clearRuler();
    Q_INVOKABLE void resetView();
    /// The rectangle the image covers, in item coordinates.
    Q_INVOKABLE QRectF imageRect() const;

    /// The window a drag of `delta` item pixels from (`width`, `level`) asks for: right widens the
    /// window, down raises the level. Proportional to the width, so narrow and wide windows both
    /// respond; whole numbers, as presets and reports write them.
    [[nodiscard]] static QPair<double, double> dragged(QPointF delta, double width, double level);

signals:
    void sourceChanged();
    void sliceChanged();
    void windowChanged();
    void viewChanged();
    void activeChanged();
    void imageChanged();
    void textureFormatChanged();
    void uploadsChanged();
    void rulerChanged();
    void pointerChanged();
    /// Requests: the owner of $image / $window decides.
    void stepRequested(int delta);
    void windowRequested(double width, double level);
    void activated();

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData* data) override;
    void geometryChange(const QRectF& now, const QRectF& before) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void mouseDoubleClickEvent(QMouseEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    void hoverMoveEvent(QHoverEvent* e) override;
    void hoverLeaveEvent(QHoverEvent* e) override;

private:
    void refresh();
    void onSliceReady(int seriesIndex, int imageIndex);
    void updatePointer(QPointF itemPos);
    QSizeF fit() const;

    QPointer<SliceSource> source_;
    int seriesIndex_ = -1, imageIndex_ = -1;
    double windowWidth_ = 80, windowLevel_ = 40;
    qreal zoom_ = 1;
    QPointF pan_;
    bool active_ = false;
    std::shared_ptr<const Pixels> shown_;
    bool sliceDirty_ = true;
    bool loading_ = false;
    QString failure_;
    EdgeLabels labels_;
    QSizeF spacing_;  // mm per pixel: width = between columns, height = between rows
    QString textureFormat_;
    int uploads_ = 0;
    // CPU path (software scene graph)
    QImage cpuImage_;
    double cpuWidth_ = -1, cpuLevel_ = 0;
    // Interaction
    enum class Drag { None, Window, Pan, Zoom, Ruler } drag_ = Drag::None;
    QPointF pressAt_, pressPan_;
    double pressWidth_ = 0, pressLevel_ = 0;
    qreal pressZoom_ = 1;
    qreal wheelRemainder_ = 0;
    QPointF rulerFrom_, rulerTo_;
    bool hasRuler_ = false;
    bool pointerInside_ = false;
    double pointerValue_ = 0;
    QMetaObject::Connection readyConnection_;
};

}  // namespace btr
