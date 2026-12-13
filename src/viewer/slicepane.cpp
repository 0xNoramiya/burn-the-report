// SPDX-License-Identifier: MIT
#include "slicepane.h"

#include <QCursor>
#include <QMouseEvent>
#include <QQuickWindow>
#include <QSGGeometryNode>
#include <QSGImageNode>
#include <QSGMaterial>
#include <QSGMaterialShader>
#include <QSGRendererInterface>
#include <QSGTexture>
#include <QWheelEvent>
#include <QtMath>
#include <cstring>
#include <memory>
#include <rhi/qrhi.h>

#include "imaging/presets.h"
#include "slicesource.h"

namespace btr {

namespace {

/// A texture of floats, uploaded through QRhi: one channel, half or single precision.
class FloatTexture : public QSGTexture {
public:
    ~FloatTexture() override { delete texture_; }
    [[nodiscard]] qint64 comparisonKey() const override { return qint64(qintptr(this)); }
    [[nodiscard]] QRhiTexture* rhiTexture() const override { return texture_; }
    [[nodiscard]] QSize textureSize() const override { return size_; }
    [[nodiscard]] bool hasAlphaChannel() const override { return false; }
    [[nodiscard]] bool hasMipmaps() const override { return false; }

    void setData(const Pixels& p, QRhiTexture::Format format) {
        size_ = QSize(p.width, p.height);
        format_ = format;
        if (format == QRhiTexture::R16F) {
            data_.resize(p.values.size() * qsizetype(sizeof(qfloat16)));
            qFloatToFloat16(reinterpret_cast<qfloat16*>(data_.data()), p.values.constData(), p.values.size());
        } else {
            data_ = QByteArray(reinterpret_cast<const char*>(p.values.constData()),
                               p.values.size() * qsizetype(sizeof(float)));
        }
        dirty_ = true;
    }

    void commitTextureOperations(QRhi* rhi, QRhiResourceUpdateBatch* batch) override {
        if (!dirty_) return;
        if (!texture_ || texture_->pixelSize() != size_ || texture_->format() != format_) {
            delete texture_;
            texture_ = rhi->newTexture(format_, size_);
            texture_->create();
        }
        QRhiTextureSubresourceUploadDescription d(data_.constData(), quint32(data_.size()));
        batch->uploadTexture(texture_, QRhiTextureUploadEntry(0, 0, d));
        dirty_ = false;
    }

private:
    QRhiTexture* texture_ = nullptr;
    QRhiTexture::Format format_ = QRhiTexture::R32F;
    QSize size_;
    QByteArray data_;
    bool dirty_ = false;
};

class SliceMaterial : public QSGMaterial {
public:
    SliceMaterial() { setFlag(Blending, false); }
    [[nodiscard]] QSGMaterialType* type() const override {
        static QSGMaterialType t;
        return &t;
    }
    [[nodiscard]] QSGMaterialShader* createShader(QSGRendererInterface::RenderMode) const override;
    [[nodiscard]] int compare(const QSGMaterial* other) const override {
        const auto* o = static_cast<const SliceMaterial*>(other);
        if (texture.get() != o->texture.get()) return texture.get() < o->texture.get() ? -1 : 1;
        return std::memcmp(u, o->u, sizeof u);
    }
    std::unique_ptr<FloatTexture> texture{new FloatTexture};
    // windowWidth, windowLevel, invert, (pad), pan.x, pan.y, fit.x, fit.y, zoom
    float u[9] = {80, 40, 0, 0, 0, 0, 1, 1, 1};
};

class SliceShader : public QSGMaterialShader {
public:
    SliceShader() {
        setShaderFileName(VertexStage, QStringLiteral(":/qt/qml/BurnTheReport/Viewer/shaders/slice.vert.qsb"));
        setShaderFileName(FragmentStage, QStringLiteral(":/qt/qml/BurnTheReport/Viewer/shaders/slice.frag.qsb"));
    }
    bool updateUniformData(RenderState& state, QSGMaterial* newMaterial, QSGMaterial*) override {
        // std140: mat4 at 0, opacity 64, windowWidth 68, windowLevel 72, invert 76, pan 80, fit 88,
        // zoom 96.
        QByteArray* buf = state.uniformData();
        Q_ASSERT(buf->size() >= 100);
        if (state.isMatrixDirty()) std::memcpy(buf->data(), state.combinedMatrix().constData(), 64);
        if (state.isOpacityDirty()) {
            const float opacity = state.opacity();
            std::memcpy(buf->data() + 64, &opacity, 4);
        }
        const auto* m = static_cast<SliceMaterial*>(newMaterial);
        std::memcpy(buf->data() + 68, &m->u[0], 12);   // width, level, invert
        std::memcpy(buf->data() + 80, &m->u[4], 16);   // pan, fit
        std::memcpy(buf->data() + 96, &m->u[8], 4);    // zoom
        return true;
    }
    void updateSampledImage(RenderState& state, int binding, QSGTexture** texture, QSGMaterial* newMaterial,
                            QSGMaterial*) override {
        if (binding != 1) return;
        auto* m = static_cast<SliceMaterial*>(newMaterial);
        m->texture->commitTextureOperations(state.rhi(), state.resourceUpdateBatch());
        *texture = m->texture.get();
    }
};

QSGMaterialShader* SliceMaterial::createShader(QSGRendererInterface::RenderMode) const { return new SliceShader; }

}  // namespace

SlicePane::SlicePane(QQuickItem* parent) : QQuickItem(parent) {
    setFlag(ItemHasContents);
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton | Qt::MiddleButton);
    setAcceptHoverEvents(true);
    setCursor(Qt::CrossCursor);
}

SlicePane::~SlicePane() = default;

void SlicePane::setSource(SliceSource* s) {
    if (s == source_) return;
    if (readyConnection_) disconnect(readyConnection_);
    source_ = s;
    if (source_)
        readyConnection_ = connect(source_, &SliceSource::sliceReady, this, &SlicePane::onSliceReady);
    shown_.reset();
    refresh();
    emit sourceChanged();
}

void SlicePane::setSeriesIndex(int i) {
    if (i == seriesIndex_) return;
    seriesIndex_ = i;
    hasRuler_ = false;
    emit rulerChanged();
    refresh();
}

void SlicePane::setImageIndex(int i) {
    if (i == imageIndex_) return;
    imageIndex_ = i;
    refresh();
}

void SlicePane::setWindowWidth(double w) {
    w = std::max(1.0, w);
    if (qFuzzyCompare(w, windowWidth_)) return;
    windowWidth_ = w;
    update();
    emit windowChanged();
}

void SlicePane::setWindowLevel(double l) {
    if (qFuzzyCompare(1 + l, 1 + windowLevel_)) return;
    windowLevel_ = l;
    update();
    emit windowChanged();
}

void SlicePane::setZoom(qreal z) {
    z = std::clamp(z, 0.25, 16.0);
    if (qFuzzyCompare(z, zoom_)) return;
    zoom_ = z;
    update();
    emit viewChanged();
}

void SlicePane::setPan(QPointF p) {
    p = QPointF(std::clamp(p.x(), -1.0, 1.0), std::clamp(p.y(), -1.0, 1.0));
    if (p == pan_) return;
    pan_ = p;
    update();
    emit viewChanged();
}

void SlicePane::setActive(bool a) {
    if (a == active_) return;
    active_ = a;
    emit activeChanged();
}

void SlicePane::resetView() {
    setZoom(1);
    setPan({});
}

int SlicePane::seriesNumber() const {
    const Series* s = source_ ? source_->series(seriesIndex_) : nullptr;
    return s ? s->number : 0;
}

int SlicePane::imageNumber() const { return source_ ? source_->imageNumberAt(seriesIndex_, imageIndex_) : 0; }

int SlicePane::imageCount() const { return source_ ? source_->imageCount(seriesIndex_) : 0; }

QString SlicePane::seriesDescription() const {
    const Series* s = source_ ? source_->series(seriesIndex_) : nullptr;
    return s ? s->description : QString();
}

double SlicePane::rulerMm() const {
    if (!hasRuler_ || !hasSpacing()) return 0;
    const QPointF delta = rulerTo_ - rulerFrom_;
    return std::hypot(delta.x() * spacing_.width(), delta.y() * spacing_.height());
}

void SlicePane::refresh() {
    const Series* s = source_ ? source_->series(seriesIndex_) : nullptr;
    if (s && imageIndex_ >= 0 && imageIndex_ < s->images.size()) {
        const Image& im = s->images.at(imageIndex_);
        labels_ = edgeLabels(im.orientation);
        spacing_ = QSizeF(im.spacingCol, im.spacingRow);
        auto p = source_->slice(seriesIndex_, imageIndex_);
        loading_ = !p;
        failure_.clear();
        if (p) {
            shown_ = std::move(p);
            sliceDirty_ = true;
        }
        source_->prefetch(seriesIndex_, imageIndex_);
    } else {
        labels_ = {};
        spacing_ = {};
        shown_.reset();
        loading_ = false;
        sliceDirty_ = true;
    }
    update();
    emit sliceChanged();
    emit imageChanged();
}

void SlicePane::onSliceReady(int seriesIndex, int imageIndex) {
    if (seriesIndex == seriesIndex_ && imageIndex == imageIndex_) refresh();
}

QSizeF SlicePane::fit() const {
    if (!shown_) return {1, 1};
    // Physical aspect: pixels can be taller than wide.
    const double aspect = (shown_->width * (hasSpacing() ? spacing_.width() : 1)) /
                          std::max(1.0, shown_->height * (hasSpacing() ? spacing_.height() : 1));
    const double itemAspect = width() / std::max<qreal>(height(), 1);
    return aspect < itemAspect ? QSizeF(aspect / itemAspect, 1) : QSizeF(1, itemAspect / aspect);
}

QRectF SlicePane::imageRect() const {
    const QSizeF f = fit();
    const double w = width() * f.width() * zoom_, h = height() * f.height() * zoom_;
    const double cx = width() / 2 + pan_.x() * w, cy = height() / 2 + pan_.y() * h;
    return {cx - w / 2, cy - h / 2, w, h};
}

QPointF SlicePane::imageToItem(QPointF p) const {
    if (!shown_) return {};
    const QRectF r = imageRect();
    return {r.x() + (p.x() + 0.5) / shown_->width * r.width(), r.y() + (p.y() + 0.5) / shown_->height * r.height()};
}

QPointF SlicePane::itemToImage(QPointF p) const {
    if (!shown_) return {};
    const QRectF r = imageRect();
    return {(p.x() - r.x()) / r.width() * shown_->width - 0.5, (p.y() - r.y()) / r.height() * shown_->height - 0.5};
}

void SlicePane::clearRuler() {
    hasRuler_ = false;
    emit rulerChanged();
}

QPair<double, double> SlicePane::dragged(QPointF delta, double width, double level) {
    const double scale = std::max(width, 10.0) / 256.0;  // a 256-pixel drag doubles a window
    const double w = std::clamp(width + delta.x() * scale, 1.0, 8000.0);
    const double l = std::clamp(level + delta.y() * scale, -2000.0, 4000.0);
    return {std::round(w), std::round(l)};
}

void SlicePane::geometryChange(const QRectF& now, const QRectF& before) {
    QQuickItem::geometryChange(now, before);
    update();
    emit viewChanged();
}

void SlicePane::mousePressEvent(QMouseEvent* e) {
    pressAt_ = e->position();
    pressWidth_ = windowWidth_;
    pressLevel_ = windowLevel_;
    pressZoom_ = zoom_;
    pressPan_ = pan_;
    if (e->button() == Qt::LeftButton && (e->modifiers() & Qt::ShiftModifier)) {
        drag_ = Drag::Ruler;
        rulerFrom_ = rulerTo_ = itemToImage(pressAt_);
        hasRuler_ = shown_ != nullptr;
        emit rulerChanged();
    } else if (e->button() == Qt::LeftButton && (e->modifiers() & Qt::ControlModifier)) {
        drag_ = Drag::Zoom;
    } else if (e->button() == Qt::LeftButton) {
        drag_ = Drag::Window;
    } else if (e->button() == Qt::MiddleButton) {
        drag_ = Drag::Pan;
    } else {
        drag_ = Drag::Zoom;
    }
    emit activated();
    e->accept();
}

void SlicePane::mouseMoveEvent(QMouseEvent* e) {
    const QPointF moved = e->position() - pressAt_;
    switch (drag_) {
    case Drag::Window: {
        const auto [w, l] = dragged(moved, pressWidth_, pressLevel_);
        emit windowRequested(w, l);
        break;
    }
    case Drag::Pan: {
        const QRectF r = imageRect();
        setPan(pressPan_ + QPointF(moved.x() / std::max<qreal>(r.width(), 1), moved.y() / std::max<qreal>(r.height(), 1)));
        break;
    }
    case Drag::Zoom:
        setZoom(pressZoom_ * std::exp(-2.0 * moved.y() / std::max<qreal>(height(), 1)));
        break;
    case Drag::Ruler:
        rulerTo_ = itemToImage(e->position());
        emit rulerChanged();
        break;
    case Drag::None:
        break;
    }
    updatePointer(e->position());
    e->accept();
}

void SlicePane::mouseReleaseEvent(QMouseEvent* e) {
    if (drag_ == Drag::Ruler && QLineF(rulerFrom_, rulerTo_).length() < 1) clearRuler();
    drag_ = Drag::None;
    e->accept();
}

void SlicePane::mouseDoubleClickEvent(QMouseEvent* e) {
    resetView();
    e->accept();
}

void SlicePane::wheelEvent(QWheelEvent* e) {
    if (e->modifiers() & Qt::ControlModifier) {
        setZoom(zoom_ * std::pow(1.2, e->angleDelta().y() / 120.0));
    } else {
        // One slice per notch; touchpads send fractions of a notch.
        wheelRemainder_ += e->angleDelta().y() / 120.0;
        const int steps = int(wheelRemainder_);
        wheelRemainder_ -= steps;
        if (steps != 0) emit stepRequested(-steps);
    }
    e->accept();
}

void SlicePane::hoverMoveEvent(QHoverEvent* e) { updatePointer(e->position()); }

void SlicePane::hoverLeaveEvent(QHoverEvent*) {
    pointerInside_ = false;
    emit pointerChanged();
}

void SlicePane::updatePointer(QPointF itemPos) {
    if (!shown_) return;
    const QPointF p = itemToImage(itemPos);
    const int x = int(std::floor(p.x() + 0.5)), y = int(std::floor(p.y() + 0.5));
    const bool inside = x >= 0 && y >= 0 && x < shown_->width && y < shown_->height;
    pointerInside_ = inside;
    if (inside) pointerValue_ = shown_->at(x, y);
    emit pointerChanged();
}

QSGNode* SlicePane::updatePaintNode(QSGNode* old, UpdatePaintNodeData*) {
    QQuickWindow* win = window();
    if (!shown_ || !win) {
        delete old;
        return nullptr;
    }
    const bool software = win->rendererInterface()->graphicsApi() == QSGRendererInterface::Software;
    QRhi* rhi = win->rhi();
    QRhiTexture::Format format = QRhiTexture::R16F;
    bool gpu = !software && rhi;
    if (gpu && !rhi->isTextureFormatSupported(QRhiTexture::R16F)) {
        format = QRhiTexture::R32F;
        gpu = rhi->isTextureFormatSupported(QRhiTexture::R32F);
    }
    const QString formatName = !gpu ? QStringLiteral("CPU") : format == QRhiTexture::R16F ? QStringLiteral("R16F")
                                                                                          : QStringLiteral("R32F");
    if (formatName != textureFormat_) {
        textureFormat_ = formatName;
        QMetaObject::invokeMethod(this, &SlicePane::textureFormatChanged, Qt::QueuedConnection);
    }

    if (!gpu) {
        // The software scene graph has no custom shaders: window on the CPU.
        auto* node = dynamic_cast<QSGImageNode*>(old);
        if (!node) {
            delete old;
            node = win->createImageNode();
            node->setOwnsTexture(true);
            node->setFiltering(QSGTexture::Linear);
            sliceDirty_ = true;
        }
        if (sliceDirty_ || cpuWidth_ != windowWidth_ || cpuLevel_ != windowLevel_) {
            cpuImage_ = renderWindowed(*shown_, windowWidth_, windowLevel_);
            cpuWidth_ = windowWidth_;
            cpuLevel_ = windowLevel_;
            node->setTexture(win->createTextureFromImage(cpuImage_));
            sliceDirty_ = false;
            ++uploads_;
            QMetaObject::invokeMethod(this, &SlicePane::uploadsChanged, Qt::QueuedConnection);
        }
        const QRectF target = imageRect().intersected(boundingRect());
        const QRectF r = imageRect();
        const QRectF src((target.x() - r.x()) / r.width() * shown_->width, (target.y() - r.y()) / r.height() * shown_->height,
                         target.width() / r.width() * shown_->width, target.height() / r.height() * shown_->height);
        node->setRect(target);
        node->setSourceRect(src);
        return node;
    }

    auto* node = dynamic_cast<QSGGeometryNode*>(old);
    if (!node) {
        delete old;
        node = new QSGGeometryNode;
        node->setGeometry(new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 4));
        auto* m = new SliceMaterial;
        node->setMaterial(m);
        node->setFlags(QSGNode::OwnsGeometry | QSGNode::OwnsMaterial);
        sliceDirty_ = true;
    }
    auto* m = static_cast<SliceMaterial*>(node->material());
    if (sliceDirty_) {
        m->texture->setData(*shown_, format);
        m->texture->setFiltering(format == QRhiTexture::R16F ? QSGTexture::Linear : QSGTexture::Nearest);
        sliceDirty_ = false;
        ++uploads_;
        QMetaObject::invokeMethod(this, &SlicePane::uploadsChanged, Qt::QueuedConnection);
    }
    QSGGeometry::updateTexturedRectGeometry(node->geometry(), boundingRect(), QRectF(0, 0, 1, 1));
    const QSizeF f = fit();
    m->u[0] = float(windowWidth_);
    m->u[1] = float(windowLevel_);
    m->u[2] = shown_->invert ? 1.f : 0.f;
    m->u[4] = float(pan_.x());
    m->u[5] = float(pan_.y());
    m->u[6] = float(f.width());
    m->u[7] = float(f.height());
    m->u[8] = float(zoom_);
    node->markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);
    return node;
}

}  // namespace btr
