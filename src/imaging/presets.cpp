// SPDX-License-Identifier: MIT
#include "imaging/presets.h"

#include <algorithm>

#include "imaging/decode.h"

namespace btr {

const QList<Window>& defaultPresets() {
    static const QList<Window> presets{
        {QStringLiteral("Brain"), 80, 40},        {QStringLiteral("Subdural"), 200, 75},
        {QStringLiteral("Stroke"), 40, 40},       {QStringLiteral("Bone"), 2800, 600},
        {QStringLiteral("Soft tissue"), 350, 40}, {QStringLiteral("Lung"), 1500, -600}};
    return presets;
}

double windowed(double x, double width, double level) {
    const double w = std::max(width, 1.0);
    if (x <= level - 0.5 - (w - 1) / 2) return 0;
    if (x > level - 0.5 + (w - 1) / 2) return 1;
    return std::clamp((x - (level - 0.5)) / (w - 1) + 0.5, 0.0, 1.0);
}

QImage renderWindowed(const Pixels& p, double width, double level) {
    QImage img(p.width, p.height, QImage::Format_Grayscale8);
    if (p.isNull()) return {};
    for (int y = 0; y < p.height; ++y) {
        uchar* line = img.scanLine(y);
        const float* row = p.values.constData() + qsizetype(y) * p.width;
        for (int x = 0; x < p.width; ++x) {
            double v = windowed(row[x], width, level);
            if (p.invert) v = 1 - v;
            line[x] = uchar(v * 255 + 0.5);
        }
    }
    return img;
}

}  // namespace btr
