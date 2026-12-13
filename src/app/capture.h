// SPDX-License-Identifier: MIT
// --capture DIR --fps 60 --script FILE: the window, frame by frame, on a virtual clock, driven by a
// script of calls, clicks and keys. Every frame is the same on every run, so the video is cut from
// frames rather than a screen recording.
#pragma once

#include <QString>

class QQuickWindow;

namespace btr {

class AppController;

struct CaptureOptions {
    QString dir;
    QString script;  // JSON; see docs/VIDEO.md
    int fps = 60;
};

/// 0 on success. Writes DIR/frame-NNNNN.png and DIR/capture.json (what happened on which frame).
int runCapture(QQuickWindow* window, AppController* app, const CaptureOptions& options);

}  // namespace btr
