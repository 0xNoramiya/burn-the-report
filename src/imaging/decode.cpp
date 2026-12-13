// SPDX-License-Identifier: MIT
#include "decode.h"

#include <QCoreApplication>
#include <algorithm>
#include <cstring>
#include <limits>
#include <vector>

#include "gdcmImage.h"
#include "gdcmImageReader.h"
#include "study/dicomcheck.h"
#include "study/dicomutil.h"

namespace btr {

namespace {

template <typename T>
void toFloat(const char* src, qsizetype count, int samples, float* dst) {
    for (qsizetype i = 0; i < count; ++i) {
        if (samples == 1) {
            T v;
            std::memcpy(&v, src + i * sizeof(T), sizeof(T));
            dst[i] = float(v);
        } else {
            T rgb[3];
            std::memcpy(rgb, src + i * 3 * sizeof(T), 3 * sizeof(T));
            dst[i] = 0.299f * float(rgb[0]) + 0.587f * float(rgb[1]) + 0.114f * float(rgb[2]);
        }
    }
}

/// Stored values with fewer bits than allocated: drop the bits above, sign-extend signed ones.
void fixBits(QVector<float>& v, int stored, int allocated, bool isSigned) {
    if (stored <= 0 || stored >= allocated || allocated > 32) return;
    const quint32 mask = (quint32(1) << stored) - 1;
    for (float& f : v) {
        quint32 u = quint32(qint64(f)) & mask;
        if (isSigned && (u >> (stored - 1)) & 1u)
            f = float(qint64(u) - (qint64(1) << stored));
        else
            f = float(u);
    }
}

}  // namespace

QList<Pixels> Decoder::decodeFile(const QString& path, QString* error) {
    {
        QMutexLocker lock(&m_mutex);
        for (int i = 0; i < m_cache.size(); ++i)
            if (m_cache.at(i).first == path) {
                auto hit = m_cache.takeAt(i);
                m_cache.prepend(hit);
                return *hit.second;
            }
    }
    auto fail = [&](const QString& why) {
        if (error) *error = why;
        return QList<Pixels>();
    };
    // GDCM refuses some malformed files by throwing (gdcm_assert throws in every build type, as for a
    // Samples per Pixel of 2); a file must never take the app down.
    try {
        dicom::quietGdcm();
        QString structure;
        if (!dicom::structureFitsFile(path, &structure)) return fail(structure);
        gdcm::ImageReader r;
        r.SetFileName(path.toLocal8Bit().constData());
        if (!r.Read()) return fail(QCoreApplication::translate("btr::imaging", "cannot read the image"));
        const gdcm::Image& im = r.GetImage();
        const unsigned* dims = im.GetDimensions();
        const int width = int(dims[0]), height = int(dims[1]);
        const int frames = im.GetNumberOfDimensions() > 2 ? int(dims[2]) : 1;
        if (width <= 0 || height <= 0) return fail(QCoreApplication::translate("btr::imaging", "image has no size"));
        const gdcm::PixelFormat pf = im.GetPixelFormat();
        const int samples = pf.GetSamplesPerPixel();
        if (samples != 1 && samples != 3) return fail(QCoreApplication::translate("btr::imaging", "%1 samples per pixel is not supported").arg(samples));
        std::vector<char> buf(im.GetBufferLength());
        if (!im.GetBuffer(buf.data())) return fail(QCoreApplication::translate("btr::imaging", "cannot decode the pixel data (transfer syntax %1)")
                                                        .arg(QString::fromLatin1(gdcm::TransferSyntax::GetTSString(im.GetTransferSyntax()))));
        const qsizetype count = qsizetype(width) * height;
        const qsizetype frameBytes = count * samples * pf.GetPixelSize() / samples;
        if (qsizetype(buf.size()) < frameBytes * frames) return fail(QCoreApplication::translate("btr::imaging", "pixel data is shorter than the image"));

        const gdcm::PhotometricInterpretation pi = im.GetPhotometricInterpretation();
        const bool invert = pi == gdcm::PhotometricInterpretation::MONOCHROME1;
        // GDCM hands back RGB for YBR_FULL_422 JPEG; plain YBR_FULL would need converting, and is rare in CT and MR.
        const bool color = samples == 3;
        const double slope = im.GetSlope() == 0 ? 1.0 : im.GetSlope();
        const double intercept = im.GetIntercept();
        gdcm::Reader& hdr = r;
        const QString modality = dicom::text(hdr.GetFile().GetDataSet(), gdcm::Tag(0x0008, 0x0060));

        QList<Pixels> out;
        for (int f = 0; f < frames; ++f) {
            Pixels p;
            p.width = width;
            p.height = height;
            p.invert = invert;
            p.color = color;
            p.unit = modality == QLatin1String("CT") ? QStringLiteral("HU") : QString();
            p.values.resize(count);
            const char* src = buf.data() + frameBytes * f;
            switch (pf.GetScalarType()) {
                case gdcm::PixelFormat::UINT8: toFloat<quint8>(src, count, samples, p.values.data()); break;
                case gdcm::PixelFormat::INT8: toFloat<qint8>(src, count, samples, p.values.data()); break;
                case gdcm::PixelFormat::UINT16: toFloat<quint16>(src, count, samples, p.values.data()); break;
                case gdcm::PixelFormat::INT16: toFloat<qint16>(src, count, samples, p.values.data()); break;
                case gdcm::PixelFormat::UINT32: toFloat<quint32>(src, count, samples, p.values.data()); break;
                case gdcm::PixelFormat::INT32: toFloat<qint32>(src, count, samples, p.values.data()); break;
                case gdcm::PixelFormat::FLOAT32: toFloat<float>(src, count, samples, p.values.data()); break;
                case gdcm::PixelFormat::FLOAT64: toFloat<double>(src, count, samples, p.values.data()); break;
                default: return fail(QCoreApplication::translate("btr::imaging", "pixel type is not supported"));
            }
            if (samples == 1 && pf.GetScalarType() != gdcm::PixelFormat::FLOAT32 && pf.GetScalarType() != gdcm::PixelFormat::FLOAT64)
                fixBits(p.values, pf.GetBitsStored(), pf.GetBitsAllocated(), pf.GetPixelRepresentation() == 1);
            float lo = std::numeric_limits<float>::max(), hi = std::numeric_limits<float>::lowest();
            for (float& v : p.values) {
                v = float(v * slope + intercept);
                lo = std::min(lo, v);
                hi = std::max(hi, v);
            }
            p.minValue = lo;
            p.maxValue = hi;
            out.append(std::move(p));
        }

        QMutexLocker lock(&m_mutex);
        m_cache.prepend({path, QSharedPointer<const QList<Pixels>>::create(out)});
        while (m_cache.size() > m_capacity) m_cache.removeLast();
        return out;
    } catch (...) {
        return fail(QCoreApplication::translate("btr::imaging", "the image is malformed"));
    }
}

Pixels Decoder::decode(const Image& image, QString* error) {
    const QList<Pixels> frames = decodeFile(image.path, error);
    if (image.frame < 0 || image.frame >= frames.size()) {
        if (error && error->isEmpty()) *error = QCoreApplication::translate("btr::imaging", "frame %1 is not in the file").arg(image.frame + 1);
        return {};
    }
    return frames.at(image.frame);
}

}  // namespace btr
