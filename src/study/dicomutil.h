// SPDX-License-Identifier: MIT
// Small helpers over GDCM: header reading without pixel data, text with the right character set.
#pragma once

#include <QList>
#include <QString>
#include <QVector3D>
#include <array>
#include <optional>

#include "study.h"

namespace gdcm {
class DataSet;
class Tag;
}  // namespace gdcm

namespace btr::dicom {

/// The header fields the app uses. Read up to the pixel data, never past it.
struct Header {
    QString sopClassUid, studyDescription, seriesUid, seriesDescription, modality, bodyPart, kernel, imageType;
    int seriesNumber = 0, instanceNumber = 0, frames = 1, rows = 0, cols = 0;
    double sliceThickness = 0, spacingRow = 0, spacingCol = 0;
    std::optional<QVector3D> position;
    std::optional<std::array<double, 6>> orientation;
    QList<QVector3D> framePositions;  // enhanced multi-frame: one per frame
    QList<WindowPreset> windows;
};

/// GDCM writes warnings and errors to stderr; turn them off unless BTR_GDCM_VERBOSE is set. Called by every
/// entry point here, so callers never need to.
void quietGdcm();

/// Reads the header. False, with a reason, for files that are not DICOM images.
bool readHeader(const QString& path, Header* out, QString* why);

/// A text element, trimmed of padding. `utf8`: the data set declares ISO_IR 192.
QString text(const gdcm::DataSet& ds, const gdcm::Tag& tag, bool utf8 = false);
/// A multi-valued decimal string ("1\0\0").
QList<double> numbers(const gdcm::DataSet& ds, const gdcm::Tag& tag);
/// An integer string or a binary US/SS value.
std::optional<int> integer(const gdcm::DataSet& ds, const gdcm::Tag& tag);

}  // namespace btr::dicom
