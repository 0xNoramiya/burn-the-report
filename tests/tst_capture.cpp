// SPDX-License-Identifier: MIT
// --capture is frame-exact at any --fps: the demo video's script, run at 1, 10 and 60 frames a
// second, types the same text, asks the same question and ends with the same guard summary. Before
// the steps and the typed characters ran on one timeline, a 1 fps run sent the fracture question
// cut short, the demo had no reply for it, and the run ended with a different summary.
#include <QtTest>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>

class TestCapture : public QObject {
    Q_OBJECT
    QTemporaryDir tmp;

    // Runs the demo script at `fps` without frames; the capture.json it wrote.
    QJsonObject run(int fps) {
        QFile f(QStringLiteral(BTR_SOURCE_DIR "/demo/video/script.json"));
        if (!f.open(QIODevice::ReadOnly)) return {};
        QJsonObject script = QJsonDocument::fromJson(f.readAll()).object();
        // The export goes into this test's folder, on every platform.
        QJsonArray steps = script.value(QStringLiteral("steps")).toArray();
        for (qsizetype i = 0; i < steps.size(); ++i) {
            QJsonObject s = steps.at(i).toObject();
            if (s.value(QStringLiteral("call")).toString() == QLatin1String("exportSummary"))
                s.insert(QStringLiteral("args"), QJsonArray{tmp.filePath(QStringLiteral("summary.pdf"))});
            steps[i] = s;
        }
        script.insert(QStringLiteral("steps"), steps);
        const QString scriptPath = tmp.filePath(QStringLiteral("script.json"));
        QFile out(scriptPath);
        if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) return {};
        out.write(QJsonDocument(script).toJson());
        out.close();

        const QString dir = tmp.filePath(QStringLiteral("fps-%1").arg(fps));
        QProcess app;
        app.setProcessChannelMode(QProcess::ForwardedChannels);
        app.start(QStringLiteral(BTR_APP), {QStringLiteral("--capture"), dir, QStringLiteral("--fps"), QString::number(fps),
                                            QStringLiteral("--no-frames"), QStringLiteral("--script"), scriptPath});
        if (!app.waitForFinished(10 * 60 * 1000) || app.exitStatus() != QProcess::NormalExit || app.exitCode() != 0) {
            qWarning("the capture at %d fps exited with %d", fps, app.exitCode());
            return {};
        }
        QFile result(dir + QStringLiteral("/capture.json"));
        if (!result.open(QIODevice::ReadOnly)) return {};
        return QJsonDocument::fromJson(result.readAll()).object();
    }

    // The steps as the script ran them: when, what, and whether it worked; not which frame showed it.
    static QJsonArray steps(const QJsonObject& capture) {
        QJsonArray out;
        for (const QJsonValue& v : capture.value(QStringLiteral("events")).toArray()) {
            QJsonObject e = v.toObject();
            e.remove(QStringLiteral("frame"));
            out.append(e);
        }
        return out;
    }

private slots:
    void initTestCase() { QVERIFY(tmp.isValid()); }

    void sameAtAnyFps() {
        const QJsonObject at60 = run(60);
        QVERIFY2(!at60.isEmpty(), "the 60 fps capture did not finish");
        // The run itself: the question typed in full, the fracture trap caught, nothing else failed.
        QCOMPARE(at60.value(QStringLiteral("asked")).toArray(),
                 QJsonArray{QStringLiteral("Show me the calvarial fracture on the bone windows")});
        QCOMPARE(at60.value(QStringLiteral("guard")).toString(),
                 QStringLiteral("23 cards verified · 1 failed · 0 unmapped sentences"));
        for (const QJsonValue& n : at60.value(QStringLiteral("notices")).toArray())
            QVERIFY2(!n.toString().contains(QStringLiteral("none was recorded")), qPrintable(n.toString()));
        for (const QJsonValue& e : at60.value(QStringLiteral("events")).toArray())
            QVERIFY2(e.toObject().value(QStringLiteral("ok")).toBool(), qPrintable(QJsonDocument(e.toObject()).toJson()));

        for (int fps : {1, 10}) {
            const QJsonObject c = run(fps);
            QVERIFY2(!c.isEmpty(), qPrintable(QStringLiteral("the %1 fps capture did not finish").arg(fps)));
            QCOMPARE(c.value(QStringLiteral("fps")).toInt(), fps);
            QCOMPARE(c.value(QStringLiteral("asked")), at60.value(QStringLiteral("asked")));
            QCOMPARE(c.value(QStringLiteral("guard")), at60.value(QStringLiteral("guard")));
            QCOMPARE(c.value(QStringLiteral("verified")), at60.value(QStringLiteral("verified")));
            QCOMPARE(c.value(QStringLiteral("failed")), at60.value(QStringLiteral("failed")));
            QCOMPARE(c.value(QStringLiteral("unmapped")), at60.value(QStringLiteral("unmapped")));
            QCOMPARE(c.value(QStringLiteral("notices")), at60.value(QStringLiteral("notices")));
            QCOMPARE(steps(c), steps(at60));
        }
    }

    // The ask bar in the demo offers exactly the questions it has replies for, and each one gets its
    // reply: clicking every suggestion in turn never shows "none was recorded".
    void demoSuggestionsAllHaveReplies() {
        const QJsonArray expected{QStringLiteral("What does midline shift mean?"),
                                  QStringLiteral("Only show what's in the impression"),
                                  QStringLiteral("Show me the calvarial fracture on the bone windows")};
        QJsonArray steps{QJsonObject{{"at", 2600}, {"click", "tryDemo"}},
                         QJsonObject{{"at", 9000}, {"click", "confirmRedaction"}},
                         QJsonObject{{"at", 13600}, {"click", "sendButton"}}};
        for (int i = 0; i < expected.size(); ++i) {
            steps.append(QJsonObject{{"at", 25000 + i * 10000}, {"key", "/"}});
            steps.append(QJsonObject{{"at", 26000 + i * 10000}, {"click", QStringLiteral("askSuggestion_%1").arg(i)}});
        }
        const QJsonObject script{{"width", 1920}, {"height", 1080}, {"durationMs", 60000}, {"steps", steps}};
        const QString scriptPath = tmp.filePath(QStringLiteral("suggestions.json"));
        QFile out(scriptPath);
        QVERIFY(out.open(QIODevice::WriteOnly | QIODevice::Truncate));
        out.write(QJsonDocument(script).toJson());
        out.close();

        const QString dir = tmp.filePath(QStringLiteral("suggestions"));
        QProcess app;
        app.setProcessChannelMode(QProcess::ForwardedChannels);
        app.start(QStringLiteral(BTR_APP), {QStringLiteral("--capture"), dir, QStringLiteral("--fps"), QStringLiteral("10"),
                                            QStringLiteral("--no-frames"), QStringLiteral("--script"), scriptPath});
        QVERIFY(app.waitForFinished(10 * 60 * 1000));
        QCOMPARE(app.exitCode(), 0);  // 3: a suggestion to click was not there
        QFile result(dir + QStringLiteral("/capture.json"));
        QVERIFY(result.open(QIODevice::ReadOnly));
        const QJsonObject c = QJsonDocument::fromJson(result.readAll()).object();
        QCOMPARE(c.value(QStringLiteral("demoQuestions")).toArray(), expected);
        QCOMPARE(c.value(QStringLiteral("asked")).toArray(), expected);
        for (const QJsonValue& n : c.value(QStringLiteral("notices")).toArray())
            QVERIFY2(!n.toString().contains(QStringLiteral("none was recorded")), qPrintable(n.toString()));
        // The last reply arrived and was applied: suggestions come in file order, so "Only show what's in
        // the impression" ran before the trap, and the workspace ends as tst_openui's golden replay of
        // that reply does, with the trap's card outside the impression-only view.
        QCOMPARE(c.value(QStringLiteral("guard")).toString(),
                 QStringLiteral("3 cards verified · 0 failed · 8 unmapped sentences"));
    }
};

QTEST_GUILESS_MAIN(TestCapture)
#include "tst_capture.moc"
