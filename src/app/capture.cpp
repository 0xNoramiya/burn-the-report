// SPDX-License-Identifier: MIT
#include "capture.h"

#include <QAnimationDriver>
#include <QVariantAnimation>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMetaMethod>
#include <QMouseEvent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QWheelEvent>
#include <cmath>
#include <limits>

#include "controller.h"

namespace btr {

namespace {

/// The animation clock: QML animations and Behaviors advance only when the capture moves it. It
/// never stops, so no wall-clock time leaks in between animations.
class VirtualClock : public QAnimationDriver {
public:
    void setTime(qint64 ms) { ms_ = ms; }
    qint64 elapsed() const override { return ms_; }
    void begin() { start(); }
    void stop() override {}

private:
    qint64 ms_ = 0;
};

void collect(QQuickItem* item, QList<QQuickItem*>& out) {
    out << item;
    for (QQuickItem* child : item->childItems()) collect(child, out);
}

bool shown(const QQuickItem* item) {
    for (const QQuickItem* p = item; p; p = p->parentItem())
        if (!p->isVisible() || p->opacity() <= 0) return false;
    return true;
}

/// The visible item named `name`, in the window or in its popups.
QQuickItem* findItem(QQuickWindow* window, const QString& name) {
    QList<QQuickItem*> items;
    collect(window->contentItem(), items);
    for (QQuickItem* item : items)
        if (item->objectName() == name && shown(item)) return item;
    return nullptr;
}

void settle(QObject* renderer) {
    for (int i = 0; i < 4; ++i) {
        QCoreApplication::sendPostedEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::processEvents(QEventLoop::AllEvents);
        if (renderer) QMetaObject::invokeMethod(renderer, "flush");
    }
}

void mouse(QQuickWindow* window, QEvent::Type type, QPointF pos, Qt::MouseButton button, Qt::MouseButtons buttons,
           Qt::KeyboardModifiers mods = Qt::NoModifier) {
    QMouseEvent e(type, pos, pos, window->mapToGlobal(pos), button, buttons, mods);
    QCoreApplication::sendEvent(window, &e);
}

void key(QQuickWindow* window, const QString& spec) {
    // One character, or a key name QKeySequence knows ("Down", "Shift+W", "Escape").
    int code = 0;
    Qt::KeyboardModifiers mods;
    QString text;
    if (spec.size() == 1) {
        const QChar c = spec.at(0);
        const char16_t u = c.unicode();
        code = u >= 'a' && u <= 'z' ? Qt::Key_A + (u - 'a') : u >= 'A' && u <= 'Z' ? Qt::Key_A + (u - 'A') : int(u);
        if (u == '?') mods = Qt::ShiftModifier;
        text = u >= 'A' && u <= 'Z' ? spec.toLower() : spec;  // "J" in a script means the J key, unshifted
    } else {
        const QKeyCombination combo = QKeySequence::fromString(spec)[0];
        code = int(combo.key());
        mods = combo.keyboardModifiers();
    }
    QKeyEvent press(QEvent::KeyPress, code, mods, text);
    QCoreApplication::sendEvent(window, &press);
    QKeyEvent release(QEvent::KeyRelease, code, mods, text);
    QCoreApplication::sendEvent(window, &release);
}

/// Calls the invokable `name` on `target` with JSON arguments, converted to its parameter types.
bool call(QObject* target, const QString& name, const QJsonArray& args, QString* why) {
    const QMetaObject* mo = target->metaObject();
    for (int i = 0; i < mo->methodCount(); ++i) {
        const QMetaMethod m = mo->method(i);
        if (QString::fromLatin1(m.name()) != name || m.parameterCount() != args.size()) continue;
        QList<QVariant> values;
        for (int p = 0; p < m.parameterCount(); ++p) {
            QVariant v = args.at(p).toVariant();
            if (!v.convert(m.parameterMetaType(p))) {
                *why = QStringLiteral("argument %1 of %2 has the wrong type").arg(p + 1).arg(name);
                return false;
            }
            values << v;
        }
        QGenericArgument a[4];
        for (int p = 0; p < values.size() && p < 4; ++p) a[p] = QGenericArgument(values[p].typeName(), values[p].constData());
        if (!m.invoke(target, Qt::DirectConnection, a[0], a[1], a[2], a[3])) {
            *why = QStringLiteral("%1 could not be called").arg(name);
            return false;
        }
        return true;
    }
    *why = QStringLiteral("no method %1 with %2 arguments").arg(name).arg(args.size());
    return false;
}

constexpr double kCharsPerSecond = 14;

struct Step {
    double at = 0;
    QJsonObject o;
};

}  // namespace

int runCapture(QQuickWindow* window, AppController* app, const CaptureOptions& opt) {
    QFile f(opt.script);
    if (!f.open(QIODevice::ReadOnly)) {
        qWarning("burn-the-report: cannot read the script %s", qPrintable(opt.script));
        return 2;
    }
    QJsonParseError perr;
    const QJsonObject script = QJsonDocument::fromJson(f.readAll(), &perr).object();
    if (perr.error != QJsonParseError::NoError) {
        qWarning("burn-the-report: %s: %s", qPrintable(opt.script), qPrintable(perr.errorString()));
        return 2;
    }
    QList<Step> steps;
    for (const QJsonValue& v : script.value(QStringLiteral("steps")).toArray())
        steps << Step{v.toObject().value(QStringLiteral("at")).toDouble(), v.toObject()};
    std::stable_sort(steps.begin(), steps.end(), [](const Step& a, const Step& b) { return a.at < b.at; });
    const double endMs = script.value(QStringLiteral("durationMs")).toDouble(steps.isEmpty() ? 0 : steps.last().at);
    if (endMs <= 0 || endMs > 10 * 60 * 1000) {
        qWarning("burn-the-report: the script needs a durationMs between 0 and ten minutes");
        return 2;
    }
    if (script.contains(QStringLiteral("width")))
        window->resize(script.value(QStringLiteral("width")).toInt(), script.value(QStringLiteral("height")).toInt());

    QDir dir(opt.dir);
    if (!dir.mkpath(QStringLiteral("."))) {
        qWarning("burn-the-report: cannot create %s", qPrintable(opt.dir));
        return 1;
    }
    for (const QString& stale : dir.entryList({QStringLiteral("frame-*.png")}, QDir::Files)) dir.remove(stale);

    QObject* renderer = window->findChild<QObject*>(QStringLiteral("renderer"));
    window->requestActivate();  // window shortcuts need the active window
    auto* clock = new VirtualClock;
    clock->install();
    clock->begin();
    // Qt's animation timer stops counting while no animation runs; the first one to start after such
    // a pause took the whole pause as its first step and jumped to its end (the export toast at the
    // end of the demo never showed). An endless animation that animates nothing keeps it counting.
    auto* keepAlive = new QVariantAnimation(clock);
    keepAlive->setStartValue(0);
    keepAlive->setEndValue(1);
    keepAlive->setDuration(1000);
    keepAlive->setLoopCount(-1);
    keepAlive->start();
    app->setVirtualClock(true);

    QJsonArray log, asked, notices;
    QObject::connect(app, &AppController::questionAsked, app, [&](const QString& q) { asked.append(q); });
    QObject::connect(app, &AppController::noticeChanged, app, [&] {
        if (!app->notice().isEmpty()) notices.append(app->notice());
    });
    int next = 0;
    // Typing in progress: the text and when it started, in script time.
    QString typing;
    qsizetype typed = 0;
    double typeStart = 0;
    // A drag in progress (window/level demos): from, to, over ms.
    struct Drag {
        QPointF from, to;
        double start = 0, duration = 0;
        Qt::MouseButton button = Qt::LeftButton;
        Qt::KeyboardModifiers mods;
        bool active = false;
    } drag;

    // Moves the clock and the replay to `ms`, then lets the window catch up.
    auto moveTo = [&](double ms) {
        clock->setTime(std::llround(ms));
        clock->advance();
        app->advanceReplay(std::llround(ms));
        settle(renderer);
    };
    // One scripted step at its own time. False: it could not run (`why` says why).
    auto runStep = [&](const QJsonObject& o, double at, QJsonObject& entry, QString& why) -> bool {
        bool ok = true;
        if (o.contains(QStringLiteral("call"))) {
            ok = call(app, o.value(QStringLiteral("call")).toString(), o.value(QStringLiteral("args")).toArray(), &why);
            entry.insert(QStringLiteral("call"), o.value(QStringLiteral("call")));
        } else if (o.contains(QStringLiteral("click"))) {
            const QString name = o.value(QStringLiteral("click")).toString();
            entry.insert(QStringLiteral("click"), name);
            if (QQuickItem* item = findItem(window, name)) {
                const QPointF pos = item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
                mouse(window, QEvent::MouseMove, pos, Qt::NoButton, Qt::NoButton);
                mouse(window, QEvent::MouseButtonPress, pos, Qt::LeftButton, Qt::LeftButton);
                mouse(window, QEvent::MouseButtonRelease, pos, Qt::LeftButton, Qt::NoButton);
            } else {
                ok = false;
                why = QStringLiteral("nothing visible is named %1").arg(name);
            }
        } else if (o.contains(QStringLiteral("hover"))) {
            const QString name = o.value(QStringLiteral("hover")).toString();
            entry.insert(QStringLiteral("hover"), name);
            if (QQuickItem* item = findItem(window, name))
                mouse(window, QEvent::MouseMove, item->mapToScene(QPointF(item->width() / 2, item->height() / 2)),
                      Qt::NoButton, Qt::NoButton);
            else {
                ok = false;
                why = QStringLiteral("nothing visible is named %1").arg(name);
            }
        } else if (o.contains(QStringLiteral("key"))) {
            key(window, o.value(QStringLiteral("key")).toString());
            entry.insert(QStringLiteral("key"), o.value(QStringLiteral("key")));
        } else if (o.contains(QStringLiteral("type"))) {
            typing = o.value(QStringLiteral("type")).toString();
            typed = 0;
            typeStart = at;
            entry.insert(QStringLiteral("type"), typing);
        } else if (o.contains(QStringLiteral("drag"))) {
            // {"drag": "studyViewport", "dx": 0.2, "dy": -0.1, "durationMs": 800, "button": "left"}
            const QString name = o.value(QStringLiteral("drag")).toString();
            entry.insert(QStringLiteral("drag"), name);
            if (QQuickItem* item = findItem(window, name)) {
                const QPointF c = item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
                drag.from = c;
                drag.to = c + QPointF(o.value(QStringLiteral("dx")).toDouble() * item->width(),
                                      o.value(QStringLiteral("dy")).toDouble() * item->height());
                drag.start = at;
                drag.duration = o.value(QStringLiteral("durationMs")).toDouble(600);
                drag.button = o.value(QStringLiteral("button")).toString() == QLatin1String("middle") ? Qt::MiddleButton
                                                                                                     : Qt::LeftButton;
                drag.mods = o.value(QStringLiteral("shift")).toBool() ? Qt::ShiftModifier : Qt::NoModifier;
                drag.active = true;
                mouse(window, QEvent::MouseButtonPress, drag.from, drag.button, drag.button, drag.mods);
            } else {
                ok = false;
                why = QStringLiteral("nothing visible is named %1").arg(name);
            }
        } else if (o.contains(QStringLiteral("wheel"))) {
            const QString name = o.value(QStringLiteral("wheel")).toString();
            if (QQuickItem* item = findItem(window, name)) {
                const QPointF pos = item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
                const int notches = o.value(QStringLiteral("steps")).toInt(1);
                QWheelEvent w(pos, window->mapToGlobal(pos), QPoint(), QPoint(0, -120 * notches), Qt::NoButton,
                              Qt::NoModifier, Qt::NoScrollPhase, false);
                QCoreApplication::sendEvent(window, &w);
            }
            entry.insert(QStringLiteral("wheel"), name);
        }
        return ok;
    };

    const int frames = int(std::ceil(endMs * opt.fps / 1000.0));
    constexpr double never = std::numeric_limits<double>::infinity();
    for (int frame = 0; frame <= frames; ++frame) {
        const double ms = frame * 1000.0 / opt.fps;
        // Everything due by this frame, in script order: steps, and typed characters at 1/kCharsPerSecond
        // apart from their "type" step. A character due at the same time as a step goes first.
        for (;;) {
            const double stepAt = next < steps.size() ? steps[next].at : never;
            const double charAt = typed < typing.size() ? typeStart + typed * 1000.0 / kCharsPerSecond : never;
            const double at = std::min(stepAt, charAt);
            if (at > ms) break;
            moveTo(at);
            if (charAt <= stepAt) {
                const QString c(typing.at(typed));
                QKeyEvent press(QEvent::KeyPress, 0, Qt::NoModifier, c);
                QCoreApplication::sendEvent(window, &press);
                QKeyEvent release(QEvent::KeyRelease, 0, Qt::NoModifier, c);
                QCoreApplication::sendEvent(window, &release);
                ++typed;
                settle(renderer);
                continue;
            }
            const QJsonObject& o = steps[next].o;
            QJsonObject entry{{QStringLiteral("frame"), frame}, {QStringLiteral("ms"), at}};
            QString why;
            const bool ok = runStep(o, at, entry, why);
            if (!ok) {
                qWarning("burn-the-report: step at %.0f ms: %s", at, qPrintable(why));
                if (!o.value(QStringLiteral("optional")).toBool()) return 3;
            }
            entry.insert(QStringLiteral("ok"), ok);
            log.append(entry);
            settle(renderer);
            ++next;
        }
        moveTo(ms);
        if (drag.active) {
            const double t = std::clamp((ms - drag.start) / drag.duration, 0.0, 1.0);
            const double e = 1 - std::pow(1 - t, 3);
            const QPointF p = drag.from + (drag.to - drag.from) * e;
            mouse(window, QEvent::MouseMove, p, Qt::NoButton, drag.button, drag.mods);
            if (t >= 1) {
                mouse(window, QEvent::MouseButtonRelease, p, drag.button, Qt::NoButton, drag.mods);
                drag.active = false;
            }
            settle(renderer);
        }

        // Rendering polishes the scene (layouts, positions) as on screen, so it runs with or without frames.
        const QImage image = window->grabWindow();
        if (!opt.writeFrames) continue;
        const QString path = dir.filePath(QStringLiteral("frame-%1.png").arg(frame, 5, 10, QLatin1Char('0')));
        if (image.isNull() || !image.save(path)) {
            qWarning("burn-the-report: cannot write %s", qPrintable(path));
            return 1;
        }
    }

    QJsonObject summary{{QStringLiteral("fps"), opt.fps},
                        {QStringLiteral("frames"), frames + 1},
                        {QStringLiteral("events"), log},
                        {QStringLiteral("asked"), asked},
                        {QStringLiteral("demoQuestions"), QJsonArray::fromStringList(app->demoQuestions())},
                        {QStringLiteral("notices"), notices},
                        {QStringLiteral("guard"), app->guardText()},
                        {QStringLiteral("verified"), app->verified()},
                        {QStringLiteral("failed"), app->failed()},
                        {QStringLiteral("unmapped"), app->unmapped()}};
    QFile out(dir.filePath(QStringLiteral("capture.json")));
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) return 1;
    out.write(QJsonDocument(summary).toJson());
    qInfo("burn-the-report: %d frames at %d fps in %s; %s", frames + 1, opt.fps, qPrintable(opt.dir),
          qPrintable(app->guardText()));
    return 0;
}

}  // namespace btr
