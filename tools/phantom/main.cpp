// SPDX-License-Identifier: MIT
// btr-phantom DIR [--png DIR]: writes the synthetic head CT; with --png, a picture of every image too.
#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QImage>
#include <cstdio>

#include "imaging/decode.h"
#include "study/phantom.h"
#include "study/study.h"

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QCommandLineParser p;
    p.setApplicationDescription(QStringLiteral("Writes the Burn the Report synthetic head CT (no patient behind it)."));
    p.addHelpOption();
    p.addPositionalArgument(QStringLiteral("dir"), QStringLiteral("Where to write DICOM/ and DICOMDIR"));
    const QCommandLineOption png(QStringLiteral("png"), QStringLiteral("Also write PNG previews to <dir>"), QStringLiteral("dir"));
    p.addOption(png);
    p.process(app);
    if (p.positionalArguments().size() != 1) p.showHelp(2);
    const QString out = p.positionalArguments().first();
    QString error;
    if (!btr::phantom::write(out, &error)) {
        std::fprintf(stderr, "btr-phantom: %s\n", qPrintable(error));
        return 1;
    }
    const btr::Study study = btr::loadStudy(out);
    std::printf("%s: %d series, %d images%s\n", qPrintable(out), int(study.series.size()), study.imageCount(),
                study.fromDicomdir ? " (DICOMDIR)" : "");
    if (p.isSet(png)) {
        QDir().mkpath(p.value(png));
        btr::Decoder decoder;
        for (const btr::Series& s : study.series) {
            const double c = s.images.first().windows.first().center, w = s.images.first().windows.first().width;
            for (const btr::Image& im : s.images) {
                const btr::Pixels px = decoder.decode(im, &error);
                QImage img(px.width, px.height, QImage::Format_Grayscale8);
                for (int y = 0; y < px.height; ++y)
                    for (int x = 0; x < px.width; ++x)
                        img.scanLine(y)[x] = uchar(std::clamp((px.at(x, y) - (c - w / 2)) / w * 255.0, 0.0, 255.0));
                img.save(QDir(p.value(png)).filePath(QStringLiteral("se%1-im%2.png").arg(s.number).arg(im.number, 2, 10, QLatin1Char('0'))));
            }
        }
    }
    return 0;
}
