// SPDX-License-Identifier: MIT
#include "phantom.h"

#include <QDir>
#include <cmath>

#include "writer.h"

namespace btr::phantom {

namespace {

// Ellipsoid "radius": below 1 inside.
double r(const QVector3D& p, double cx, double cy, double cz, double ax, double ay, double az) {
    const double x = (p.x() - cx) / ax, y = (p.y() - cy) / ay, z = (p.z() - cz) / az;
    return std::sqrt(x * x + y * y + z * z);
}

constexpr double kHeadZ = 10;  // centre of the head
// Scalp, outer table, inner table: semi-axes in mm.
constexpr double kScalp[3] = {78, 98, 86}, kOuter[3] = {72, 92, 80}, kInner[3] = {65, 85, 73};

/// Thickness of the right convexity collection at (y, z): up to 8 mm, centred at z = 40.
double collection(double y, double z) {
    const double t = 1.0 - std::pow((z - 40) / 22.0, 2) - std::pow((y + 5) / 70.0, 2);
    return t > 0 ? 8.0 * std::sqrt(t) : 0;
}

QVector3D scalpBump() {
    QVector3D d(0.55f, -0.75f, 0.37f);  // left, anterior, up
    d.normalize();
    const double k = 1.0 / std::sqrt(std::pow(d.x() / kScalp[0], 2) + std::pow(d.y() / kScalp[1], 2) +
                                      std::pow(d.z() / kScalp[2], 2));
    return QVector3D(float(d.x() * k), float(d.y() * k), float(d.z() * k + kHeadZ));
}

quint32 hash(quint32 x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

}  // namespace

int imageAt(const SeriesSpec& s, double z) { return int(std::lround((z - kFirstZ) / s.thickness)) + 1; }
double zOf(const SeriesSpec& s, int image) { return kFirstZ + (image - 1) * s.thickness; }

float valueAt(const QVector3D& p) {
    static const QVector3D bump = scalpBump();
    const double rs = r(p, 0, 0, kHeadZ, kScalp[0], kScalp[1], kScalp[2]);
    const double ro = r(p, 0, 0, kHeadZ, kOuter[0], kOuter[1], kOuter[2]);
    const double ri = r(p, 0, 0, kHeadZ, kInner[0], kInner[1], kInner[2]);
    const double rb = r(p, bump.x(), bump.y(), bump.z(), 14, 14, 11);

    if (ro > 1) {
        // Outside the skull: the scalp, and the left frontal scalp collection on top of it.
        if (rb < 1 && ro < 1.25) return 55;
        if (rs < 1) return 30;
        return -1000;
    }
    if (ri > 1) {
        // The skull: dense tables, lighter diploe between them.
        const double depth = (1 - ro) / (1 - kInner[0] / kOuter[0]);  // 0 at the outer table, 1 at the inner
        return depth > 0.3 && depth < 0.7 ? 650 : 1500;
    }
    // Inside the skull. The right convexity collection pushes the brain surface in.
    if (p.x() < 0) {
        const double t = collection(p.y(), p.z());
        if (t > 0) {
            const double x = (p.x() - t / 2) / (kInner[0] - t / 2), y = p.y() / kInner[1], z = (p.z() - kHeadZ) / kInner[2];
            if (x * x + y * y + z * z > 1) return 68;
        }
    }
    if (std::abs(p.x()) < 0.9 && p.z() > -20 && ri < 0.97) return 55;  // falx
    // Lateral ventricles, third ventricle.
    if (r(p, -11, -2, 25, 6, 26, 11) < 1 || r(p, 11, -2, 25, 6, 26, 11) < 1) return 5;
    if (r(p, 0, 8, 8, 2.2f, 11, 7) < 1) return 5;
    // White matter deep, grey matter at the surface.
    if (r(p, 0, 0, kHeadZ + 4, kInner[0] * 0.8, kInner[1] * 0.82, kInner[2] * 0.75) < 1) return 28;
    return 38;
}

QStringList identifiers() {
    return {QStringLiteral("PHANTOM^DEMO"),     QStringLiteral("DEMO-0000"),         QStringLiteral("19000101"),
            QStringLiteral("EX-2026-000123"),   QStringLiteral("ROE^JANE"),          QStringLiteral("Example General Hospital"),
            QStringLiteral("CT-DEMO-01"),       QStringLiteral("OPERATOR^EXAMPLE"),  QStringLiteral("EXAMPLE-STATION-7"),
            QStringLiteral("1 Example Street"), QStringLiteral("PRIVATE-VALUE-4242"), QStringLiteral("20261213"),
            QStringLiteral("090000")};
}

bool write(const QString& dirPath, QString* error) {
    const QDir dir(dirPath);
    const QString study = dicom::uidFor(QStringLiteral("btr-phantom/study"));
    const QStringList ids = identifiers();
    QStringList files;
    for (const SeriesSpec& s : {kBrain, kBone}) {
        const QString series = dicom::uidFor(QStringLiteral("btr-phantom/series/%1").arg(s.number));
        for (int k = 1; k <= s.slices; ++k) {
            const double z = zOf(s, k);
            dicom::WriteSpec w;
            w.width = w.height = kSize;
            w.values.resize(kSize * kSize);
            const double x0 = -(kSize - 1) * kSpacing / 2, y0 = x0;
            for (int row = 0; row < kSize; ++row) {
                for (int col = 0; col < kSize; ++col) {
                    // 2 x 2 samples a pixel, for smooth edges.
                    double sum = 0;
                    for (int sy = 0; sy < 2; ++sy)
                        for (int sx = 0; sx < 2; ++sx)
                            sum += valueAt(QVector3D(float(x0 + (col + (sx - 0.5) * 0.5) * kSpacing),
                                                     float(y0 + (row + (sy - 0.5) * 0.5) * kSpacing), float(z)));
                    double v = sum / 4;
                    if (v > -900) {
                        const quint32 h = hash(quint32(s.number) * 0x9E3779B9u ^ quint32(k * 65536 + row * kSize + col));
                        // A sum of four uniforms: close enough to Gaussian for image noise.
                        double n = 0;
                        for (int b = 0; b < 4; ++b) n += double((h >> (b * 8)) & 0xff) / 255.0 - 0.5;
                        v += n * s.noise * 1.73;
                    }
                    w.values[row * kSize + col] = float(v);
                }
            }
            w.studyUid = study;
            w.seriesUid = series;
            w.sopInstanceUid = dicom::uidFor(QStringLiteral("btr-phantom/image/%1/%2").arg(s.number).arg(k));
            w.seriesNumber = s.number;
            w.instanceNumber = k;
            w.position = QVector3D(float(x0), float(y0), float(z));
            w.orientation = std::array<double, 6>{1, 0, 0, 0, 1, 0};
            w.spacing = kSpacing;
            w.thickness = s.thickness;
            w.windows = {{s.windowCenter, s.windowWidth}};
            w.windowNames = {QString::fromLatin1(s.windowName)};
            // Made-up identifiers, so the privacy tests have something to catch.
            w.tags = {{0x00100010, ids.at(0)}, {0x00100020, ids.at(1)}, {0x00100030, ids.at(2)},
                      {0x00080050, ids.at(3)}, {0x00080090, ids.at(4)}, {0x00080080, ids.at(5)},
                      {0x00200010, ids.at(6)}, {0x00081070, ids.at(7)}, {0x00081010, ids.at(8)},
                      {0x00080081, ids.at(9)}, {0x00090010, QStringLiteral("BTR PHANTOM")}, {0x00091001, ids.at(10)},
                      {0x00100040, QStringLiteral("O")}, {0x00080020, ids.at(11)}, {0x00080030, ids.at(12)},
                      {0x00080021, ids.at(11)}, {0x00080031, ids.at(12)},
                      {0x00081030, QStringLiteral("CT HEAD WITHOUT CONTRAST (SYNTHETIC PHANTOM)")},
                      {0x0008103e, QString::fromLatin1(s.description)}, {0x00181210, QString::fromLatin1(s.kernel)},
                      {0x00180015, QStringLiteral("HEAD")}, {0x00080008, QStringLiteral("ORIGINAL\\PRIMARY\\AXIAL")},
                      {0x00080070, QStringLiteral("BURN THE REPORT PHANTOM")}, {0x00180060, QStringLiteral("120")},
                      {0x00200052, dicom::uidFor(QStringLiteral("btr-phantom/frame"))},
                      {0x00201040, QString()}, {0x00080005, QStringLiteral("ISO_IR 100")}};
            const QString path = dir.filePath(QStringLiteral("DICOM/SE%1/IM%2").arg(s.number).arg(k, 4, 10, QLatin1Char('0')));
            if (!dicom::writeImage(path, w, error)) return false;
            files.append(path);
        }
    }
    return dicom::writeDicomdir(dirPath, files, error);
}

}  // namespace btr::phantom
