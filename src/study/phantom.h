// SPDX-License-Identifier: MIT
// The synthetic head CT used by --demo, the tests and the video. Every value is made up: there is
// no patient behind it. Two axial series and a DICOMDIR.
#pragma once

#include <QString>
#include <QVector3D>

namespace btr::phantom {

struct SeriesSpec {
    int number;
    const char* description;
    const char* kernel;
    double thickness;   // mm, also the spacing between slices
    int slices;
    double noise;       // HU, standard deviation
    double windowCenter, windowWidth;
    const char* windowName;
};

inline constexpr SeriesSpec kBrain{2, "HEAD AXIAL 5MM BRAIN", "SOFT", 5.0, 28, 3.0, 40, 80, "BRAIN"};
inline constexpr SeriesSpec kBone{3, "HEAD AXIAL 2.5MM BONE", "BONE", 2.5, 56, 12.0, 600, 2800, "BONE"};
inline constexpr int kSize = 256;
inline constexpr double kSpacing = 0.9;    // mm
inline constexpr double kFirstZ = -55.0;   // mm, image 1 of both series

/// Image number in a series for a table position, and back.
int imageAt(const SeriesSpec& s, double z);
double zOf(const SeriesSpec& s, int image);

/// The modality value (HU) at a point, without noise. Patient coordinates (LPS): +x is the
/// patient's left, +y posterior, +z up.
float valueAt(const QVector3D& p);

/// Writes DICOM/SE2, DICOM/SE3 and DICOMDIR under `dir`. Same bytes on every run.
bool write(const QString& dir, QString* error);

/// The made-up identifiers the phantom carries in its headers, for the privacy tests.
QStringList identifiers();

}  // namespace btr::phantom
