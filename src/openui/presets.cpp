// SPDX-License-Identifier: MIT
#include "presets.h"

#include <algorithm>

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

}  // namespace btr
