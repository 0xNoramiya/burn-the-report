// SPDX-License-Identifier: MIT
// image://slice/<series>/<image>/<width>/<level>: a windowed slice as an image, for the series strip.
// Runs on Qt Quick's loader threads, so it keeps its own copy of the study and its own decoder.
#pragma once

#include <QMutex>
#include <QQuickImageProvider>
#include <memory>

#include "imaging/decode.h"
#include "study/study.h"

namespace btr {

class ThumbnailProvider : public QQuickImageProvider {
public:
    ThumbnailProvider();
    void setStudy(std::shared_ptr<const Study> study);
    QImage requestImage(const QString& id, QSize* size, const QSize& requestedSize) override;

private:
    QMutex mutex_;
    std::shared_ptr<const Study> study_;
    Decoder decoder_{2};
};

}  // namespace btr
