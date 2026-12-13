// SPDX-License-Identifier: MIT
#include "study.h"

#include "dicomcheck.h"

#include <QCoreApplication>
#include <QtCore/private/qzipreader_p.h>

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QHash>
#include <QStandardPaths>
#include <algorithm>
#include <set>

#include "dicomutil.h"
#include "gdcmReader.h"
#include "gdcmSequenceOfItems.h"

namespace btr {

int Series::indexOf(int imageNumber) const {
    for (int i = 0; i < images.size(); ++i)
        if (images.at(i).number == imageNumber) return i;
    return -1;
}

const Series* Study::seriesByNumber(int number) const {
    for (const Series& s : series)
        if (s.number == number) return &s;
    return nullptr;
}

int Study::imageCount() const {
    int n = 0;
    for (const Series& s : series) n += static_cast<int>(s.images.size());
    return n;
}

namespace {

QString findCaseInsensitive(const QDir& dir, const QString& name) {
    if (dir.exists(name)) return dir.filePath(name);
    for (const QString& e : dir.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden))
        if (e.compare(name, Qt::CaseInsensitive) == 0) return dir.filePath(e);
    return {};
}

QString findDicomdir(const QString& root) {
    const QFileInfo fi(root);
    if (fi.isFile()) return fi.fileName().compare(QStringLiteral("DICOMDIR"), Qt::CaseInsensitive) == 0 ? root : QString();
    const QDir d(root);
    QString p = findCaseInsensitive(d, QStringLiteral("DICOMDIR"));
    if (!p.isEmpty()) return p;
    for (const QString& sub : d.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        p = findCaseInsensitive(QDir(d.filePath(sub)), QStringLiteral("DICOMDIR"));
        if (!p.isEmpty()) return p;
    }
    return {};
}

QString extractZip(const QString& zipPath, QString* error) {
    QFile f(zipPath);
    if (!f.open(QIODevice::ReadOnly)) {
        *error = f.errorString();
        return {};
    }
    const QByteArray hash = QCryptographicHash::hash(zipPath.toUtf8() + QByteArray::number(QFileInfo(zipPath).size()),
                                                     QCryptographicHash::Sha1)
                                .toHex()
                                .left(16);
    const QString dest =
        QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)).filePath(QStringLiteral("zip/") + hash);
    if (QDir(dest).exists()) return dest;
    QZipReader zip(&f);
    if (!zip.isReadable()) {
        *error = QCoreApplication::translate("btr::study", "not a readable zip file");
        return {};
    }
    // Every entry must stay inside the destination: no "../" escapes.
    const QString base = QDir(dest).absolutePath();
    for (const QZipReader::FileInfo& e : zip.fileInfoList()) {
        const QString target = QDir::cleanPath(base + QLatin1Char('/') + e.filePath);
        if (!target.startsWith(base + QLatin1Char('/'))) {
            *error = QCoreApplication::translate("btr::study", "zip entry outside the archive: %1").arg(e.filePath);
            return {};
        }
        if (e.isDir) {
            QDir().mkpath(target);
        } else if (e.isFile) {
            QDir().mkpath(QFileInfo(target).absolutePath());
            QFile out(target);
            if (!out.open(QIODevice::WriteOnly) || out.write(zip.fileData(e.filePath)) < 0) {
                *error = out.errorString();
                return {};
            }
        }
    }
    return dest;
}

double dot(const QVector3D& a, const QVector3D& b) { return double(a.x()) * b.x() + double(a.y()) * b.y() + double(a.z()) * b.z(); }

}  // namespace

static QStringList dicomdirFilesUnguarded(const QString& dicomdirPath, QString* error) {
    dicom::quietGdcm();
    QString structure;
    if (!dicom::structureFitsFile(dicomdirPath, &structure)) {
        if (error) *error = structure;
        return {};
    }
    gdcm::Reader r;
    r.SetFileName(dicomdirPath.toLocal8Bit().constData());
    if (!r.Read()) {
        if (error) *error = QCoreApplication::translate("btr::study", "cannot read DICOMDIR");
        return {};
    }
    const gdcm::DataSet& ds = r.GetFile().GetDataSet();
    const gdcm::Tag records(0x0004, 0x1220);
    if (!ds.FindDataElement(records)) {
        if (error) *error = QCoreApplication::translate("btr::study", "DICOMDIR has no directory records");
        return {};
    }
    const gdcm::SmartPointer<gdcm::SequenceOfItems> sq = ds.GetDataElement(records).GetValueAsSQ();
    QStringList out;
    if (!sq) return out;
    const QDir base = QFileInfo(dicomdirPath).absoluteDir();
    for (gdcm::SequenceOfItems::SizeType i = 1; i <= sq->GetNumberOfItems(); ++i) {
        const gdcm::DataSet& item = sq->GetItem(i).GetNestedDataSet();
        const QString type = dicom::text(item, gdcm::Tag(0x0004, 0x1430)).toUpper();
        if (type != QLatin1String("IMAGE")) continue;
        const QString fileId = dicom::text(item, gdcm::Tag(0x0004, 0x1500));
        if (fileId.isEmpty()) continue;
        QDir d = base;
        QString path;
        const QStringList parts = fileId.split(QLatin1Char('\\'), Qt::SkipEmptyParts);
        for (int k = 0; k < parts.size(); ++k) {
            path = findCaseInsensitive(d, parts.at(k).trimmed());
            if (path.isEmpty()) break;
            if (k + 1 < parts.size()) d = QDir(path);
        }
        out.append(path.isEmpty() ? base.filePath(parts.join(QLatin1Char('/'))) : path);
    }
    return out;
}

// GDCM refuses some malformed files by throwing; a DICOMDIR must never take the app down.
QStringList dicomdirFiles(const QString& dicomdirPath, QString* error) {
    try {
        return dicomdirFilesUnguarded(dicomdirPath, error);
    } catch (...) {
        if (error) *error = QCoreApplication::translate("btr::study", "the DICOMDIR is malformed");
        return {};
    }
}

void sortImages(QList<Image>& images) {
    QSet<int> numbers;
    bool unique = true;
    for (const Image& im : images) {
        if (im.number <= 0 || numbers.contains(im.number)) unique = false;
        numbers.insert(im.number);
    }
    bool geometry = !images.isEmpty();
    for (const Image& im : images) geometry &= im.position.has_value() && im.orientation.has_value();
    if (unique || !geometry) {
        std::stable_sort(images.begin(), images.end(), [](const Image& a, const Image& b) {
            return a.number != b.number ? a.number < b.number : a.frame < b.frame;
        });
    } else {
        const auto& o = *images.first().orientation;
        const QVector3D row{float(o[0]), float(o[1]), float(o[2])}, col{float(o[3]), float(o[4]), float(o[5])};
        const QVector3D normal = QVector3D::crossProduct(row, col);
        std::stable_sort(images.begin(), images.end(), [&](const Image& a, const Image& b) {
            return dot(*a.position, normal) < dot(*b.position, normal);
        });
    }
    // Images with no usable number are numbered in order, so every image has one to cite.
    bool missing = false;
    for (const Image& im : images) missing |= im.number <= 0;
    if (missing || !unique)
        for (int i = 0; i < images.size(); ++i)
            if (images[i].number <= 0) images[i].number = i + 1;
}

Study loadStudy(const QString& rootIn, const Progress& progress, const std::function<bool()>& cancelled) {
    Study study;
    study.root = rootIn;
    QString root = rootIn;
    if (QFileInfo(root).isFile() && root.endsWith(QStringLiteral(".zip"), Qt::CaseInsensitive)) {
        QString error;
        root = extractZip(rootIn, &error);
        if (root.isEmpty()) {
            study.skipped.append({rootIn, error});
            return study;
        }
    }

    QStringList files;
    const QString dicomdir = findDicomdir(root);
    if (!dicomdir.isEmpty()) {
        QString error;
        files = dicomdirFiles(dicomdir, &error);
        study.fromDicomdir = !files.isEmpty();
        if (files.isEmpty()) study.skipped.append({dicomdir, error.isEmpty() ? QCoreApplication::translate("btr::study", "DICOMDIR lists no images") : error});
    }
    if (files.isEmpty()) {
        if (QFileInfo(root).isFile()) {
            files.append(root);
        } else {
            QDirIterator it(root, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString f = it.next();
                if (QFileInfo(f).fileName().compare(QStringLiteral("DICOMDIR"), Qt::CaseInsensitive) != 0) files.append(f);
            }
            files.sort();
        }
    }

    QHash<QString, Series> byUid;
    QStringList order;
    const int total = static_cast<int>(files.size());
    for (int i = 0; i < total; ++i) {
        if (cancelled && cancelled()) break;
        if (progress) progress(i, total);
        const QString& path = files.at(i);
        dicom::Header h;
        QString why;
        if (!dicom::readHeader(path, &h, &why)) {
            study.skipped.append({path, why});
            continue;
        }
        if (study.description.isEmpty()) study.description = h.studyDescription;
        const QString key = !h.seriesUid.isEmpty() ? h.seriesUid
                                                   : QStringLiteral("%1|%2").arg(h.seriesNumber).arg(h.seriesDescription);
        if (!byUid.contains(key)) {
            Series s;
            s.uid = h.seriesUid;
            s.number = h.seriesNumber;
            s.description = h.seriesDescription;
            s.modality = h.modality;
            s.bodyPart = h.bodyPart;
            s.kernel = h.kernel;
            s.imageType = h.imageType;
            s.sliceThickness = h.sliceThickness;
            byUid.insert(key, s);
            order.append(key);
        }
        Series& s = byUid[key];
        for (int f = 0; f < h.frames; ++f) {
            Image im;
            im.path = path;
            im.frame = f;
            im.number = h.frames > 1 ? f + 1 : h.instanceNumber;
            im.position = f < h.framePositions.size() ? std::optional(h.framePositions.at(f)) : h.position;
            im.orientation = h.orientation;
            im.spacingRow = h.spacingRow;
            im.spacingCol = h.spacingCol;
            im.rows = h.rows;
            im.cols = h.cols;
            im.windows = h.windows;
            s.images.append(im);
        }
    }
    if (progress) progress(total, total);

    for (const QString& key : order) {
        Series s = byUid.value(key);
        // Several multi-frame files in one series: number frames in order across them.
        QSet<QString> paths;
        for (const Image& im : s.images) paths.insert(im.path);
        bool multi = false;
        for (const Image& im : s.images) multi |= im.frame > 0;
        if (multi && paths.size() > 1)
            for (Image& im : s.images) im.number = 0;
        sortImages(s.images);
        study.series.append(s);
    }
    std::stable_sort(study.series.begin(), study.series.end(), [](const Series& a, const Series& b) { return a.number < b.number; });
    // Two series sharing a number would make "Se 3" ambiguous: renumber the later ones past the end.
    QSet<int> seen;
    int next = 0;
    for (const Series& s : study.series) next = std::max(next, s.number);
    for (Series& s : study.series) {
        if (seen.contains(s.number)) s.number = ++next;
        seen.insert(s.number);
    }
    return study;
}

}  // namespace btr
