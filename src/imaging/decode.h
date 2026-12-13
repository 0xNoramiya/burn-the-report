// SPDX-License-Identifier: MIT
// Pixel decoding: any transfer syntax GDCM reads, to modality values (HU for CT) as floats.
#pragma once

#include <QList>
#include <QMutex>
#include <QSharedPointer>
#include <QString>
#include <QVector>

#include "study/study.h"

namespace btr {

struct Pixels {
    int width = 0, height = 0;
    QVector<float> values;  // row-major, after Rescale Slope and Intercept
    bool invert = false;    // MONOCHROME1: low values are white
    bool color = false;     // converted from RGB or YBR to luminance
    QString unit;           // "HU" for CT, else empty
    float minValue = 0, maxValue = 0;
    [[nodiscard]] bool isNull() const { return values.isEmpty(); }
    [[nodiscard]] float at(int x, int y) const { return values.at(qsizetype(y) * width + x); }
};

/// Decodes files to frames; keeps the most recent files' frames. Safe to call from several threads.
class Decoder {
public:
    explicit Decoder(int cachedFiles = 8) : m_capacity(cachedFiles) {}
    Pixels decode(const Image& image, QString* error = nullptr);
    /// Every frame of a file.
    QList<Pixels> decodeFile(const QString& path, QString* error = nullptr);

private:
    QMutex m_mutex;
    int m_capacity;
    QList<std::pair<QString, QSharedPointer<const QList<Pixels>>>> m_cache;  // most recent first
};

}  // namespace btr
