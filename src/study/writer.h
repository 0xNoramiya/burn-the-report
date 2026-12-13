// SPDX-License-Identifier: MIT
// Writes DICOM images: the synthetic phantom, and the odd files the tests need.
#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QVector3D>
#include <QVector>
#include <array>
#include <optional>

namespace btr::dicom {

enum class Syntax { ExplicitLittle, ImplicitLittle, ExplicitBig, JpegLossless, JpegLs, Jpeg2000Lossless, Rle, Deflated };

struct WriteSpec {
    int width = 0, height = 0, frames = 1;
    QVector<float> values;  // modality values, frames one after another
    int bitsAllocated = 16, bitsStored = 12;
    bool isSigned = false;
    double slope = 1, intercept = -1024;
    bool monochrome1 = false;
    Syntax syntax = Syntax::ExplicitLittle;
    QString sopClassUid = QStringLiteral("1.2.840.10008.5.1.4.1.1.2");  // CT Image Storage
    QString studyUid, seriesUid, sopInstanceUid;
    std::optional<int> seriesNumber, instanceNumber;
    std::optional<QVector3D> position;
    std::optional<std::array<double, 6>> orientation;
    double spacing = 1, thickness = 0;
    QString modality = QStringLiteral("CT");
    QList<std::pair<double, double>> windows;  // center, width
    QStringList windowNames;
    QHash<quint32, QString> tags;  // (group << 16 | element) -> value, written as is
};

bool writeImage(const QString& path, const WriteSpec& spec, QString* error);

/// A DICOMDIR for the files under `root` (IDs relative to it, at most 8 upper-case characters a part).
bool writeDicomdir(const QString& root, const QStringList& files, QString* error);

/// A stable UID under 2.25 from a name, so generated studies are the same on every run.
QString uidFor(const QString& name);

}  // namespace btr::dicom
