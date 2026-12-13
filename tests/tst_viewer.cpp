// SPDX-License-Identifier: MIT
// The viewer's arithmetic: the DICOM window function, the presets, the CPU windowing path
// (MONOCHROME1 included), orientation labels, and the slice cache.
#include <QtTest>

#include "imaging/decode.h"
#include "imaging/presets.h"
#include "study/phantom.h"
#include "study/study.h"
#include "viewer/orientation.h"
#include "viewer/slicesource.h"

using namespace btr;

class TestViewer : public QObject {
    Q_OBJECT
    QTemporaryDir tmp;
    std::shared_ptr<const Study> study;

private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QVERIFY(tmp.isValid());
        QString error;
        QVERIFY2(phantom::write(tmp.path(), &error), qPrintable(error));
        study = std::make_shared<const Study>(loadStudy(tmp.path()));
        QCOMPARE(study->series.size(), 2);
    }

    // DICOM PS3.3 C.11.2.1.2.1, linear.
    void windowFunction_data() {
        QTest::addColumn<double>("x");
        QTest::addColumn<double>("width");
        QTest::addColumn<double>("level");
        QTest::addColumn<double>("expected");
        // Brain 80/40: 0 at or below level - 0.5 - (w - 1) / 2 = 0, 1 above 79.
        QTest::newRow("below") << -1000.0 << 80.0 << 40.0 << 0.0;
        QTest::newRow("lower edge") << 0.0 << 80.0 << 40.0 << 0.0;
        QTest::newRow("just inside") << 0.5 << 80.0 << 40.0 << (0.5 - 39.5) / 79.0 + 0.5;
        QTest::newRow("level") << 40.0 << 80.0 << 40.0 << (40 - 39.5) / 79.0 + 0.5;
        QTest::newRow("upper edge") << 79.0 << 80.0 << 40.0 << 1.0;
        QTest::newRow("above") << 3000.0 << 80.0 << 40.0 << 1.0;
        // Lung: a negative level.
        QTest::newRow("lung air") << -1000.0 << 1500.0 << -600.0 << (-1000 + 600.5) / 1499.0 + 0.5;
        // Width 1 is a threshold at the level.
        QTest::newRow("w1 below") << 39.0 << 1.0 << 40.0 << 0.0;
        QTest::newRow("w1 above") << 40.0 << 1.0 << 40.0 << 1.0;
        // A width below 1 is treated as 1, never as a division by zero.
        QTest::newRow("w0") << 41.0 << 0.0 << 40.0 << 1.0;
    }
    void windowFunction() {
        QFETCH(double, x);
        QFETCH(double, width);
        QFETCH(double, level);
        QFETCH(double, expected);
        QVERIFY2(qAbs(windowed(x, width, level) - expected) < 1e-9,
                 qPrintable(QString::number(windowed(x, width, level), 'g', 12)));
    }

    void windowIsMonotonic() {
        for (const Window& w : defaultPresets()) {
            double last = -1;
            for (double x = -2000; x <= 4000; x += 7.3) {
                const double v = windowed(x, w.width, w.level);
                QVERIFY(v >= last);
                QVERIFY(v >= 0 && v <= 1);
                last = v;
            }
        }
    }

    void presetsAreTheBriefs() {
        QList<std::tuple<QString, double, double>> got;
        for (const Window& w : defaultPresets()) got.append({w.name, w.width, w.level});
        const QList<std::tuple<QString, double, double>> expected{
            {"Brain", 80, 40},  {"Subdural", 200, 75},  {"Stroke", 40, 40},
            {"Bone", 2800, 600}, {"Soft tissue", 350, 40}, {"Lung", 1500, -600}};
        QCOMPARE(got, expected);
    }

    void cpuWindowing() {
        Pixels p;
        p.width = 4;
        p.height = 1;
        p.values = {-1000, 0, 40, 1000};
        const QImage img = renderWindowed(p, 80, 40);
        QCOMPARE(img.format(), QImage::Format_Grayscale8);
        QCOMPARE(img.size(), QSize(4, 1));
        const uchar* row = img.constScanLine(0);
        QCOMPARE(row[0], uchar(0));
        QCOMPARE(row[1], uchar(0));
        QVERIFY(qAbs(int(row[2]) - 129) <= 1);
        QCOMPARE(row[3], uchar(255));

        // MONOCHROME1: low values are white.
        p.invert = true;
        const QImage inv = renderWindowed(p, 80, 40);
        QCOMPARE(inv.constScanLine(0)[0], uchar(255));
        QCOMPARE(inv.constScanLine(0)[3], uchar(0));

        QVERIFY(renderWindowed(Pixels{}, 80, 40).isNull());
    }

    void orientationLabels_data() {
        QTest::addColumn<QList<double>>("iop");
        QTest::addColumn<QStringList>("edges");  // left, right, top, bottom
        // LPS: +x is the patient's left, +y posterior, +z head.
        QTest::newRow("axial") << QList<double>{1, 0, 0, 0, 1, 0} << QStringList{"R", "L", "A", "P"};
        QTest::newRow("coronal") << QList<double>{1, 0, 0, 0, 0, -1} << QStringList{"R", "L", "H", "F"};
        QTest::newRow("sagittal") << QList<double>{0, 1, 0, 0, 0, -1} << QStringList{"A", "P", "H", "F"};
        QTest::newRow("axial flipped") << QList<double>{-1, 0, 0, 0, -1, 0} << QStringList{"L", "R", "P", "A"};
    }
    void orientationLabels() {
        QFETCH(QList<double>, iop);
        QFETCH(QStringList, edges);
        std::array<double, 6> a{};
        std::copy(iop.cbegin(), iop.cend(), a.begin());
        const EdgeLabels e = edgeLabels(a);
        QCOMPARE((QStringList{e.left, e.right, e.top, e.bottom}), edges);
    }

    void obliqueAndUnknown() {
        QCOMPARE(directionLabel(QVector3D(0.8f, 0.6f, 0)), QStringLiteral("LP"));
        QCOMPARE(directionLabel(QVector3D(0, 0, 1)), QStringLiteral("H"));
        // A small component below the threshold is not named.
        QCOMPARE(directionLabel(QVector3D(1, 0.01f, 0)), QStringLiteral("L"));
        const EdgeLabels none = edgeLabels(std::nullopt);
        QVERIFY(none.left.isEmpty() && none.right.isEmpty() && none.top.isEmpty() && none.bottom.isEmpty());
    }

    void imageNumbersMapToIndexes() {
        SliceSource src;
        src.setStudy(study);
        const int s = src.seriesIndexOf(2);
        QVERIFY(s >= 0);
        QCOMPARE(src.seriesIndexOf(99), -1);
        const int count = src.imageCount(s);
        QVERIFY(count > 10);
        for (int i = 0; i < count; ++i) QCOMPARE(src.imageIndexOf(s, src.imageNumberAt(s, i)), i);
        // A number outside the series lands on the nearest image.
        QCOMPARE(src.imageIndexOf(s, -50), 0);
        QCOMPARE(src.imageIndexOf(s, 100000), count - 1);
    }

    void sliceCacheStaysInBudget() {
        SliceSource src;
        src.setStudy(study);
        const int s = src.seriesIndexOf(3);
        QVERIFY(s >= 0);
        QString error;
        const auto first = src.sliceNow(s, 0, &error);
        QVERIFY2(first && !first->isNull(), qPrintable(error));
        QCOMPARE(first->unit, QStringLiteral("HU"));
        const qint64 one = qint64(first->values.size()) * qint64(sizeof(float));
        src.setBudgetBytes(one * 5);
        for (int i = 0; i < src.imageCount(s); ++i) QVERIFY(src.sliceNow(s, i));
        QVERIFY2(src.cachedBytes() <= one * 5, qPrintable(QString::number(src.cachedBytes())));
        QVERIFY(src.cachedBytes() >= one);
        // The most recent stays; the oldest went.
        QVERIFY(src.slice(s, src.imageCount(s) - 1));
    }

    void sliceArrivesAsynchronously() {
        SliceSource src;
        src.setStudy(study);
        const int s = src.seriesIndexOf(2);
        QSignalSpy ready(&src, &SliceSource::sliceReady);
        QVERIFY(!src.slice(s, 5));  // queued
        QTRY_VERIFY(!ready.isEmpty());
        QCOMPARE(ready.first().at(0).toInt(), s);
        QCOMPARE(ready.first().at(1).toInt(), 5);
        QVERIFY(src.slice(s, 5));
        // Prefetch fills the neighbourhood, nearest first.
        src.prefetch(s, 10, 3);
        QTRY_VERIFY(src.slice(s, 7) && src.slice(s, 13));
    }

    void newStudyDropsTheCache() {
        SliceSource src;
        src.setStudy(study);
        QVERIFY(src.sliceNow(0, 0));
        QVERIFY(src.cachedBytes() > 0);
        src.setStudy(nullptr);
        QCOMPARE(src.cachedBytes(), 0);
        QCOMPARE(src.seriesCount(), 0);
        QVERIFY(!src.slice(0, 0));
    }

    void outOfRangeIsSafe() {
        SliceSource src;
        src.setStudy(study);
        QString error;
        QVERIFY(!src.sliceNow(7, 0, &error));
        QVERIFY(!src.sliceNow(0, 9999, &error));
        QVERIFY(!src.slice(-1, -1));
        QCOMPARE(src.imageCount(42), 0);
    }
};

QTEST_GUILESS_MAIN(TestViewer)
#include "tst_viewer.moc"
