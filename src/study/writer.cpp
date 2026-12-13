// SPDX-License-Identifier: MIT
#include "writer.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <cmath>
#include <vector>

#include "gdcmAttribute.h"
#include "gdcmDICOMDIRGenerator.h"
#include "gdcmImage.h"
#include "gdcmImageChangeTransferSyntax.h"
#include "gdcmImageWriter.h"
#include "gdcmWriter.h"
#include "dicomutil.h"

namespace btr::dicom {

namespace {

void put(gdcm::DataSet& ds, quint16 group, quint16 element, const QString& value, gdcm::VR vr = gdcm::VR::INVALID) {
    QByteArray v = value.toLatin1();
    if (v.size() % 2) v.append(vr == gdcm::VR::UI ? '\0' : ' ');
    gdcm::DataElement de(gdcm::Tag(group, element));
    if (vr == gdcm::VR::INVALID && (group & 1)) vr = gdcm::VR::LO;  // private tags have no dictionary entry
    if (vr != gdcm::VR::INVALID) de.SetVR(vr);
    de.SetByteValue(v.constData(), gdcm::VL(quint32(v.size())));
    ds.Replace(de);
}

QString ds(double v) { return QString::number(v, 'g', 10); }

gdcm::TransferSyntax syntaxOf(Syntax s) {
    switch (s) {
        case Syntax::ExplicitLittle: return gdcm::TransferSyntax::ExplicitVRLittleEndian;
        case Syntax::ImplicitLittle: return gdcm::TransferSyntax::ImplicitVRLittleEndian;
        case Syntax::ExplicitBig: return gdcm::TransferSyntax::ExplicitVRBigEndian;
        case Syntax::JpegLossless: return gdcm::TransferSyntax::JPEGLosslessProcess14_1;
        case Syntax::JpegLs: return gdcm::TransferSyntax::JPEGLSLossless;
        case Syntax::Jpeg2000Lossless: return gdcm::TransferSyntax::JPEG2000Lossless;
        case Syntax::Rle: return gdcm::TransferSyntax::RLELossless;
        case Syntax::Deflated: return gdcm::TransferSyntax::DeflatedExplicitVRLittleEndian;
    }
    return gdcm::TransferSyntax::ExplicitVRLittleEndian;
}

}  // namespace

QString uidFor(const QString& name) {
    const QByteArray h = QCryptographicHash::hash(name.toUtf8(), QCryptographicHash::Sha256);
    quint64 a = 0, b = 0;
    for (int i = 0; i < 8; ++i) a = (a << 8) | quint8(h.at(i));
    for (int i = 8; i < 16; ++i) b = (b << 8) | quint8(h.at(i));
    // 2.25.<decimal of a 120-bit number>, kept under the 64-character limit.
    return QStringLiteral("2.25.%1%2").arg(a >> 8).arg(b % 1000000000000000ull, 15, 10, QLatin1Char('0'));
}

bool writeImage(const QString& path, const WriteSpec& s, QString* error) {
    quietGdcm();
    const qsizetype count = qsizetype(s.width) * s.height * s.frames;
    if (s.values.size() != count) {
        *error = QCoreApplication::translate("btr::study", "expected %1 values, got %2").arg(count).arg(s.values.size());
        return false;
    }
    gdcm::ImageWriter w;
    gdcm::Image& im = w.GetImage();
    im.SetNumberOfDimensions(s.frames > 1 ? 3 : 2);
    im.SetDimension(0, unsigned(s.width));
    im.SetDimension(1, unsigned(s.height));
    if (s.frames > 1) im.SetDimension(2, unsigned(s.frames));
    const gdcm::PixelFormat pf(1, quint16(s.bitsAllocated), quint16(s.bitsStored), quint16(s.bitsStored - 1),
                               quint16(s.isSigned ? 1 : 0));
    im.SetPixelFormat(pf);
    im.SetPhotometricInterpretation(s.monochrome1 ? gdcm::PhotometricInterpretation::MONOCHROME1
                                                  : gdcm::PhotometricInterpretation::MONOCHROME2);
    im.SetTransferSyntax(gdcm::TransferSyntax::ExplicitVRLittleEndian);
    im.SetSlope(s.slope);
    im.SetIntercept(s.intercept);
    im.SetSpacing(0, s.spacing);
    im.SetSpacing(1, s.spacing);
    if (s.position) {
        // SetOrigin(const double*) keeps only as many values as the image has dimensions: a 2D slice
        // would lose its z.
        im.SetOrigin(0, s.position->x());
        im.SetOrigin(1, s.position->y());
        im.SetOrigin(2, s.position->z());
    }
    if (s.orientation) im.SetDirectionCosines(s.orientation->data());

    const qint64 lo = s.isSigned ? -(qint64(1) << (s.bitsStored - 1)) : 0;
    const qint64 hi = s.isSigned ? (qint64(1) << (s.bitsStored - 1)) - 1 : (qint64(1) << s.bitsStored) - 1;
    const int bytes = s.bitsAllocated / 8;
    std::vector<char> raw(size_t(count) * size_t(bytes));
    for (qsizetype i = 0; i < count; ++i) {
        const qint64 v = std::clamp<qint64>(std::llround((s.values.at(i) - s.intercept) / s.slope), lo, hi);
        if (bytes == 1) {
            raw[size_t(i)] = char(v);
        } else {
            const quint16 u = quint16(v);
            memcpy(raw.data() + i * 2, &u, 2);
        }
    }
    gdcm::DataElement pixels(gdcm::Tag(0x7fe0, 0x0010));
    pixels.SetByteValue(raw.data(), gdcm::VL(quint32(raw.size())));
    im.SetDataElement(pixels);

    gdcm::DataSet& d = w.GetFile().GetDataSet();
    put(d, 0x0008, 0x0016, s.sopClassUid, gdcm::VR::UI);
    put(d, 0x0008, 0x0018, s.sopInstanceUid.isEmpty() ? uidFor(path) : s.sopInstanceUid, gdcm::VR::UI);
    put(d, 0x0008, 0x0060, s.modality, gdcm::VR::CS);
    if (!s.studyUid.isEmpty()) put(d, 0x0020, 0x000d, s.studyUid, gdcm::VR::UI);
    if (!s.seriesUid.isEmpty()) put(d, 0x0020, 0x000e, s.seriesUid, gdcm::VR::UI);
    if (s.seriesNumber) put(d, 0x0020, 0x0011, QString::number(*s.seriesNumber), gdcm::VR::IS);
    if (s.instanceNumber) put(d, 0x0020, 0x0013, QString::number(*s.instanceNumber), gdcm::VR::IS);
    if (s.thickness > 0) put(d, 0x0018, 0x0050, ds(s.thickness), gdcm::VR::DS);
    if (!s.windows.isEmpty()) {
        QStringList c, wd;
        for (const auto& [center, width] : s.windows) {
            c << ds(center);
            wd << ds(width);
        }
        put(d, 0x0028, 0x1050, c.join(QLatin1Char('\\')), gdcm::VR::DS);
        put(d, 0x0028, 0x1051, wd.join(QLatin1Char('\\')), gdcm::VR::DS);
        if (!s.windowNames.isEmpty()) put(d, 0x0028, 0x1055, s.windowNames.join(QLatin1Char('\\')), gdcm::VR::LO);
    }
    if (s.frames > 1) put(d, 0x0028, 0x0008, QString::number(s.frames), gdcm::VR::IS);
    for (auto it = s.tags.constBegin(); it != s.tags.constEnd(); ++it)
        put(d, quint16(it.key() >> 16), quint16(it.key() & 0xffff), it.value());

    const gdcm::TransferSyntax target = syntaxOf(s.syntax);
    if (s.syntax != Syntax::ExplicitLittle && target.IsEncapsulated()) {
        gdcm::ImageChangeTransferSyntax change;
        change.SetTransferSyntax(target);
        change.SetInput(im);
        if (!change.Change()) {
            *error = QCoreApplication::translate("btr::study", "cannot encode %1").arg(QString::fromLatin1(gdcm::TransferSyntax::GetTSString(target)));
            return false;
        }
        w.SetImage(change.GetOutput());
    } else if (s.syntax != Syntax::ExplicitLittle) {
        im.SetTransferSyntax(target);
        w.GetFile().GetHeader().SetDataSetTransferSyntax(target);
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    w.SetFileName(path.toLocal8Bit().constData());
    if (!w.Write()) {
        *error = QCoreApplication::translate("btr::study", "cannot write %1").arg(path);
        return false;
    }
    return true;
}

bool writeDicomdir(const QString& root, const QStringList& files, QString* error) {
    gdcm::DICOMDIRGenerator gen;
    std::vector<std::string> names;
    const QDir base(root);
    QStringList relative;
    for (const QString& f : files) {
        names.push_back(QFileInfo(f).absoluteFilePath().toStdString());
        relative.append(base.relativeFilePath(f));
    }
    gen.SetFilenames(names);
    gen.SetRootDirectory(QDir(root).absolutePath().toStdString());
    gen.SetDescriptor("BTR_PHANTOM");
    if (!gen.Generate()) {
        *error = QCoreApplication::translate("btr::study", "cannot build the DICOMDIR");
        return false;
    }
    gdcm::Writer w;
    // GDCM makes up a random instance UID for the file; a stable one keeps the bytes the same every run.
    gdcm::File& file = gen.GetFile();
    put(file.GetHeader(), 0x0002, 0x0003, uidFor(QStringLiteral("dicomdir:") + relative.join(QLatin1Char('|'))), gdcm::VR::UI);
    w.SetFile(file);
    w.SetFileName(base.filePath(QStringLiteral("DICOMDIR")).toLocal8Bit().constData());
    if (!w.Write()) {
        *error = QCoreApplication::translate("btr::study", "cannot write the DICOMDIR");
        return false;
    }
    return true;
}

}  // namespace btr::dicom
