// SPDX-License-Identifier: MIT
#include "dicomutil.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <mutex>
#include <set>

#include "dicomcheck.h"
#include "gdcmByteValue.h"
#include "gdcmDataSet.h"
#include "gdcmMediaStorage.h"
#include "gdcmReader.h"
#include "gdcmSequenceOfItems.h"
#include "gdcmTag.h"
#include "gdcmTrace.h"

namespace btr::dicom {

namespace {

const gdcm::DataSet* firstItem(const gdcm::DataSet& ds, const gdcm::Tag& seq) {
    if (!ds.FindDataElement(seq)) return nullptr;
    const gdcm::SmartPointer<gdcm::SequenceOfItems> sq = ds.GetDataElement(seq).GetValueAsSQ();
    if (!sq || sq->GetNumberOfItems() < 1) return nullptr;
    return &sq->GetItem(1).GetNestedDataSet();
}

/// Looks a tag up in the data set, then in the shared functional groups (enhanced multi-frame).
const gdcm::DataSet* withTag(const gdcm::DataSet& ds, const gdcm::Tag& tag, const gdcm::Tag& macro) {
    if (ds.FindDataElement(tag) && !ds.GetDataElement(tag).IsEmpty()) return &ds;
    if (const gdcm::DataSet* shared = firstItem(ds, gdcm::Tag(0x5200, 0x9229)))
        if (const gdcm::DataSet* m = firstItem(*shared, macro))
            if (m->FindDataElement(tag)) return m;
    if (const gdcm::DataSet* perFrame = firstItem(ds, gdcm::Tag(0x5200, 0x9230)))
        if (const gdcm::DataSet* m = firstItem(*perFrame, macro))
            if (m->FindDataElement(tag)) return m;
    return nullptr;
}

}  // namespace

void quietGdcm() {
    static std::once_flag once;
    std::call_once(once, [] {
        if (qEnvironmentVariableIsSet("BTR_GDCM_VERBOSE")) return;
        gdcm::Trace::WarningOff();
        gdcm::Trace::DebugOff();
        gdcm::Trace::ErrorOff();  // every failure is reported with a reason of our own
    });
}

QString text(const gdcm::DataSet& ds, const gdcm::Tag& tag, bool utf8) {
    if (!ds.FindDataElement(tag)) return {};
    const gdcm::ByteValue* bv = ds.GetDataElement(tag).GetByteValue();
    if (!bv || !bv->GetPointer()) return {};
    const QByteArray raw(bv->GetPointer(), static_cast<qsizetype>(bv->GetLength()));
    QString s = utf8 ? QString::fromUtf8(raw) : QString::fromLatin1(raw);
    while (!s.isEmpty() && (s.back() == QChar(0) || s.back().isSpace())) s.chop(1);
    return s.trimmed();
}

QList<double> numbers(const gdcm::DataSet& ds, const gdcm::Tag& tag) {
    QList<double> out;
    for (const QString& part : text(ds, tag).split(QLatin1Char('\\'))) {
        bool ok = false;
        const double v = part.trimmed().toDouble(&ok);
        if (!ok) return {};
        out.append(v);
    }
    return out;
}

std::optional<int> integer(const gdcm::DataSet& ds, const gdcm::Tag& tag) {
    if (!ds.FindDataElement(tag)) return std::nullopt;
    const gdcm::DataElement& de = ds.GetDataElement(tag);
    const gdcm::ByteValue* bv = de.GetByteValue();
    if (!bv || !bv->GetPointer()) return std::nullopt;
    // Rows, Columns and friends are US; read binary when the length says so and the text is not a number.
    bool ok = false;
    const int v = text(ds, tag).toInt(&ok);
    if (ok) return v;
    if (bv->GetLength() == 2) {
        quint16 u;
        memcpy(&u, bv->GetPointer(), 2);
        return int(u);
    }
    if (bv->GetLength() == 4) {
        quint32 u;
        memcpy(&u, bv->GetPointer(), 4);
        return int(u);
    }
    return std::nullopt;
}

static bool readHeaderUnguarded(const QString& path, Header* h, QString* why) {
    quietGdcm();
    if (!QFileInfo::exists(path)) {
        *why = QCoreApplication::translate("btr::study", "file is missing");
        return false;
    }
    // GDCM allocates whatever a file declares; the structure is checked first.
    if (!structureFitsFile(path, why)) return false;
    gdcm::Reader r;
    r.SetFileName(path.toLocal8Bit().constData());
    const std::set<gdcm::Tag> skip;
    if (!r.ReadUpToTag(gdcm::Tag(0x7fe0, 0x0010), skip)) {
        *why = QCoreApplication::translate("btr::study", "not a DICOM file");
        return false;
    }
    const gdcm::DataSet& ds = r.GetFile().GetDataSet();
    gdcm::MediaStorage ms;
    ms.SetFromFile(r.GetFile());
    if (ms == gdcm::MediaStorage::MediaStorageDirectoryStorage) {
        *why = QCoreApplication::translate("btr::study", "a DICOMDIR, not an image");
        return false;
    }
    h->rows = integer(ds, gdcm::Tag(0x0028, 0x0010)).value_or(0);
    h->cols = integer(ds, gdcm::Tag(0x0028, 0x0011)).value_or(0);
    if (h->rows <= 0 || h->cols <= 0) {
        const QString modality = text(ds, gdcm::Tag(0x0008, 0x0060));
        *why = modality.isEmpty() ? QCoreApplication::translate("btr::study", "DICOM without an image")
                                  : QCoreApplication::translate("btr::study", "DICOM %1 without an image").arg(modality);
        return false;
    }
    const bool utf8 = text(ds, gdcm::Tag(0x0008, 0x0005)).contains(QLatin1String("ISO_IR 192"));
    h->sopClassUid = text(ds, gdcm::Tag(0x0008, 0x0016));
    h->studyDescription = text(ds, gdcm::Tag(0x0008, 0x1030), utf8);
    h->seriesUid = text(ds, gdcm::Tag(0x0020, 0x000e));
    h->seriesDescription = text(ds, gdcm::Tag(0x0008, 0x103e), utf8);
    h->modality = text(ds, gdcm::Tag(0x0008, 0x0060));
    h->bodyPart = text(ds, gdcm::Tag(0x0018, 0x0015), utf8);
    h->kernel = text(ds, gdcm::Tag(0x0018, 0x1210), utf8);
    h->imageType = text(ds, gdcm::Tag(0x0008, 0x0008));
    h->seriesNumber = integer(ds, gdcm::Tag(0x0020, 0x0011)).value_or(0);
    h->instanceNumber = integer(ds, gdcm::Tag(0x0020, 0x0013)).value_or(0);
    h->frames = std::max(1, integer(ds, gdcm::Tag(0x0028, 0x0008)).value_or(1));

    const gdcm::Tag pixelMeasures(0x0028, 0x9110), planeOrientation(0x0020, 0x9116), planePosition(0x0020, 0x9113);
    if (const gdcm::DataSet* d = withTag(ds, gdcm::Tag(0x0018, 0x0050), pixelMeasures)) {
        const QList<double> t = numbers(*d, gdcm::Tag(0x0018, 0x0050));
        if (!t.isEmpty()) h->sliceThickness = t.first();
    }
    if (const gdcm::DataSet* d = withTag(ds, gdcm::Tag(0x0028, 0x0030), pixelMeasures)) {
        const QList<double> s = numbers(*d, gdcm::Tag(0x0028, 0x0030));
        if (s.size() == 2) {
            h->spacingRow = s.at(0);
            h->spacingCol = s.at(1);
        }
    }
    if (const gdcm::DataSet* d = withTag(ds, gdcm::Tag(0x0020, 0x0037), planeOrientation)) {
        const QList<double> o = numbers(*d, gdcm::Tag(0x0020, 0x0037));
        if (o.size() == 6) h->orientation = std::array<double, 6>{o[0], o[1], o[2], o[3], o[4], o[5]};
    }
    const QList<double> p = numbers(ds, gdcm::Tag(0x0020, 0x0032));
    if (p.size() == 3) h->position = QVector3D(float(p[0]), float(p[1]), float(p[2]));
    if (h->frames > 1 && ds.FindDataElement(gdcm::Tag(0x5200, 0x9230))) {
        const gdcm::SmartPointer<gdcm::SequenceOfItems> sq = ds.GetDataElement(gdcm::Tag(0x5200, 0x9230)).GetValueAsSQ();
        if (sq && int(sq->GetNumberOfItems()) == h->frames) {
            for (gdcm::SequenceOfItems::SizeType i = 1; i <= sq->GetNumberOfItems(); ++i) {
                const gdcm::DataSet* pp = firstItem(sq->GetItem(i).GetNestedDataSet(), planePosition);
                const QList<double> v = pp ? numbers(*pp, gdcm::Tag(0x0020, 0x0032)) : QList<double>();
                if (v.size() != 3) {
                    h->framePositions.clear();
                    break;
                }
                h->framePositions.append(QVector3D(float(v[0]), float(v[1]), float(v[2])));
            }
        }
    }

    const QList<double> centers = numbers(ds, gdcm::Tag(0x0028, 0x1050));
    const QList<double> widths = numbers(ds, gdcm::Tag(0x0028, 0x1051));
    const QStringList names = text(ds, gdcm::Tag(0x0028, 0x1055), utf8).split(QLatin1Char('\\'));
    for (int i = 0; i < std::min(centers.size(), widths.size()); ++i)
        if (widths.at(i) > 0)
            h->windows.append({i < names.size() && !names.at(i).trimmed().isEmpty() ? names.at(i).trimmed()
                                                                                     : QCoreApplication::translate("btr::study", "Stored %1").arg(i + 1),
                               widths.at(i), centers.at(i)});
    return true;
}

// GDCM refuses some malformed files by throwing (gdcm_assert throws in every build type); a file must
// never take the app down.
bool readHeader(const QString& path, Header* h, QString* why) {
    try {
        return readHeaderUnguarded(path, h, why);
    } catch (...) {
        *why = QCoreApplication::translate("btr::study", "the file is malformed");
        return false;
    }
}

}  // namespace btr::dicom
