// SPDX-License-Identifier: MIT
#include "dicomcheck.h"

#include <QCoreApplication>
#include <QFile>
#include <cstring>
#include <limits>

#include "gdcm_zlib.h"

namespace btr::dicom {

namespace {

bool isLongVr(const char* vr) {
    static const char* longs[] = {"OB", "OD", "OF", "OL", "OV", "OW", "SQ", "UC", "UN", "UR", "UT", "SV", "UV"};
    for (const char* l : longs)
        if (vr[0] == l[0] && vr[1] == l[1]) return true;
    return false;
}

bool isVrLetters(const uchar* p) { return p[0] >= 'A' && p[0] <= 'Z' && p[1] >= 'A' && p[1] <= 'Z'; }

/// The VRs GDCM knows (gdcmVR.cxx, VRStrings).
bool isKnownVr(const char* vr) {
    static const char* known[] = {"AE", "AS", "AT", "CS", "DA", "DS", "DT", "FD", "FL", "IS", "LO", "LT",
                                  "OB", "OF", "OW", "PN", "SH", "SL", "SQ", "SS", "ST", "TM", "UI", "UL",
                                  "UN", "US", "UT", "OD", "OL", "UC", "UR", "OV", "SV", "UV"};
    for (const char* k : known)
        if (vr[0] == k[0] && vr[1] == k[1]) return true;
    return false;
}

/// Read the way GDCM reads it (VR::GetVRTypeFromFile): a printable pair is a VR, and one GDCM does not
/// know is UN, with two reserved bytes and a 32-bit length. Reading "HS" with a 16-bit length, as a
/// short VR, let a 20 KB DICOMDIR declare 4 GB that GDCM then allocated (found by fuzz/fuzz_dicom).
bool isVrPrintable(const uchar* p) { return p[0] >= ' ' && p[0] <= '~' && p[1] >= ' ' && p[1] <= '~'; }
bool hasLongLength(const char* vr) { return isLongVr(vr) || !isKnownVr(vr); }

class Walker {
public:
    Walker(const uchar* d, bool explicitVr, bool big, QString* why) : d_(d), explicit_(explicitVr), big_(big), why_(why) {}

    bool dataSet(qsizetype& pos, qsizetype end, int depth, bool untilItemEnd) {
        if (depth > kMaxDepth) return fail(QCoreApplication::translate("btr::study", "sequences nest deeper than %1 levels").arg(kMaxDepth));
        while (pos < end) {
            if (end - pos < 8) {
                if (depth == 0 && !untilItemEnd) return true;  // trailing padding after the last element
                return fail(QCoreApplication::translate("btr::study", "an element header is cut off at byte %1").arg(pos));
            }
            const quint16 group = u16(pos), element = u16(pos + 2);
            if (group == 0xFFFE) {
                if (element == 0xE00D && untilItemEnd) {
                    pos += 8;
                    return true;
                }
                return fail(QCoreApplication::translate("btr::study", "an item marker (FFFE,%1) outside a sequence at byte %2").arg(element, 4, 16, QLatin1Char('0')).arg(pos));
            }
            quint32 length = 0;
            qsizetype header = 8;
            char vr[2] = {0, 0};
            if (explicit_ && isVrPrintable(d_ + pos + 4)) {
                vr[0] = char(d_[pos + 4]);
                vr[1] = char(d_[pos + 5]);
                if (hasLongLength(vr)) {
                    if (end - pos < 12) return fail(QCoreApplication::translate("btr::study", "an element header is cut off at byte %1").arg(pos));
                    length = u32(pos + 8);
                    header = 12;
                } else {
                    length = u16(pos + 6);
                }
            } else {
                length = u32(pos + 4);  // implicit VR, or a broken explicit one read the way GDCM falls back
            }
            const qsizetype at = pos;
            pos += header;
            const bool sq = vr[0] == 'S' && vr[1] == 'Q';
            if (length == 0xFFFFFFFF) {
                if (group == 0x7FE0 && element == 0x0010) {
                    if (!fragments(pos, end, at)) return false;
                } else if (!items(pos, end, depth + 1, -1)) {
                    return false;
                }
                continue;
            }
            if (qsizetype(length) > end - pos)
                return fail(QCoreApplication::translate("btr::study", "element (%1,%2) at byte %3 declares %4 bytes, and only %5 remain")
                                .arg(group, 4, 16, QLatin1Char('0'))
                                .arg(element, 4, 16, QLatin1Char('0'))
                                .arg(at)
                                .arg(length)
                                .arg(end - pos));
            const qsizetype valueEnd = pos + qsizetype(length);
            // The one value checked: GDCM asserts on a Samples per Pixel other than 1, 3 or 4 (an abort in
            // a debug build, an exception in a release one; found by fuzz/fuzz_dicom). Icon images in
            // sequences have one too, so it is checked at every depth.
            if (group == 0x0028 && element == 0x0002 && length == 2) {
                const quint16 samples = u16(pos);
                if (samples != 1 && samples != 3 && samples != 4)
                    return fail(QCoreApplication::translate("btr::study", "Samples per Pixel is %1; DICOM allows 1, 3 or 4").arg(samples));
            }
            // A defined-length sequence: SQ, or in implicit VR anything whose value starts with an item.
            const bool looksLikeItems = !explicit_ && length >= 8 && u16(pos) == 0xFFFE && u16(pos + 2) == 0xE000;
            if (sq || looksLikeItems) {
                qsizetype inner = pos;
                if (!items(inner, valueEnd, depth + 1, valueEnd)) return false;
            }
            pos = valueEnd;
        }
        if (untilItemEnd) return fail(QCoreApplication::translate("btr::study", "an item has no end marker"));
        return true;
    }

private:
    /// Items until the sequence end marker (undefined length, `limit` < 0) or until `limit`.
    bool items(qsizetype& pos, qsizetype end, int depth, qsizetype limit) {
        if (depth > kMaxDepth) return fail(QCoreApplication::translate("btr::study", "sequences nest deeper than %1 levels").arg(kMaxDepth));
        const qsizetype stop = limit >= 0 ? limit : end;
        while (pos < stop) {
            if (stop - pos < 8) return fail(QCoreApplication::translate("btr::study", "an item header is cut off at byte %1").arg(pos));
            if (u16(pos) != 0xFFFE) return fail(QCoreApplication::translate("btr::study", "a sequence holds something other than items at byte %1").arg(pos));
            const quint16 element = u16(pos + 2);
            const quint32 length = u32(pos + 4);
            pos += 8;
            if (element == 0xE0DD) return true;  // sequence end
            if (element != 0xE000) return fail(QCoreApplication::translate("btr::study", "an unknown item marker at byte %1").arg(pos - 8));
            if (length == 0xFFFFFFFF) {
                if (!dataSet(pos, stop, depth, true)) return false;
                continue;
            }
            if (qsizetype(length) > stop - pos)
                return fail(QCoreApplication::translate("btr::study", "an item at byte %1 declares %2 bytes, and only %3 remain").arg(pos - 8).arg(length).arg(stop - pos));
            qsizetype inner = pos;
            if (!dataSet(inner, pos + qsizetype(length), depth, false)) return false;
            pos += qsizetype(length);
        }
        if (limit < 0) return fail(QCoreApplication::translate("btr::study", "a sequence has no end marker"));
        return true;
    }

    /// Encapsulated pixel data: an offset table and fragments, each a defined-length item.
    bool fragments(qsizetype& pos, qsizetype end, qsizetype at) {
        while (end - pos >= 8) {
            if (u16(pos) != 0xFFFE) break;
            const quint16 element = u16(pos + 2);
            const quint32 length = u32(pos + 4);
            pos += 8;
            if (element == 0xE0DD) return true;
            if (element != 0xE000 || qsizetype(length) > end - pos)
                return fail(QCoreApplication::translate("btr::study", "a pixel data fragment at byte %1 does not fit the file").arg(pos - 8));
            pos += qsizetype(length);
        }
        return fail(QCoreApplication::translate("btr::study", "the pixel data starting at byte %1 has no end marker").arg(at));
    }

    quint16 u16(qsizetype p) const {
        return big_ ? quint16(d_[p] << 8 | d_[p + 1]) : quint16(d_[p] | d_[p + 1] << 8);
    }
    quint32 u32(qsizetype p) const {
        return big_ ? quint32(d_[p]) << 24 | quint32(d_[p + 1]) << 16 | quint32(d_[p + 2]) << 8 | d_[p + 3]
                    : quint32(d_[p]) | quint32(d_[p + 1]) << 8 | quint32(d_[p + 2]) << 16 | quint32(d_[p + 3]) << 24;
    }
    bool fail(const QString& s) {
        if (why_) *why_ = s;
        return false;
    }

    const uchar* d_;
    bool explicit_, big_;
    QString* why_;
};

quint16 le16(const uchar* p) { return quint16(p[0] | p[1] << 8); }
quint32 le32(const uchar* p) { return quint32(p[0]) | quint32(p[1]) << 8 | quint32(p[2]) << 16 | quint32(p[3]) << 24; }

/// Inflates a raw deflate stream, refusing to produce more than `cap` bytes.
bool inflateCapped(const uchar* in, qsizetype n, qsizetype cap, QByteArray* out, QString* why) {
    z_stream zs;
    std::memset(&zs, 0, sizeof zs);
    if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) {
        if (why) *why = QCoreApplication::translate("btr::study", "cannot inflate the data set");
        return false;
    }
    out->clear();
    zs.next_in = const_cast<Bytef*>(in);
    zs.avail_in = uInt(qMin<qsizetype>(n, std::numeric_limits<uInt>::max()));
    char chunk[1 << 16];
    int rc = Z_OK;
    while (rc == Z_OK) {
        zs.next_out = reinterpret_cast<Bytef*>(chunk);
        zs.avail_out = sizeof chunk;
        rc = inflate(&zs, Z_NO_FLUSH);
        out->append(chunk, qsizetype(sizeof chunk - zs.avail_out));
        if (out->size() > cap) {
            inflateEnd(&zs);
            if (why) *why = QCoreApplication::translate("btr::study", "the deflated data set inflates past %1 MB").arg(cap >> 20);
            return false;
        }
        if (rc == Z_BUF_ERROR && zs.avail_in == 0) break;  // input ended without a stream end: GDCM decides
    }
    inflateEnd(&zs);
    if (rc != Z_STREAM_END && rc != Z_BUF_ERROR && rc != Z_OK) {
        if (why) *why = QCoreApplication::translate("btr::study", "the deflated data set is damaged");
        return false;
    }
    return true;
}

}  // namespace

namespace {
bool walk(QByteArrayView file, QString* why);
}

bool structureFits(QByteArrayView file, QString* why) {
    QString detail;
    if (walk(file, &detail)) return true;
    const bool marked = file.size() >= 132 && std::memcmp(file.data() + 128, "DICM", 4) == 0;
    if (why)
        *why = marked ? QCoreApplication::translate("btr::study", "damaged DICOM file: %1").arg(detail)
                      : QCoreApplication::translate("btr::study", "not a DICOM file");
    return false;
}

namespace {

bool walk(QByteArrayView file, QString* why) {
    const auto* d = reinterpret_cast<const uchar*>(file.data());
    const qsizetype n = file.size();
    qsizetype pos = 0;
    QByteArray syntax;
    if (n >= 132 && std::memcmp(d + 128, "DICM", 4) == 0) {
        // The file meta group: always explicit VR little endian.
        pos = 132;
        while (n - pos >= 8 && le16(d + pos) == 0x0002) {
            const quint16 element = le16(d + pos + 2);
            if (!isVrPrintable(d + pos + 4)) {
                if (why) *why = QCoreApplication::translate("btr::study", "the file meta information is not explicit VR");
                return false;
            }
            const char vr[2] = {char(d[pos + 4]), char(d[pos + 5])};
            qsizetype header = 8;
            quint32 length = le16(d + pos + 6);
            if (hasLongLength(vr)) {
                if (n - pos < 12) break;
                length = le32(d + pos + 8);
                header = 12;
            }
            if (qsizetype(length) > n - pos - header) {
                if (why) *why = QCoreApplication::translate("btr::study", "the file meta information declares more bytes than the file has");
                return false;
            }
            if (element == 0x0010) syntax = QByteArray(reinterpret_cast<const char*>(d + pos + header), qsizetype(length));
            pos += header + qsizetype(length);
        }
    }
    while (syntax.endsWith('\0') || syntax.endsWith(' ')) syntax.chop(1);

    bool explicitVr = true, big = false;
    if (syntax == "1.2.840.10008.1.2") {
        explicitVr = false;
    } else if (syntax == "1.2.840.10008.1.2.2") {
        big = true;
    } else if (syntax.isEmpty()) {
        // No meta group: a raw data set. Explicit when a VR follows the first tag.
        explicitVr = n - pos >= 6 && isVrLetters(d + pos + 4);
    }
    if (syntax == "1.2.840.10008.1.2.1.99") {
        QByteArray inflated;
        const qsizetype cap = qBound<qsizetype>(qsizetype(64) << 20, (n - pos) * 200, qsizetype(1) << 30);
        if (!inflateCapped(d + pos, n - pos, cap, &inflated, why)) return false;
        Walker w(reinterpret_cast<const uchar*>(inflated.constData()), true, false, why);
        qsizetype p = 0;
        return w.dataSet(p, inflated.size(), 0, false);
    }
    Walker w(d, explicitVr, big, why);
    return w.dataSet(pos, n, 0, false);
}

}  // namespace

bool structureFitsFile(const QString& path, QString* why) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (why) *why = f.errorString();
        return false;
    }
    if (f.size() == 0) {
        if (why) *why = QCoreApplication::translate("btr::study", "the file is empty");
        return false;
    }
    if (const uchar* m = f.map(0, f.size()))
        return structureFits(QByteArrayView(m, f.size()), why);
    const QByteArray all = f.readAll();
    return structureFits(all, why);
}

}  // namespace btr::dicom
