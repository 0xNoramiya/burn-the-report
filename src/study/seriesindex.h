// SPDX-License-Identifier: MIT
// What the model learns about the images: a short index, built from an allow-list of fields.
#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>

#include "guard/guard.h"
#include "study.h"

namespace btr {
struct LanguagePack;

/// The only keys a series entry can have. Nothing else from the DICOM header leaves the computer:
/// no UIDs, names, dates, IDs, institution, device or private tags.
const QStringList& seriesIndexKeys();

/// "axial", "coronal", "sagittal", "oblique" or "" from ImageOrientationPatient.
QString planeOf(const Series& series);

/// One entry per series. Free text (description, kernel) goes through the same redaction as the
/// report, so a name typed into a series description is replaced before it is sent.
QJsonArray seriesIndex(const Study& study, const LanguagePack& pack);

/// What the guard checks references against: every series number and its image numbers.
QList<guard::SeriesInfo> seriesInfo(const Study& study);

}  // namespace btr
