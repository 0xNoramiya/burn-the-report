// SPDX-License-Identifier: MIT
// Getting a report in: text files, a PDF's text layer, and OCR of scanned PDFs and photos (with the
// tesseract program, as the app runs it). Every input is made here: a short fictional report,
// written to a PDF with a text layer, drawn into a page image for a scan, and saved as a photo.
#include <QFont>
#include <QPainter>
#include <QPdfWriter>
#include <QTemporaryDir>
#include <QtTest>

#include "lang/languagepack.h"
#include "report/ingest.h"
#include "report/report.h"

using namespace btr;

namespace {

const QStringList kLines{
    QStringLiteral("FINDINGS:"),
    QStringLiteral("There is an acute right subdural hematoma measuring 8 mm."),
    QStringLiteral("There is no midline shift."),
    QStringLiteral("IMPRESSION:"),
    QStringLiteral("Acute right subdural hematoma."),
};

/// A white page with the lines in black, large and plain, as a printed report scans.
QImage page(int width = 2480, int height = 1200) {
    QImage img(width, height, QImage::Format_RGB32);
    img.fill(Qt::white);
    QPainter p(&img);
    QFont f(QStringLiteral("DejaVu Sans"));
    f.setPixelSize(44);
    p.setFont(f);
    p.setPen(Qt::black);
    int y = 160;
    for (const QString& line : kLines) {
        p.drawText(150, y, line);
        y += 90;
    }
    return img;
}

QString simplifiedLower(const QString& s) { return s.simplified().toLower(); }

}  // namespace

class TestIngest : public QObject {
    Q_OBJECT
    QTemporaryDir tmp;

    void writeText(const QString& name, const QByteArray& bytes) {
        QFile f(tmp.filePath(name));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(bytes);
    }

private slots:
    void textFiles() {
        writeText(QStringLiteral("crlf.txt"), "FINDINGS:\r\nNo  hemorrhage.\xC2\xA0\r\n\x0C" "Second page.   \r\n");
        const ingest::Result r = ingest::readFile(tmp.filePath(QStringLiteral("crlf.txt")));
        QVERIFY2(r.ok(), qPrintable(r.error));
        QCOMPARE(r.origin, QStringLiteral("txt"));
        QVERIFY(!r.needsReview);
        QVERIFY(!r.text.contains(QLatin1Char('\r')));
        QVERIFY(!r.text.contains(QChar(0xA0)));
        QVERIFY(!r.text.contains(QLatin1Char('\f')));
        QVERIFY(r.text.contains(QStringLiteral("No  hemorrhage.")));

        writeText(QStringLiteral("binary.txt"), QByteArray("MZ\0\0\x90", 5));
        QVERIFY(!ingest::readFile(tmp.filePath(QStringLiteral("binary.txt"))).ok());
        QVERIFY(!ingest::readFile(tmp.filePath(QStringLiteral("missing.txt"))).ok());
    }

    // A PDF with a text layer is read as text: no OCR, nothing to confirm.
    void pdfTextLayer() {
        const QString path = tmp.filePath(QStringLiteral("report.pdf"));
        {
            QPdfWriter w(path);
            w.setResolution(300);
            QPainter p(&w);
            QFont f(QStringLiteral("DejaVu Sans"));
            f.setPointSize(12);
            p.setFont(f);
            int y = 300;
            for (const QString& line : kLines) {
                p.drawText(300, y, line);
                y += 80;
            }
        }
        const ingest::Result r = ingest::readFile(path);
        QVERIFY2(r.ok(), qPrintable(r.error));
        QCOMPARE(r.origin, QStringLiteral("pdf-text"));
        QVERIFY(!r.needsReview);
        for (const QString& line : kLines) QVERIFY2(simplifiedLower(r.text).contains(line.toLower()), qPrintable(r.text));
        const Report report = Report::parse(r.text, PackRegistry::english());
        QCOMPARE(report.sentences.size(), 3);
    }

    // A scanned PDF (an image, no text layer) and a photo are recognized, and the result goes to the
    // user to confirm. Without tesseract, the app says what it needs.
    void ocr() {
        const QString pdf = tmp.filePath(QStringLiteral("scan.pdf"));
        {
            QPdfWriter w(pdf);
            w.setResolution(300);
            QPainter p(&w);
            const QImage img = page();
            p.drawImage(QRect(0, 0, img.width(), img.height()), img);
        }
        const QString photo = tmp.filePath(QStringLiteral("photo.png"));
        QVERIFY(page().save(photo));

        if (ingest::tesseractProgram().isEmpty()) {
            const ingest::Result r = ingest::readFile(photo);
            QVERIFY(!r.ok());
            QVERIFY2(r.error.contains(QStringLiteral("tesseract")), qPrintable(r.error));
            QSKIP("tesseract is not installed here: the error path was checked, recognition was not");
        }
        for (const QString& path : {pdf, photo}) {
            const ingest::Result r = ingest::readFile(path);
            QVERIFY2(r.ok(), qPrintable(path + QStringLiteral(": ") + r.error));
            QCOMPARE(r.origin, path.endsWith(QStringLiteral(".pdf")) ? QStringLiteral("pdf-ocr") : QStringLiteral("photo-ocr"));
            QVERIFY(r.needsReview);
            const QString text = simplifiedLower(r.text);
            QVERIFY2(text.contains(QStringLiteral("acute right subdural hematoma measuring 8 mm")), qPrintable(r.text));
            QVERIFY2(text.contains(QStringLiteral("no midline shift")), qPrintable(r.text));
            QCOMPARE(Report::parse(r.text, PackRegistry::english()).sentences.size(), 3);
        }
    }

    void withoutTesseract() {
        const QString photo = tmp.filePath(QStringLiteral("photo2.png"));
        QVERIFY(page(600, 300).save(photo));
        qputenv("BTR_TESSERACT", tmp.filePath(QStringLiteral("no-such-program")).toUtf8());
        const ingest::Result r = ingest::readFile(photo);
        qunsetenv("BTR_TESSERACT");
        QVERIFY(!r.ok());
        QVERIFY2(r.error.contains(QStringLiteral("tesseract")), qPrintable(r.error));
        QVERIFY(r.text.isEmpty());
    }
};

QTEST_MAIN(TestIngest)
#include "tst_ingest.moc"
