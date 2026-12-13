// SPDX-License-Identifier: MIT
#include "bench.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTimer>
#include <algorithm>
#include <cmath>

#include "study/phantom.h"
#include "study/study.h"
#include "study/writer.h"
#include "viewer/slicepane.h"
#include "viewer/slicesource.h"
#include "viewer/studyviewport.h"

namespace btr {

namespace {

constexpr int kSlices = 40;

bool writeSeries(const QString& dir, int number, int size, QString* why) {
    const double fov = 230.0;  // mm
    const double spacing = fov / size;
    for (int k = 0; k < kSlices; ++k) {
        dicom::WriteSpec spec;
        spec.width = spec.height = size;
        spec.values.resize(qsizetype(size) * size);
        const double z = -40.0 + k * 2.5;
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
                spec.values[qsizetype(y) * size + x] =
                    phantom::valueAt(QVector3D(float(-fov / 2 + (x + 0.5) * spacing), float(-fov / 2 + (y + 0.5) * spacing), float(z)));
        spec.studyUid = dicom::uidFor(QStringLiteral("bench-study"));
        spec.seriesUid = dicom::uidFor(QStringLiteral("bench-series-%1").arg(number));
        spec.sopInstanceUid = dicom::uidFor(QStringLiteral("bench-%1-%2").arg(number).arg(k));
        spec.seriesNumber = number;
        spec.instanceNumber = k + 1;
        spec.position = QVector3D(float(-fov / 2), float(-fov / 2), float(z));
        spec.orientation = std::array<double, 6>{1, 0, 0, 0, 1, 0};
        spec.spacing = spacing;
        spec.thickness = 2.5;
        spec.tags.insert(0x0008103E, QStringLiteral("BENCH %1x%1").arg(size));
        if (!dicom::writeImage(QStringLiteral("%1/SE%2/IM%3").arg(dir).arg(number).arg(k + 1), spec, why)) return false;
    }
    return true;
}

double percentile(QList<double> v, double p) {
    if (v.isEmpty()) return 0;
    std::sort(v.begin(), v.end());
    return v.at(std::min(qsizetype(v.size() - 1), qsizetype(std::floor(p * double(v.size())))));
}

}  // namespace

int runBench(QQmlEngine& engine, const BenchOptions& o) {
    QTemporaryDir tmp;
    QString why;
    if (!tmp.isValid() || !writeSeries(tmp.path(), 1, 512, &why) || !writeSeries(tmp.path(), 2, 1024, &why)) {
        qWarning("burn-the-report --bench: cannot write the series: %s", qPrintable(why));
        return 1;
    }
    auto study = std::make_shared<Study>(loadStudy(tmp.path()));
    if (study->series.size() != 2) {
        qWarning("burn-the-report --bench: the synthetic series did not load");
        return 1;
    }
    SliceSource source;
    source.setStudy(study);
    QElapsedTimer decode;
    decode.start();
    for (int s = 0; s < 2; ++s)
        for (int i = 0; i < kSlices; ++i)
            if (!source.sliceNow(s, i, &why)) {
                qWarning("burn-the-report --bench: decode failed: %s", qPrintable(why));
                return 1;
            }
    const double decodeMs = double(decode.nsecsElapsed()) / 1e6;

    QQmlComponent component(&engine);
    component.setData(R"(
import QtQuick
import BurnTheReport.Viewer
Window {
    width: 1100; height: 1100; visible: true; color: "black"
    property alias viewport: v
    StudyViewport { id: v; anchors.fill: parent; animate: false; windowWidth: 80; windowLevel: 40 }
})", QUrl(QStringLiteral("qrc:/bench.qml")));
    std::unique_ptr<QObject> root(component.create());
    auto* window = qobject_cast<QQuickWindow*>(root.get());
    if (!window) {
        qWarning("burn-the-report --bench: %s", qPrintable(component.errorString()));
        return 1;
    }
    auto* viewport = root->property("viewport").value<StudyViewport*>();
    viewport->setSource(&source);

    QJsonArray results;
    int failures = 0;
    for (int s = 0; s < 2; ++s) {
        const Series& series = study->series.at(s);
        viewport->setSeries(series.number);
        viewport->setImage(1);
        // Let the first frames through: shader compile and the first upload are not scrolling.
        QEventLoop warm;
        QTimer::singleShot(500, &warm, &QEventLoop::quit);
        warm.exec();

        QList<double> intervals;
        QElapsedTimer total, last;
        int frame = 0;
        QEventLoop loop;
        auto* pane = qobject_cast<SlicePane*>(viewport->mainPane());
        const int uploads0 = pane ? pane->uploads() : 0;
        const auto conn = QObject::connect(window, &QQuickWindow::frameSwapped, window, [&] {
            if (frame == 0) {
                total.start();
                last.start();
            } else {
                intervals << double(last.nsecsElapsed()) / 1e6;
                last.restart();
            }
            if (++frame > o.frames) {
                loop.quit();
                return;
            }
            viewport->setImage(1 + frame % kSlices);
            window->update();
        });
        QTimer guard;
        guard.setSingleShot(true);
        QObject::connect(&guard, &QTimer::timeout, &loop, &QEventLoop::quit);
        guard.start(60000);
        window->update();
        loop.exec();
        QObject::disconnect(conn);
        const double seconds = double(total.nsecsElapsed()) / 1e9;
        const double fps = seconds > 0 ? intervals.size() / seconds : 0;
        const int slow = int(std::count_if(intervals.begin(), intervals.end(), [](double ms) { return ms > 25.0; }));
        const QString size = QStringLiteral("%1x%1").arg(s == 0 ? 512 : 1024);
        QJsonObject r{{QStringLiteral("size"), size},
                      {QStringLiteral("frames"), intervals.size()},
                      {QStringLiteral("fps"), std::round(fps * 10) / 10},
                      {QStringLiteral("p50Ms"), std::round(percentile(intervals, 0.50) * 100) / 100},
                      {QStringLiteral("p95Ms"), std::round(percentile(intervals, 0.95) * 100) / 100},
                      {QStringLiteral("p99Ms"), std::round(percentile(intervals, 0.99) * 100) / 100},
                      {QStringLiteral("framesOver25Ms"), slow},
                      {QStringLiteral("uploads"), pane ? pane->uploads() - uploads0 : 0},
                      {QStringLiteral("texture"), pane ? pane->textureFormat() : QString()}};
        results.append(r);
        std::printf("%-9s %6.1f fps   p50 %5.2f ms   p95 %5.2f ms   p99 %5.2f ms   >25 ms: %d   texture %s\n",
                    qPrintable(size), fps, percentile(intervals, 0.5), percentile(intervals, 0.95),
                    percentile(intervals, 0.99), slow, pane ? qPrintable(pane->textureFormat()) : "?");
        if (fps < 55) ++failures;
    }
    std::printf("decoded %d slices in %.0f ms; graphics API: %d\n", 2 * kSlices, decodeMs,
                int(window->rendererInterface()->graphicsApi()));
    std::fflush(stdout);
    if (!o.jsonOut.isEmpty()) {
        QFile f(o.jsonOut);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            f.write(QJsonDocument(QJsonObject{{QStringLiteral("series"), results},
                                              {QStringLiteral("decodeMs"), std::round(decodeMs)},
                                              {QStringLiteral("graphicsApi"), int(window->rendererInterface()->graphicsApi())}})
                        .toJson());
    }
    return failures ? 1 : 0;
}

}  // namespace btr
