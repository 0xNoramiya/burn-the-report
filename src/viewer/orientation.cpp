// SPDX-License-Identifier: MIT
#include "orientation.h"

#include <QList>
#include <algorithm>
#include <cmath>

namespace btr {

QString directionLabel(const QVector3D& v) {
    struct Axis {
        float value;
        QChar positive, negative;
    };
    // LPS: +x is the patient's left, +y posterior, +z head.
    QList<Axis> axes{{v.x(), u'L', u'R'}, {v.y(), u'P', u'A'}, {v.z(), u'H', u'F'}};
    std::stable_sort(axes.begin(), axes.end(),
                     [](const Axis& a, const Axis& b) { return std::abs(a.value) > std::abs(b.value); });
    QString out;
    for (const Axis& a : axes)
        if (std::abs(a.value) > 0.25f) out += a.value > 0 ? a.positive : a.negative;
    return out;
}

EdgeLabels edgeLabels(const std::optional<std::array<double, 6>>& o) {
    if (!o) return {};
    const QVector3D row{float((*o)[0]), float((*o)[1]), float((*o)[2])};
    const QVector3D col{float((*o)[3]), float((*o)[4]), float((*o)[5])};
    if (row.isNull() || col.isNull()) return {};
    // The row direction runs left to right across the image, the column direction top to bottom.
    return {directionLabel(-row), directionLabel(row), directionLabel(-col), directionLabel(col)};
}

}  // namespace btr
