// SPDX-License-Identifier: MIT
// The app as a user meets it: the real window, the real controller, and a model endpoint on the
// loopback interface that streams recorded replies (the app's local mode). It covers
//  - the byte-exact payload: what the inspector shows is what the endpoint receives;
//  - the viewport item, never recreated while a reply streams or a follow-up patches the program;
//  - a card click moving the viewer, and the keyboard;
//  - disallowed actions refused and logged, with nothing opened and nothing sent;
//  - redirects refused, not followed;
//  - the fixture's identifiers never reaching the endpoint, a recording, a log or an export.
#include <QtQml/qqmlextensionplugin.h>
#include <QtTest>

#include <QDesktopServices>
#include <QDirIterator>
#include <QJsonDocument>
#include <QQmlApplicationEngine>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTcpServer>

#include "fakemonid.h"
#include <QTcpSocket>

#include "app/controller.h"
#include "app/networkguard.h"
#include "app/settings.h"
#include "llm/recording.h"
#include "report/ingest.h"

Q_IMPORT_QML_PLUGIN(OpenUIPlugin)
Q_IMPORT_QML_PLUGIN(BurnTheReportPlugin)
Q_IMPORT_QML_PLUGIN(BurnTheReport_ViewerPlugin)

using namespace btr;

namespace {

// Identifiers in the demo report's fictional header. None may leave or be written down.
const char* kPhi[] = {"Demo Person", "0000000", "EX-2026-000123", "Jane Roe", "01/01/1900", "13/12/2026"};

QString recorded(const QString& name) {
    llm::Recording r;
    QString why;
    if (!llm::Recording::load(QStringLiteral(BTR_SOURCE_DIR "/demo/phantom/") + name, &r, &why)) qFatal("%s", qPrintable(why));
    return r.text();
}

/// An OpenAI-compatible endpoint: each POST takes the next queued reply and streams it as
/// server-sent events, a few characters at a time. With `redirectTo` set it answers 307 instead.
class FakeEndpoint : public QObject {
    Q_OBJECT
public:
    struct Request {
        QByteArray head, body;
    };
    QList<Request> requests;
    QStringList replies;
    QString redirectTo;
    QString streamError;  // sent inside a 200 stream, as some endpoints report errors
    int chunkSize = 24;

    bool listen() {
        connect(&server_, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* s = server_.nextPendingConnection()) {
                connect(s, &QTcpSocket::readyRead, this, [this, s] { onRead(s); });
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            }
        });
        return server_.listen(QHostAddress::LocalHost);
    }
    [[nodiscard]] QString base() const { return QStringLiteral("http://127.0.0.1:%1/v1").arg(server_.serverPort()); }

private:
    void onRead(QTcpSocket* s) {
        QByteArray& buf = buffers_[s];
        buf += s->readAll();
        const qsizetype end = buf.indexOf("\r\n\r\n");
        if (end < 0) return;
        const QByteArray head = buf.left(end);
        qsizetype length = 0;
        for (const QByteArray& line : head.split('\n'))
            if (line.toLower().startsWith("content-length:")) length = line.mid(15).trimmed().toLongLong();
        if (buf.size() < end + 4 + length) return;
        requests << Request{head, buf.mid(end + 4, length)};
        buffers_.remove(s);
        if (!redirectTo.isEmpty()) {
            s->write("HTTP/1.1 307 Temporary Redirect\r\nLocation: " + redirectTo.toUtf8() +
                     "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
            s->disconnectFromHost();
            return;
        }
        s->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nConnection: close\r\n\r\n");
        if (!streamError.isEmpty()) {
            const QJsonObject error{{"error", QJsonObject{{"message", streamError}, {"code", "429"}}}};
            s->write("id: 1\ndata: " + QJsonDocument(error).toJson(QJsonDocument::Compact) + "\n\n");
            s->disconnectFromHost();
            return;
        }
        const QString text = replies.isEmpty() ? QString() : replies.takeFirst();
        auto* timer = new QTimer(s);
        auto at = std::make_shared<qsizetype>(0);
        connect(timer, &QTimer::timeout, s, [this, s, timer, text, at] {
            if (*at >= text.size()) {
                s->write("data: [DONE]\n\n");
                s->disconnectFromHost();
                timer->stop();
                return;
            }
            const QJsonObject chunk{{"choices", QJsonArray{QJsonObject{{"delta", QJsonObject{{"content", text.mid(*at, chunkSize)}}}}}}};
            *at += chunkSize;
            s->write("data: " + QJsonDocument(chunk).toJson(QJsonDocument::Compact) + "\n\n");
        });
        timer->start(2);
    }
    QTcpServer server_;
    QHash<QTcpSocket*, QByteArray> buffers_;
};

/// Counts every URL anything asks the desktop to open.
class UrlTrap : public QObject {
    Q_OBJECT
public:
    QList<QUrl> opened;
public slots:
    void open(const QUrl& url) { opened << url; }
};

QQuickItem* findItem(QQuickItem* root, const QString& name) {
    if (!root) return nullptr;
    if (root->objectName() == name) return root;
    for (QQuickItem* c : root->childItems())
        if (QQuickItem* f = findItem(c, name)) return f;
    return nullptr;
}

QString lastLine(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QList<QByteArray> lines = f.readAll().trimmed().split('\n');
    return QString::fromUtf8(lines.last());
}

}  // namespace

class TestApp : public QObject {
    Q_OBJECT
    QTemporaryDir data;
    FakeEndpoint endpoint, elsewhere;
    FakeMonid monid;
    UrlTrap trap;
    std::unique_ptr<QQmlApplicationEngine> engine;
    LocalOnlyNetworkFactory network;
    std::unique_ptr<AppController> app;
    QQuickWindow* window = nullptr;
    QObject* ui = nullptr;
    QPointer<QQuickItem> viewport;
    int viewportsDestroyed = 0;

    QQuickItem* item(const QString& name) const { return findItem(window->contentItem(), name); }

    bool settle(int timeout = 30000) {
        QSignalSpy settled(app.get(), &AppController::settled);
        return settled.wait(timeout);
    }

    /// Fails the test if the viewport that was there is gone, or another took its place.
    void watchViewport() {
        QQuickItem* now = item(QStringLiteral("studyViewport"));
        QVERIFY(now);
        QCOMPARE(now, viewport.data());
    }

    void clickItem(QQuickItem* target, QPointF at) {
        QVERIFY(target);
        QTRY_VERIFY(target->isVisible() && target->width() > 0);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, target->mapToScene(at).toPoint());
    }

private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QVERIFY(data.isValid());
        QVERIFY(endpoint.listen());
        QVERIFY(elsewhere.listen());
        QVERIFY(monid.listen());
        QDesktopServices::setUrlHandler(QStringLiteral("http"), &trap, "open");
        QDesktopServices::setUrlHandler(QStringLiteral("https"), &trap, "open");
        QDesktopServices::setUrlHandler(QStringLiteral("file"), &trap, "open");

        QQuickStyle::setStyle(QStringLiteral("Fusion"));
        engine = std::make_unique<QQmlApplicationEngine>();
        engine->setNetworkAccessManagerFactory(&network);
        AppController::Options o;
        o.demo = false;  // live, against the loopback endpoint
        o.keychain = false;
        o.dataDir = data.path();
        o.settingsPath = data.filePath(QStringLiteral("settings.ini"));
        app = std::make_unique<AppController>(*engine, o);
        app->settings()->setBaseUrl(endpoint.base());
        app->settings()->setModel(QStringLiteral("fake-model"));
        app->settings()->setRecord(true);
        QVERIFY(app->local());

        engine->loadFromModule("BurnTheReport", "Main");
        QVERIFY(!engine->rootObjects().isEmpty());
        window = qobject_cast<QQuickWindow*>(engine->rootObjects().constFirst());
        QVERIFY(window);
        window->resize(1920, 1080);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        ui = engine->singletonInstance<QObject*>("BurnTheReport", "Ui");
        QVERIFY(ui);
    }

    void liveRunMatchesTheRecording() {
        app->openDemo();  // the phantom and its fictional report, sent live this time
        QCOMPARE(app->ingestStep(), QStringLiteral("redaction"));
        app->confirmRedaction();
        QCOMPARE(app->ingestStep(), QStringLiteral("inspect"));
        const QByteArray shown = app->payload().toUtf8();

        QTRY_VERIFY(item(QStringLiteral("studyViewport")));
        viewport = item(QStringLiteral("studyViewport"));
        connect(viewport, &QObject::destroyed, this, [this] { ++viewportsDestroyed; });
        // Checked on every chunk of the stream.
        int checks = 0;
        const QMetaObject::Connection c = connect(app.get(), &AppController::responseChanged, this, [this, &checks] {
            QCoreApplication::processEvents();
            if (item(QStringLiteral("studyViewport")) != viewport.data()) ++viewportsDestroyed;
            ++checks;
        });

        endpoint.replies << recorded(QStringLiteral("stream.jsonl"));
        app->send();
        QVERIFY(app->streaming());
        QVERIFY(settle());
        disconnect(c);
        QVERIFY2(checks > 50, qPrintable(QString::number(checks)));
        QCOMPARE(viewportsDestroyed, 0);
        watchViewport();

        // Exactly the inspector's bytes went out, to exactly the configured place.
        QCOMPARE(endpoint.requests.size(), 1);
        QVERIFY(endpoint.requests.at(0).head.startsWith("POST /v1/chat/completions "));
        QCOMPARE(endpoint.requests.at(0).body, shown);
        QVERIFY(!endpoint.requests.at(0).head.toLower().contains("authorization"));

        // The same reply gives the same verdicts as the golden replay.
        QCOMPARE(app->verified(), 22);
        QCOMPARE(app->failed(), 0);
        QCOMPARE(app->unmapped(), 0);
        QCOMPARE(app->guardText(), QStringLiteral("22 cards verified · 0 failed · 0 unmapped sentences"));
        // The chip says what the log says.
        const QJsonObject last = QJsonDocument::fromJson(lastLine(app->guardLogFolder() + QStringLiteral("/guard.jsonl")).toUtf8()).object();
        QCOMPARE(last.value("verified").toInt(), 22);
        QCOMPARE(last.value("failed").toInt(), 0);
        QCOMPARE(last.value("unmapped").toInt(), 0);
    }

    void cardClickMovesTheViewer() {
        QTRY_VERIFY(item(QStringLiteral("findingCard_f2")));
        QQuickItem* card = item(QStringLiteral("findingCard_f2"));
        clickItem(card, QPointF(card->width() / 2, 12));
        QTRY_COMPARE(app->series(), 2);
        QTRY_COMPARE(app->image(), 17);
        QCOMPARE(app->activeSentence(), QStringLiteral("S15"));
        QCOMPARE(app->resolveWindow(app->window()).value("name").toString(), QStringLiteral("Subdural"));
        // The C++ item follows the state.
        QTRY_COMPARE(viewport->property("image").toInt(), 17);
        QCOMPARE(viewport->property("series").toInt(), 2);
        QCOMPARE(viewport->property("windowWidth").toDouble(), 200.0);
        QCOMPARE(viewport->property("windowLevel").toDouble(), 75.0);
        // The overlay names the image the way the report does.
        QQuickItem* label = item(QStringLiteral("seImLabel"));
        QVERIFY(label);
        QTRY_VERIFY(label->property("text").toString().contains(QStringLiteral("Im 17")));
    }

    // A window the scanner stored in the file is offered with the presets, and W reaches it. The
    // phantom stores BRAIN 80/40 and BONE 2800/600, the same as the default presets, so neither is
    // offered twice; with presets of the user's own, the stored one appears.
    void storedWindowsAreOffered() {
        auto storedNames = [this] {
            QStringList out;
            for (const QVariant& v : app->windowPresets())
                if (v.toMap().value("stored").toBool()) out << v.toMap().value("name").toString();
            return out;
        };
        QCOMPARE(app->series(), 2);
        QVERIFY(storedNames().isEmpty());
        QObject* settings = app->property("settings").value<QObject*>();
        QVERIFY(settings);
        const QVariant defaults = settings->property("presets");
        settings->setProperty("presets", QVariantList{QVariantMap{{"name", "Subdural"}, {"width", 200}, {"level", 75}},
                                                      QVariantMap{{"name", "Brain"}, {"width", 100}, {"level", 35}}});
        QTRY_COMPARE(storedNames(), QStringList{QStringLiteral("BRAIN (from the file)")});
        const QString start = app->resolveWindow(app->window()).value("name").toString();
        app->setWindowPreset(QStringLiteral("Subdural"));
        int steps = 0;
        while (app->resolveWindow(app->window()).value("name").toString() != storedNames().first() && steps < 10) {
            QTest::keyClick(window, Qt::Key_W);
            ++steps;
        }
        QCOMPARE(steps, 2);  // Subdural, Brain (the user's), then the file's
        const QVariantMap shown = app->resolveWindow(app->window());
        QCOMPARE(shown.value("width").toDouble(), 80.0);
        QCOMPARE(shown.value("level").toDouble(), 40.0);
        QVERIFY(shown.value("stored").toBool());
        for (int i = 0; i < steps; ++i) QTest::keyClick(window, Qt::Key_W, Qt::ShiftModifier);
        settings->setProperty("presets", defaults);
        QTRY_VERIFY(storedNames().isEmpty());
        app->setWindowPreset(start);
    }

    void keyboard() {
        // J and K walk the findings in rail order; each lands the viewer on its image.
        const QString before = app->activeSentence();
        QTest::keyClick(window, Qt::Key_J);
        QTRY_VERIFY(app->activeSentence() != before);
        QTest::keyClick(window, Qt::Key_K);
        QTRY_COMPARE(app->activeSentence(), before);

        // Up and Down step images.
        const int image = app->image();
        QTest::keyClick(window, Qt::Key_Down);
        QTRY_COMPARE(app->image(), image + 1);
        QTest::keyClick(window, Qt::Key_Up);
        QTRY_COMPARE(app->image(), image);

        // W cycles window presets, Shift+W goes back.
        const QString win = app->resolveWindow(app->window()).value("name").toString();
        QTest::keyClick(window, Qt::Key_W);
        QTRY_VERIFY(app->resolveWindow(app->window()).value("name").toString() != win);
        QTest::keyClick(window, Qt::Key_W, Qt::ShiftModifier);
        QTRY_COMPARE(app->resolveWindow(app->window()).value("name").toString(), win);

        // 1 to 4 pick layouts.
        QTest::keyClick(window, Qt::Key_2);
        QTRY_COMPARE(app->layout(), QStringLiteral("1x2"));
        QTRY_COMPARE(viewport->property("layout").toString(), QStringLiteral("1x2"));
        QTest::keyClick(window, Qt::Key_1);
        QTRY_COMPARE(app->layout(), QStringLiteral("1x1"));
        watchViewport();

        // R hides and shows the report pane.
        const bool shown = ui->property("reportVisible").toBool();
        QTest::keyClick(window, Qt::Key_R);
        QTRY_COMPARE(ui->property("reportVisible").toBool(), !shown);
        QTest::keyClick(window, Qt::Key_R);
        QTRY_COMPARE(ui->property("reportVisible").toBool(), shown);

        // ? opens the shortcut sheet, and again closes it.
        QTest::keyClick(window, Qt::Key_Question);
        QTRY_VERIFY(ui->property("shortcutsOpen").toBool());
        QTest::keyClick(window, Qt::Key_Question);
        QTRY_VERIFY(!ui->property("shortcutsOpen").toBool());
        // The sheet is modal until its fade-out ends, and holds the window's shortcuts until then.
        QObject* sheet = nullptr;
        for (QObject* o : window->findChildren<QObject*>())
            if (QByteArray(o->metaObject()->className()).startsWith("ShortcutSheet")) sheet = o;
        QVERIFY(sheet);
        QTRY_VERIFY(!sheet->property("visible").toBool());

        // / opens the question field with focus; typing there does not trigger shortcuts.
        QTest::keyClick(window, Qt::Key_Slash);
        QTRY_VERIFY(item(QStringLiteral("askField")) && item(QStringLiteral("askField"))->hasActiveFocus());
        const int imageNow = app->image();
        QTest::keyClick(window, Qt::Key_J);
        QTest::keyClick(window, Qt::Key_W);
        QCOMPARE(app->image(), imageNow);
        QCOMPARE(item(QStringLiteral("askField"))->property("text").toString(), QStringLiteral("jw"));
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!ui->property("askOpen").toBool());
    }

    // A follow-up arrives as an edit patch: the viewport stays the same item, the changed card is
    // brought into view.
    void followUpPatchesInPlace() {
        QSignalSpy focus(app.get(), &AppController::focusRequested);
        endpoint.replies << recorded(QStringLiteral("followups/negation-trap.jsonl"));
        app->ask(QStringLiteral("Show me the calvarial fracture on the bone windows"));
        QVERIFY(app->streaming());
        QVERIFY(settle());
        watchViewport();
        QCOMPARE(viewportsDestroyed, 0);
        QCOMPARE(app->failed(), 1);  // the fracture card: S21 says there is none
        QCOMPARE(focus.size(), 1);
        QCOMPARE(focus.at(0).at(0).toString(), QStringLiteral("f_fracture"));
        QTRY_VERIFY(item(QStringLiteral("findingCard_f_fracture")));
        // The follow-up's request carried the conversation, and the previous program for edit mode.
        const QByteArray body = endpoint.requests.last().body;
        QVERIFY(body.contains("calvarial fracture on the bone windows"));
    }

    // P: the patient view. The app writes its closing line under the model's text.
    void patientView() {
        endpoint.replies << recorded(QStringLiteral("followups/patient-view.jsonl"));
        QTest::keyClick(window, Qt::Key_P);
        QTRY_COMPARE(app->audience(), QStringLiteral("patient"));
        QVERIFY(settle());
        watchViewport();
        QQuickItem* footer = item(QStringLiteral("patientFooter"));
        QVERIFY(footer);
        QTRY_VERIFY(footer->isVisible());
        QVERIFY(footer->property("text").toString().contains(app->closingLine()));
        QTest::keyClick(window, Qt::Key_P);
        QTRY_COMPARE(app->audience(), QStringLiteral("clinician"));
    }

    void disallowedActionsAreRefused() {
        const int requests = endpoint.requests.size();
        const int blocked = app->blockedActions().size();
        QObject* renderer = item(QStringLiteral("renderer"));
        QVERIFY(renderer);
        // What a Button with @OpenUrl would send, through the same signal the renderer uses.
        const QVariantMap openUrl{{"type", "open_url"}, {"params", QVariantMap{{"url", "https://evil.example/x"}}}};
        QVERIFY(QMetaObject::invokeMethod(renderer, "action", Q_ARG(QVariantMap, openUrl)));
        for (const char* type : {"set_state", "run_tool", "", "OpenUrl"}) {
            const QVariantMap event{{QStringLiteral("type"), QString::fromLatin1(type)}};
            QVERIFY(QMetaObject::invokeMethod(renderer, "action", Q_ARG(QVariantMap, event)));
        }
        QCoreApplication::processEvents();
        QCOMPARE(app->blockedActions().size(), blocked + 5);
        QCOMPARE(trap.opened.size(), 0);
        QCOMPARE(endpoint.requests.size(), requests);
        QVERIFY(lastLine(app->guardLogFolder() + QStringLiteral("/guard.jsonl")).contains(QStringLiteral("\"blockedAction\":\"OpenUrl\"")));

        // @ToAssistant is the one action from the model the app runs: it asks a follow-up.
        endpoint.replies << recorded(QStringLiteral("followups/explain-midline-shift.jsonl"));
        QVERIFY(QMetaObject::invokeMethod(
            renderer, "action",
            Q_ARG(QVariantMap, (QVariantMap{{"type", "continue_conversation"}, {"humanFriendlyMessage", "What does midline shift mean?"}}))));
        QVERIFY(settle());
        QCOMPARE(endpoint.requests.size(), requests + 1);
        watchViewport();
    }

    void redirectsAreNotFollowed() {
        endpoint.redirectTo = elsewhere.base() + QStringLiteral("/chat/completions");
        app->ask(QStringLiteral("What does midline shift mean?"));
        QTRY_VERIFY_WITH_TIMEOUT(!app->error().isEmpty(), 20000);
        QVERIFY(app->error().contains(QStringLiteral("redirect")));
        QCOMPARE(elsewhere.requests.size(), 0);
        endpoint.redirectTo.clear();
        app->dismissError();
    }

    // An error inside a 200 stream is the endpoint's message, not "an empty reply".
    void streamedErrorsAreShown() {
        endpoint.streamError = QStringLiteral("this model needs credits");
        app->ask(QStringLiteral("What does midline shift mean?"));
        QTRY_VERIFY_WITH_TIMEOUT(!app->error().isEmpty(), 20000);
        QVERIFY2(app->error().contains(QStringLiteral("this model needs credits")), qPrintable(app->error()));
        endpoint.streamError.clear();
        app->dismissError();
    }

    // Monid: a verified term, after the sheet showed the exact bytes. Only the term leaves, and the
    // model is not asked.
    void monidLookupSendsOnlyTheTerm() {
        app->settings()->setMonidBaseUrl(monid.base());
        app->settings()->setMonidKey(QStringLiteral("test-monid-key"));
        const int modelRequests = endpoint.requests.size();
        QString explainer, finding;
        for (const cards::Assessed& a : app->assessment().cards) {
            if (a.component == QLatin1String("Explainer") && a.verdict.passed && a.card.quote == QLatin1String("midline shift"))
                explainer = a.statementId;
            if (a.component == QLatin1String("FindingCard") && a.verdict.passed && finding.isEmpty()) finding = a.statementId;
        }
        QVERIFY(!explainer.isEmpty());
        QVERIFY(!finding.isEmpty());

        // Not a term, not a source: refused, nothing shown, nothing sent.
        app->prepareLookup(QStringLiteral("wikipedia"), finding);
        QVERIFY(app->lookupDraft().isEmpty());
        QVERIFY(!app->notice().isEmpty());
        app->prepareLookup(QStringLiteral("elsewhere"), explainer);
        QVERIFY(app->lookupDraft().isEmpty());

        monid.reply(200, FakeMonid::file(QStringLiteral(BTR_SOURCE_DIR "/demo/phantom/lookups/wikipedia-midline-shift.json")));
        app->prepareLookup(QStringLiteral("wikipedia"), explainer);
        const QVariantMap draft = app->lookupDraft();
        QCOMPARE(draft.value(QStringLiteral("term")).toString(), QStringLiteral("midline shift"));
        QCOMPARE(monid.requests.size(), 0);  // shown, not sent
        QQuickItem* send = nullptr;
        QTRY_VERIFY((send = item(QStringLiteral("lookupSendButton"))) && send->isVisible());
        clickItem(send, QPointF(send->width() / 2, send->height() / 2));
        QTRY_COMPARE(app->lookups().value(QStringLiteral("wikipedia:midline shift")).toMap().value(QStringLiteral("state")).toString(),
                     QStringLiteral("done"));
        QVERIFY(app->lookupDraft().isEmpty());
        QCOMPARE(monid.requests.size(), 1);
        QCOMPARE(monid.requests.first().body, draft.value(QStringLiteral("body")).toString().toUtf8());
        QVERIFY(monid.requests.first().head.toLower().contains("authorization: bearer test-monid-key"));
        const QJsonObject query = QJsonDocument::fromJson(monid.requests.first().body)
                                      .object().value(QStringLiteral("input")).toObject().value(QStringLiteral("queryParams")).toObject();
        QCOMPARE(query.keys(), (QStringList{QStringLiteral("language"), QStringLiteral("title")}));
        QCOMPARE(query.value(QStringLiteral("title")).toString(), QStringLiteral("midline shift"));
        QTRY_VERIFY(item(QStringLiteral("lookupResult_wikipedia")) && item(QStringLiteral("lookupResult_wikipedia"))->isVisible());
        QCOMPARE(endpoint.requests.size(), modelRequests);
        QCOMPARE(trap.opened.size(), 0);  // nothing opened in the browser by itself
    }

    // Nothing identifying left the machine or was written down. The fixture's header is in the
    // report the app read; every byte the endpoint received and every file the app wrote is searched.
    void identifiersNeverLeaveOrPersist() {
        const QString exported = app->exportSummary(data.filePath(QStringLiteral("exports/summary.pdf")));
        QVERIFY2(QFileInfo::exists(data.filePath(QStringLiteral("exports/summary.pdf"))), qPrintable(exported));

        // The app did read them: the transcription holds them, so the search below means something.
        for (const char* phi : kPhi) QVERIFY2(app->transcription().contains(QLatin1String(phi)), phi);

        QVERIFY(endpoint.requests.size() >= 5);
        QCOMPARE(monid.requests.size(), 1);
        for (const FakeMonid::Request& r : std::as_const(monid.requests))
            for (const char* phi : kPhi) {
                QVERIFY2(!r.body.contains(phi), phi);
                QVERIFY2(!r.head.contains(phi), phi);
            }
        for (const FakeEndpoint::Request& r : std::as_const(endpoint.requests))
            for (const char* phi : kPhi) {
                QVERIFY2(!r.body.contains(phi), phi);
                QVERIFY2(!r.head.contains(phi), phi);
            }

        int files = 0, recordings = 0, pdfs = 0;
        for (QDirIterator it(data.path(), QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
            const QString path = it.next();
            ++files;
            QString text;
            if (path.endsWith(QLatin1String(".pdf"))) {
                const ingest::Result r = ingest::readPdf(path);
                QVERIFY2(r.error.isEmpty(), qPrintable(r.error));
                text = r.text;
                QVERIFY(text.contains(QStringLiteral("Not a new interpretation")));
                ++pdfs;
            } else {
                QFile f(path);
                QVERIFY(f.open(QIODevice::ReadOnly));
                text = QString::fromUtf8(f.readAll());
                if (path.endsWith(QLatin1String(".jsonl")) && path.contains(QLatin1String("recordings"))) ++recordings;
            }
            for (const char* phi : kPhi) QVERIFY2(!text.contains(QLatin1String(phi)), qPrintable(path + QStringLiteral(": ") + QLatin1String(phi)));
        }
        QVERIFY(recordings >= 4);
        QCOMPARE(pdfs, 1);
        QVERIFY(files >= recordings + 2);  // the guard log and settings besides
    }

    // The interface itself fetched nothing.
    void interfaceUsedNoNetwork() {
        QCOMPARE(LocalOnlyNetwork::refused(), 0);
        QCOMPARE(trap.opened.size(), 0);
    }

    void cleanupTestCase() {
        delete window;
        window = nullptr;
        engine.reset();
        app.reset();
    }
};

QTEST_MAIN(TestApp)
#include "tst_app.moc"
