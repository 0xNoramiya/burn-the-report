// SPDX-License-Identifier: MIT
// Orientation labels from ImageOrientationPatient (DICOM's LPS patient axes).
#pragma once

#include <QString>
#include <QVector3D>
#include <array>
#include <optional>

namespace btr {

/// The patient direction a vector points to: "L", "R", "A", "P", "H", "F", and up to three letters
/// for an oblique vector, the strongest first ("LA", "PFL").
QString directionLabel(const QVector3D& v);

struct EdgeLabels {
    QString left, right, top, bottom;
};
/// What each edge of the image faces. Empty when the orientation is unknown.
EdgeLabels edgeLabels(const std::optional<std::array<double, 6>>& orientation);

}  // namespace btr
