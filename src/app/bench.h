// SPDX-License-Identifier: MIT
// --bench: the viewer scrolling one image per frame through synthetic 512x512 and 1024x1024 series,
// every slice already decoded, so the numbers are the drawing path's: upload, shader, present.
#pragma once

#include <QString>

class QQmlEngine;

namespace btr {

struct BenchOptions {
    int frames = 600;   // per series
    QString jsonOut;    // optional: results as JSON
};

int runBench(QQmlEngine& engine, const BenchOptions& options);

}  // namespace btr
