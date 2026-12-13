// SPDX-License-Identifier: MIT
// A study as the disc has it: series of images, sorted the way reports number them.
#pragma once

#include <QList>
#include <QString>
#include <QStringList>
#include <QVector3D>
#include <array>
#include <functional>
#include <optional>

namespace btr {

struct WindowPreset {
    QString name;
    double width = 0, center = 0;
};

/// One displayable image: a single-frame instance, or one frame of a multi-frame instance.
struct Image {
    QString path;
    int frame = 0;            // frame index inside the file
    int number = 0;           // the "Im" a report cites: InstanceNumber, or the frame number
    std::optional<QVector3D> position;              // ImagePositionPatient, mm
    std::optional<std::array<double, 6>> orientation;  // ImageOrientationPatient
    double spacingRow = 0, spacingCol = 0;          // PixelSpacing, mm; 0 when absent
    int rows = 0, cols = 0;
    QList<WindowPreset> windows;  // stored in the file
};

struct Series {
    QString uid;  // SeriesInstanceUID: local only, never sent
    int number = 0;
    QString description, modality, bodyPart, kernel, imageType;
    double sliceThickness = 0;
    QList<Image> images;  // sorted
    [[nodiscard]] int firstNumber() const { return images.isEmpty() ? 0 : images.first().number; }
    [[nodiscard]] int lastNumber() const { return images.isEmpty() ? 0 : images.last().number; }
    /// Index of the image numbered `imageNumber`, or -1.
    [[nodiscard]] int indexOf(int imageNumber) const;
};

struct Skipped {
    QString path, reason;
};

struct Study {
    QString root;         // what was opened
    QString description;  // StudyDescription: local only (the top bar shows it)
    QList<Series> series;  // by series number
    QList<Skipped> skipped;
    bool fromDicomdir = false;
    [[nodiscard]] const Series* seriesByNumber(int number) const;
    [[nodiscard]] int imageCount() const;
};

/// Progress: files done, files in total. Return false from `cancelled` checks to go on.
using Progress = std::function<void(int done, int total)>;

/// Opens a folder, a disc, a DICOMDIR file or a .zip. Uses the DICOMDIR when there is one, else
/// scans every file under `root`. Files that are not DICOM, or not images, are listed in `skipped`
/// with the reason; nothing in them is fatal.
Study loadStudy(const QString& root, const Progress& progress = {}, const std::function<bool()>& cancelled = {});

/// Sorts images by InstanceNumber; when numbers are missing or repeated, by ImagePositionPatient
/// projected on the slice normal. Exposed for the tests.
void sortImages(QList<Image>& images);

/// The DICOMDIR's image files, resolved against the folder it is in (case-insensitive, as discs
/// write upper case). Empty when the file is not a readable DICOMDIR.
QStringList dicomdirFiles(const QString& dicomdirPath, QString* error = nullptr);

}  // namespace btr
