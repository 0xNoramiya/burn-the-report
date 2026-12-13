// SPDX-License-Identifier: MIT
#include "thumbnails.h"

#include <QStringList>

#include "imaging/presets.h"

namespace btr {

ThumbnailProvider::ThumbnailProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

void ThumbnailProvider::setStudy(std::shared_ptr<const Study> study) {
    QMutexLocker lock(&mutex_);
    study_ = std::move(study);
}

QImage ThumbnailProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize) {
    const QStringList parts = id.split(u'/');
    if (parts.size() != 4) return {};
    bool ok[4] = {};
    const int seriesNumber = parts[0].toInt(&ok[0]);
    const int imageNumber = parts[1].toInt(&ok[1]);
    const double width = parts[2].toDouble(&ok[2]);
    const double level = parts[3].toDouble(&ok[3]);
    if (!(ok[0] && ok[1] && ok[2] && ok[3]) || width <= 0) return {};

    std::shared_ptr<const Study> study;
    {
        QMutexLocker lock(&mutex_);
        study = study_;
    }
    if (!study) return {};
    const btr::Image* found = nullptr;  // qualified: QQuickImageProvider has an enum value Image
    for (const Series& s : study->series) {
        if (s.number != seriesNumber) continue;
        for (const btr::Image& im : s.images)
            if (im.number == imageNumber) {
                found = &im;
                break;
            }
        if (!found && !s.images.isEmpty()) found = &s.images.at(s.images.size() / 2);
        break;
    }
    if (!found) return {};
    const Pixels p = decoder_.decode(*found);
    if (p.isNull()) return {};
    QImage img = renderWindowed(p, width, level);
    if (size) *size = img.size();
    if (requestedSize.isValid() && !img.isNull())
        img = img.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return img;
}

}  // namespace btr
