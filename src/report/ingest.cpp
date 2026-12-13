// SPDX-License-Identifier: MIT
#include "ingest.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QPdfDocument>
#include <QPdfSelection>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>

namespace btr::ingest {

QString normalizeTranscription(const QString& text) {
    QString s = text;
    s.replace(QStringLiteral("\r\n"), QStringLiteral("\n")).replace(QLatin1Char('\r'), QLatin1Char('\n'));
    s.replace(QChar(0x0C), QLatin1Char('\n'));  // form feed between PDF pages
    s.replace(QChar(0x00A0), QLatin1Char(' '));
    static const QRegularExpression trailing(QStringLiteral("[ \\t]+\\n"));
    s.replace(trailing, QStringLiteral("\n"));
    return s.trimmed() + QLatin1Char('\n');
}

QString tesseractProgram() {
    const QString configured = qEnvironmentVariable("BTR_TESSERACT");
    if (!configured.isEmpty()) return QFileInfo(configured).isExecutable() ? configured : QString();
    return QStandardPaths::findExecutable(QStringLiteral("tesseract"));
}

const QStringList& imageSuffixes() {
    static const QStringList s{QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
                               QStringLiteral("tif"), QStringLiteral("tiff"), QStringLiteral("bmp"),
                               QStringLiteral("webp")};
    return s;
}

Result readFile(const QString& path, const QString& ocrLanguage) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QLatin1String("pdf")) return readPdf(path, ocrLanguage);
    if (imageSuffixes().contains(suffix)) return ocrImage(path, ocrLanguage);
    return readText(path);
}

Result readText(const QString& path) {
    Result r;
    r.origin = QStringLiteral("txt");
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        r.error = QCoreApplication::translate("btr::ingest", "Cannot open %1: %2").arg(QFileInfo(path).fileName(), f.errorString());
        return r;
    }
    const QByteArray bytes = f.read(4 << 20);
    if (bytes.contains('\0')) {
        r.error = QCoreApplication::translate("btr::ingest", "%1 is not a text file.").arg(QFileInfo(path).fileName());
        return r;
    }
    r.text = normalizeTranscription(QString::fromUtf8(bytes));
    return r;
}

namespace {

Result runTesseract(const QStringList& images, const QString& language, const QString& origin) {
    Result r;
    r.origin = origin;
    r.needsReview = true;
    const QString program = tesseractProgram();
    if (program.isEmpty()) {
        r.error = QCoreApplication::translate("btr::ingest", "Text recognition needs the tesseract program, which is not installed. Paste the "
                                 "report instead, or open its PDF.");
        return r;
    }
    QStringList pages;
    for (const QString& image : images) {
        QProcess p;
        p.setProgram(program);
        // stdout: no file is written; psm 4 reads a page as one column of text, as reports are.
        p.setArguments({image, QStringLiteral("stdout"), QStringLiteral("-l"), language, QStringLiteral("--psm"),
                        QStringLiteral("4")});
        p.start();
        if (!p.waitForFinished(120000) || p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
            p.kill();
            r.error = QCoreApplication::translate("btr::ingest", "Text recognition failed: %1")
                          .arg(QString::fromLocal8Bit(p.readAllStandardError()).trimmed().left(300));
            return r;
        }
        pages << QString::fromUtf8(p.readAllStandardOutput());
    }
    r.text = normalizeTranscription(pages.join(QLatin1Char('\n')));
    if (r.text.trimmed().isEmpty()) r.error = QCoreApplication::translate("btr::ingest", "No text was recognized in the image.");
    return r;
}

}  // namespace

Result readPdf(const QString& path, const QString& ocrLanguage) {
    Result r;
    r.origin = QStringLiteral("pdf-text");
    QPdfDocument doc;
    if (doc.load(path) != QPdfDocument::Error::None) {
        r.error = QCoreApplication::translate("btr::ingest", "Cannot open %1 as a PDF.").arg(QFileInfo(path).fileName());
        return r;
    }
    QStringList pages;
    for (int i = 0; i < doc.pageCount(); ++i) pages << doc.getAllText(i).text();
    const QString text = pages.join(QLatin1Char('\n'));
    if (text.simplified().size() >= 20) {
        r.text = normalizeTranscription(text);
        return r;
    }
    // A scan: no text layer. Render each page at 300 dpi and recognize it.
    QTemporaryDir tmp;
    QStringList images;
    for (int i = 0; i < doc.pageCount() && i < 20; ++i) {
        const QSizeF pt = doc.pagePointSize(i);
        const QImage page = doc.render(i, (pt * 300.0 / 72.0).toSize());
        const QString file = tmp.filePath(QStringLiteral("page-%1.png").arg(i));
        if (page.isNull() || !page.save(file)) continue;
        images << file;
    }
    if (images.isEmpty()) {
        r.error = QCoreApplication::translate("btr::ingest", "%1 has no text layer and no page could be rendered.").arg(QFileInfo(path).fileName());
        return r;
    }
    return runTesseract(images, ocrLanguage, QStringLiteral("pdf-ocr"));
}

Result ocrImage(const QString& path, const QString& ocrLanguage) {
    if (!QFileInfo::exists(path)) return {{}, QStringLiteral("photo-ocr"), true, QCoreApplication::translate("btr::ingest", "The image is missing.")};
    return runTesseract({path}, ocrLanguage, QStringLiteral("photo-ocr"));
}

}  // namespace btr::ingest
