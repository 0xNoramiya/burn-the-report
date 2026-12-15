// SPDX-License-Identifier: MIT
// Monid lookups: what may be sent, the exact bytes, reading runs, and the client against a fake
// Monid on the loopback interface.
#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include <QtTest>

#include "fakemonid.h"
#include "monid/lookup.h"

using namespace btr::monid;

namespace {

const QString kLookups = QStringLiteral(BTR_SOURCE_DIR "/demo/phantom/lookups/");

QJsonObject fixture(const QString& name) {
    return QJsonDocument::fromJson(FakeMonid::file(kLookups + name)).object();
}

/// Runs one lookup and waits for it. `finished`: whether it ended within `ms`.
Result runAndWait(Client& c, const Request& r, bool* finished = nullptr, int ms = 10000) {
    Result out;
    bool done = false;
    QEventLoop loop;
    const auto conn = QObject::connect(&c, &Client::finished, &loop, [&](const Result& res) {
        out = res;
        done = true;
        loop.quit();
    });
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    c.run(r);
    if (!done) loop.exec();
    QObject::disconnect(conn);
    if (finished) *finished = done;
    return out;
}

}  // namespace

class TestMonid : public QObject {
    Q_OBJECT

private slots:
    void termsThatMayBeSent() {
        for (const char* ok : {"subdural hematoma", "midline shift", "scalp hematoma", "Hounsfield's unit",
                               "gray-white differentiation", "hématome sous-dural"}) {
            QString why;
            QVERIFY2(termAllowed(QString::fromUtf8(ok), &why), qPrintable(QString::fromUtf8(ok) + QStringLiteral(": ") + why));
        }
        // Numbers (sizes, dates, image and record numbers), punctuation that carries names and
        // initials, and anything long enough to be a sentence stay on the computer.
        for (const char* no : {"8 mm", "S14", "Se 2 Im 20", "13/12/2026", "MRN 0000000", "Dr. Jane Roe",
                               "a", "subdural hematoma (8 mm)", "one two three four five six seven",
                               "an extraordinarily long term that goes on well past sixty chars"}) {
            QString why;
            QVERIFY2(!termAllowed(QString::fromUtf8(no), &why), no);
            QVERIFY(!why.isEmpty());
        }
    }

    // The bytes are fixed: what the sheet shows is what is posted, and the demo's recordings were
    // made with these bytes.
    void exactBytes() {
        const Request w = makeRequest(Source::Wikipedia, QStringLiteral("subdural hematoma"));
        QCOMPARE(w.url, QUrl(QStringLiteral("https://api.monid.ai/v1/run")));
        QCOMPARE(w.body, QByteArray(R"({"endpoint":"/wikipedia/article","input":{"queryParams":{"language":"en","title":"subdural hematoma"}},"maxCost":0.001,"provider":"litescrape","tag":"burn-the-report"})"));
        const Request s = makeRequest(Source::Scholar, QStringLiteral(" midline shift "), QStringLiteral("http://127.0.0.1:9/"));
        QCOMPARE(s.url, QUrl(QStringLiteral("http://127.0.0.1:9/v1/run")));
        QCOMPARE(s.term, QStringLiteral("midline shift"));
        QCOMPARE(s.body, QByteArray(R"({"endpoint":"/google/scholar","input":{"queryParams":{"hl":"en","limit":3,"q":"midline shift"}},"maxCost":0.001,"provider":"litescrape","tag":"burn-the-report"})"));
    }

    void readsTheRecordedRuns() {
        const Result w = parseRun(Source::Wikipedia, QStringLiteral("midline shift"), fixture(QStringLiteral("wikipedia-midline-shift.json")));
        QVERIFY2(w.ok(), qPrintable(w.error));
        QCOMPARE(w.title, QStringLiteral("Midline shift"));
        QCOMPARE(w.link, QStringLiteral("https://en.wikipedia.org/wiki/Midline_shift"));
        QVERIFY(w.text.startsWith(QStringLiteral("Midline shift is a shift of the brain past its center line.")));
        QVERIFY(w.text.size() <= 600);
        QVERIFY(w.text.endsWith(QLatin1Char('.')));
        QCOMPARE(w.cost, 0.00015);

        const Result s = parseRun(Source::Scholar, QStringLiteral("subdural hematoma"), fixture(QStringLiteral("scholar-subdural-hematoma.json")));
        QVERIFY2(s.ok(), qPrintable(s.error));
        QCOMPARE(s.papers.size(), 3);
        QCOMPARE(s.papers.at(0).title, QStringLiteral("Acute subdural hematoma : morbidity, mortality, and operative timing"));
        QCOMPARE(s.papers.at(0).citedBy, 640);
        QVERIFY(s.papers.at(0).link.startsWith(QStringLiteral("https://")));
        QVERIFY(s.papers.at(0).info.contains(QStringLiteral("1991")));
    }

    void runsThatDidNotComplete() {
        const QString t = QStringLiteral("subdural hematoma");
        QVERIFY(parseRun(Source::Wikipedia, t, QJsonObject{{"status", "BLOCKED"}}).error.contains(QStringLiteral("spending limit")));
        const Result timedOut = parseRun(Source::Scholar, t, QJsonObject{{"status", "TIMED_OUT"}, {"price", QJsonObject{{"amount", QJsonObject{{"value", 0.00015}}}}}});
        QVERIFY(timedOut.error.contains(QStringLiteral("does not charge")));
        QCOMPARE(timedOut.cost, 0.0);
        QVERIFY(parseRun(Source::Scholar, t, QJsonObject{{"status", "FAILED"}, {"message", "upstream 500"}}).error.contains(QStringLiteral("upstream 500")));
        const QJsonObject empty{{"status", "COMPLETED"}, {"output", QJsonObject{{"article", QJsonObject{}}}}};
        QVERIFY(parseRun(Source::Wikipedia, t, empty).error.contains(QStringLiteral("no article")));
        QVERIFY(parseRun(Source::Scholar, t, QJsonObject{{"status", "COMPLETED"}, {"output", QJsonObject{}}}).error.contains(QStringLiteral("no papers")));
        // Only web links are kept.
        const QJsonObject odd{{"status", "COMPLETED"},
                              {"output", QJsonObject{{"article", QJsonObject{{"title", "X"}, {"text", "X is y."}, {"link", "javascript:alert(1)"}}}}}};
        const Result r = parseRun(Source::Wikipedia, t, odd);
        QVERIFY(r.ok());
        QVERIFY(r.link.isEmpty());
    }

    void leadParagraph() {
        QCOMPARE(lead(QStringLiteral("One. Two.\n\nThree.")), QStringLiteral("One. Two."));
        const QString longText = QStringLiteral("First sentence here. ") + QString(700, QLatin1Char('x')) + QStringLiteral(" end.");
        const QString cut = lead(longText, 600);
        QVERIFY(cut.size() <= 601);
        QVERIFY(cut.endsWith(QChar(0x2026)));  // no sentence end late enough: cut at a word
        const QString sentences = QStringLiteral("Aaaa aaaa aaaa aaaa. ").repeated(40);
        const QString cut2 = lead(sentences, 600);
        QVERIFY(cut2.size() <= 600);
        QVERIFY(cut2.endsWith(QLatin1Char('.')));
    }

    void completedRun() {
        FakeMonid monid;
        QVERIFY(monid.listen());
        monid.reply(200, FakeMonid::file(kLookups + QStringLiteral("wikipedia-subdural-hematoma.json")));
        Client c;
        c.setKey(QStringLiteral("test-key"));
        const Request r = makeRequest(Source::Wikipedia, QStringLiteral("subdural hematoma"), monid.base());
        bool finished = false;
        const Result res = runAndWait(c, r, &finished);
        QVERIFY(finished);
        QVERIFY2(res.ok(), qPrintable(res.error));
        QCOMPARE(res.title, QStringLiteral("Subdural hematoma"));
        QCOMPARE(monid.requests.size(), 1);
        const FakeMonid::Request& sent = monid.requests.first();
        QCOMPARE(sent.method, QByteArray("POST"));
        QCOMPARE(sent.path, QByteArray("/v1/run"));
        QCOMPARE(sent.body, r.body);  // byte for byte what the sheet showed
        QVERIFY(sent.head.toLower().contains("authorization: bearer test-key"));
        QVERIFY(sent.head.toLower().contains("idempotency-key: burn-the-report-"));
        QVERIFY(!c.busy());
    }

    // 202: the run continues; the client asks about it until it is done.
    void asyncRunIsFollowed() {
        FakeMonid monid;
        QVERIFY(monid.listen());
        monid.reply(202, R"({"runId":"RUN1","status":"RUNNING"})");
        monid.reply(200, R"({"runId":"RUN1","status":"RUNNING"})");
        monid.reply(200, FakeMonid::file(kLookups + QStringLiteral("scholar-midline-shift.json")));
        Client c;
        c.setKey(QStringLiteral("k"));
        c.setPolling(20, 5000);
        const Result res = runAndWait(c, makeRequest(Source::Scholar, QStringLiteral("midline shift"), monid.base()));
        QVERIFY2(res.ok(), qPrintable(res.error));
        QCOMPARE(res.papers.size(), 3);
        QCOMPARE(monid.requests.size(), 3);
        QCOMPARE(monid.requests.at(1).method, QByteArray("GET"));
        QCOMPARE(monid.requests.at(1).path, QByteArray("/v1/runs/RUN1"));
        QVERIFY(monid.requests.at(2).head.toLower().contains("authorization: bearer k"));
    }

    void errorsSayWhatToDo() {
        struct Case {
            int status;
            QByteArray headers;
            const char* expect;
        };
        const QList<Case> cases{{402, {}, "wallet is empty"},
                                {401, {}, "did not accept the key"},
                                {408, {}, "does not charge"},
                                {429, "Retry-After: 7\r\n", "Try again in 7 s"},
                                {500, {}, "HTTP 500"}};
        for (const Case& k : cases) {
            FakeMonid monid;
            QVERIFY(monid.listen());
            monid.reply(k.status, R"({"code":"X","message":"server says no"})", k.headers);
            Client c;
            c.setKey(QStringLiteral("k"));
            const Result res = runAndWait(c, makeRequest(Source::Wikipedia, QStringLiteral("midline shift"), monid.base()));
            QVERIFY2(res.error.contains(QLatin1String(k.expect)), qPrintable(QString::number(k.status) + QStringLiteral(": ") + res.error));
        }
    }

    // Monid, and nowhere else: a redirect is reported, not followed.
    void redirectsAreNotFollowed() {
        FakeMonid monid, elsewhere;
        QVERIFY(monid.listen());
        QVERIFY(elsewhere.listen());
        monid.reply(307, {}, "Location: " + elsewhere.base().toUtf8() + "/v1/run\r\n");
        Client c;
        c.setKey(QStringLiteral("k"));
        const Result res = runAndWait(c, makeRequest(Source::Wikipedia, QStringLiteral("midline shift"), monid.base()));
        QVERIFY(res.error.contains(QStringLiteral("redirect")));
        QCOMPARE(elsewhere.requests.size(), 0);
    }

    void noKeyNoRequest() {
        FakeMonid monid;
        QVERIFY(monid.listen());
        Client c;
        const Result res = runAndWait(c, makeRequest(Source::Wikipedia, QStringLiteral("midline shift"), monid.base()));
        QVERIFY(res.error.contains(QStringLiteral("Monid key")));
        QCOMPARE(monid.requests.size(), 0);
    }

    // The demo: recorded runs, on the capture's clock, with nothing sent.
    void replayOnTheVirtualClock() {
        Client c;
        c.setReplayDir(kLookups);
        c.setVirtualClock(true);
        c.setReplayDelay(1500);
        Result out;
        int finished = 0;
        connect(&c, &Client::finished, this, [&](const Result& r) {
            out = r;
            ++finished;
        });
        c.advanceTo(1000);
        c.run(makeRequest(Source::Scholar, QStringLiteral("subdural hematoma"), QStringLiteral("http://127.0.0.1:9")));
        QVERIFY(c.busy());
        c.advanceTo(2400);
        QCOMPARE(finished, 0);
        c.advanceTo(2500);
        QCOMPARE(finished, 1);
        QVERIFY2(out.ok(), qPrintable(out.error));
        QCOMPARE(out.papers.size(), 3);

        c.run(makeRequest(Source::Wikipedia, QStringLiteral("convexity")));
        c.advanceTo(5000);
        QCOMPARE(finished, 2);
        QVERIFY(out.error.contains(QStringLiteral("no recorded lookup")));
    }

    // Against Monid itself, when MONID_API_KEY is set (CI has none: skipped). One lookup, $0.00015.
    void liveLookup() {
        const QString key = qEnvironmentVariable("MONID_API_KEY");
        if (key.isEmpty()) QSKIP("MONID_API_KEY is not set");
        Client c;
        c.setKey(key);
        bool finished = false;
        const Result res = runAndWait(c, makeRequest(Source::Wikipedia, QStringLiteral("midline shift")), &finished, 120000);
        QVERIFY(finished);
        QVERIFY2(res.ok(), qPrintable(res.error));
        QCOMPARE(res.title, QStringLiteral("Midline shift"));
        QVERIFY(res.text.startsWith(QStringLiteral("Midline shift is")));
        QVERIFY(res.cost > 0 && res.cost <= kMaxCost);
    }

    void cancelledRunsSayNothing() {
        Client c;
        c.setReplayDir(kLookups);
        c.setReplayDelay(30);
        int finished = 0;
        connect(&c, &Client::finished, this, [&] { ++finished; });
        c.run(makeRequest(Source::Wikipedia, QStringLiteral("midline shift")));
        c.cancel();
        QTest::qWait(120);
        QCOMPARE(finished, 0);
        QVERIFY(!c.busy());
    }
};

QTEST_GUILESS_MAIN(TestMonid)
#include "tst_monid.moc"
