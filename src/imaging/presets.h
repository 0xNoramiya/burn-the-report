// SPDX-License-Identifier: MIT
// Window presets and the DICOM window/level transfer function the viewer's shader uses.
#pragma once

#include <QImage>
#include <QList>
#include <QString>

namespace btr {

struct Window {
    QString name;
    double width = 0, level = 0;
};

/// Brain 80/40, Subdural 200/75, Stroke 40/40, Bone 2800/600, Soft tissue 350/40, Lung 1500/-600.
const QList<Window>& defaultPresets();

/// DICOM PS3.3 C.11.2.1.2 (linear): the display value in [0, 1] of modality value `x`.
double windowed(double x, double width, double level);

struct Pixels;
/// The slice windowed on the CPU as 8-bit gray (MONOCHROME1 inverted): the software renderer's
/// path, key images in exports, thumbnails.
QImage renderWindowed(const Pixels& p, double width, double level);

}  // namespace btr
