// SPDX-License-Identifier: MIT
// Opening studies: DICOMDIR and folder scans, sorting, multi-frame, every transfer syntax, zips,
// and the series index that is all the model learns about the images.
#include <QtCore/private/qzipwriter_p.h>
#include <QtTest>

#include <QJsonDocument>
#include <QRandomGenerator>

#include "imaging/decode.h"
#include "lang/languagepack.h"
#include "study/dicomcheck.h"
#include "study/phantom.h"
#include "study/seriesindex.h"
#include "study/study.h"
#include "study/writer.h"
#include "deid/redact.h"
#include "guard/guard.h"
#include "report/report.h"

using namespace btr;

namespace {

dicom::WriteSpec small(int seriesNumber, std::optional<int> instance, double z) {
    dicom::WriteSpec w;
    w.width = 16;
    w.height = 12;
    w.values = QVector<float>(16 * 12, float(z));
    w.seriesUid = dicom::uidFor(QStringLiteral("test/series/%1").arg(seriesNumber));
    w.seriesNumber = seriesNumber;
    w.instanceNumber = instance;
    w.position = QVector3D(0, 0, float(z));
    w.orientation = std::array<double, 6>{1, 0, 0, 0, 1, 0};
    return w;
}

}  // namespace

namespace structure {

// Little helpers that write explicit VR little endian by hand, for the structure check.
QByteArray le16(quint16 v) { return QByteArray(1, char(v & 0xFF)) + char(v >> 8); }
QByteArray le32(quint32 v) { return le16(quint16(v & 0xFFFF)) + le16(quint16(v >> 16)); }
QByteArray tag(quint16 g, quint16 e) { return le16(g) + le16(e); }
QByteArray shortElement(quint16 g, quint16 e, const char* vr, const QByteArray& value) {
    return tag(g, e) + QByteArray(vr, 2) + le16(quint16(value.size())) + value;
}
QByteArray meta(const QByteArray& syntax) {
    QByteArray uid = syntax;
    if (uid.size() % 2) uid += '\0';
    return QByteArray(128, '\0') + "DICM" + shortElement(0x0002, 0x0010, "UI", uid);
}
const QByteArray kExplicit = "1.2.840.10008.1.2.1";

}  // namespace structure

class TestStudy : public QObject {
    Q_OBJECT
    QTemporaryDir tmp;
    QString phantomDir;
    Study phantom;

    QString path(const QString& name) const { return tmp.filePath(name); }

private slots:
    void initTestCase() {
        QStandardPaths::setTestModeEnabled(true);
        QVERIFY(tmp.isValid());
        phantomDir = path(QStringLiteral("phantom"));
        QString error;
        QVERIFY2(phantom::write(phantomDir, &error), qPrintable(error));
        phantom = loadStudy(phantomDir);
    }

    void phantomFromDicomdir() {
        QVERIFY(phantom.fromDicomdir);
        QVERIFY(phantom.skipped.isEmpty());
        QCOMPARE(phantom.series.size(), 2);
        const Series& brain = phantom.series.at(0);
        const Series& bone = phantom.series.at(1);
        QCOMPARE(brain.number, phantom::kBrain.number);
        QCOMPARE(bone.number, phantom::kBone.number);
        QCOMPARE(brain.images.size(), phantom::kBrain.slices);
        QCOMPARE(bone.images.size(), phantom::kBone.slices);
        for (int i = 0; i < brain.images.size(); ++i) {
            QCOMPARE(brain.images.at(i).number, i + 1);
            QCOMPARE(brain.images.at(i).position->z(), float(phantom::zOf(phantom::kBrain, i + 1)));
        }
        QCOMPARE(brain.description, QStringLiteral("HEAD AXIAL 5MM BRAIN"));
        QCOMPARE(brain.sliceThickness, 5.0);
        QCOMPARE(brain.images.first().windows.size(), 1);
        QCOMPARE(brain.images.first().windows.first().name, QStringLiteral("BRAIN"));
        QCOMPARE(brain.images.first().spacingRow, phantom::kSpacing);
        QCOMPARE(planeOf(brain), QStringLiteral("axial"));
    }

    void sameStudyWithoutTheDicomdir() {
        const QString copy = path(QStringLiteral("scan"));
        QVERIFY(QDir().mkpath(copy));
        for (const Series& s : phantom.series)
            for (const Image& im : s.images) {
                const QString to = copy + QLatin1Char('/') + QDir(phantomDir).relativeFilePath(im.path);
                QDir().mkpath(QFileInfo(to).absolutePath());
                QVERIFY(QFile::copy(im.path, to));
            }
        QFile junk(copy + QStringLiteral("/notes.txt"));
        QVERIFY(junk.open(QIODevice::WriteOnly));
        junk.write("not DICOM");
        junk.close();
        const Study scanned = loadStudy(copy);
        QVERIFY(!scanned.fromDicomdir);
        QCOMPARE(scanned.series.size(), 2);
        QCOMPARE(scanned.imageCount(), phantom.imageCount());
        QCOMPARE(scanned.skipped.size(), 1);
        QCOMPARE(scanned.skipped.first().reason, QStringLiteral("not a DICOM file"));
    }

    void dicomdirNamesAreCaseInsensitive() {
        const QString copy = path(QStringLiteral("lower"));
        QDir().mkpath(copy + QStringLiteral("/dicom/se2"));
        QVERIFY(QFile::copy(phantomDir + QStringLiteral("/DICOMDIR"), copy + QStringLiteral("/dicomdir")));
        for (const Image& im : phantom.series.at(0).images)
            QVERIFY(QFile::copy(im.path, copy + QStringLiteral("/dicom/se2/") + QFileInfo(im.path).fileName().toLower()));
        const QStringList files = dicomdirFiles(copy + QStringLiteral("/dicomdir"));
        QCOMPARE(files.size(), phantom.imageCount());
        QVERIFY(QFile::exists(files.first()));
        const Study s = loadStudy(copy);
        QVERIFY(s.fromDicomdir);
        QCOMPARE(s.series.size(), 1);  // series 3's files are not there
        QCOMPARE(s.skipped.size(), phantom.series.at(1).images.size());
        QCOMPARE(s.skipped.first().reason, QStringLiteral("file is missing"));
    }

    void decodesToHounsfieldUnits() {
        Decoder decoder;
        const Series& brain = phantom.series.at(0);
        const int index = brain.indexOf(phantom::imageAt(phantom::kBrain, 40));
        QVERIFY(index >= 0);
        const Image& im = brain.images.at(index);
        QString error;
        const Pixels px = decoder.decode(im, &error);
        QVERIFY2(!px.isNull(), qPrintable(error));
        QCOMPARE(px.width, phantom::kSize);
        QCOMPARE(px.unit, QStringLiteral("HU"));
        QVERIFY(!px.invert);
        QCOMPARE(px.at(0, 0), -1000.0f);
        // Away from edges every pixel is the phantom's value plus noise.
        int checked = 0;
        for (int row = 8; row < phantom::kSize - 8; row += 7)
            for (int col = 8; col < phantom::kSize - 8; col += 7) {
                auto at = [&](double dc, double dr) {
                    const double x0 = -(phantom::kSize - 1) * phantom::kSpacing / 2;
                    return phantom::valueAt(QVector3D(float(x0 + (col + dc) * phantom::kSpacing),
                                                      float(x0 + (row + dr) * phantom::kSpacing), float(im.position->z())));
                };
                const float v = at(0, 0);
                if (at(-1.5, 0) != v || at(1.5, 0) != v || at(0, -1.5) != v || at(0, 1.5) != v) continue;
                QVERIFY2(std::abs(px.at(col, row) - v) <= 4 * phantom::kBrain.noise + 0.5,
                         qPrintable(QStringLiteral("(%1,%2): %3 vs %4").arg(col).arg(row).arg(px.at(col, row)).arg(v)));
                ++checked;
            }
        QVERIFY(checked > 500);
    }

    void seriesIndexIsAllowListedAndRedacted() {
        const QJsonArray index = seriesIndex(phantom, PackRegistry::english());
        QCOMPARE(index.size(), 2);
        for (const QJsonValue& v : index)
            for (const QString& key : v.toObject().keys()) QVERIFY2(seriesIndexKeys().contains(key), qPrintable(key));
        const QJsonObject brain = index.at(0).toObject();
        QCOMPARE(brain.value("series").toInt(), 2);
        QCOMPARE(brain.value("images").toInt(), 28);
        QCOMPARE(brain.value("firstImage").toInt(), 1);
        QCOMPARE(brain.value("lastImage").toInt(), 28);
        QCOMPARE(brain.value("bodyPart").toString(), QStringLiteral("HEAD"));
        QCOMPARE(brain.value("kernel").toString(), QStringLiteral("SOFT"));
        QCOMPARE(brain.value("imageType").toString(), QStringLiteral("ORIGINAL\\PRIMARY\\AXIAL"));
        QCOMPARE(brain.keys().size(), seriesIndexKeys().size());
        QCOMPARE(brain.value("sliceThicknessMm").toDouble(), 5.0);
        const QString json = QString::fromUtf8(QJsonDocument(index).toJson());
        for (const QString& id : phantom::identifiers()) QVERIFY2(!json.contains(id), qPrintable(id));
        QVERIFY(!json.contains(QStringLiteral("2.25.")));  // no UIDs
        QVERIFY(!json.contains(QStringLiteral("BTR PHANTOM")));  // nor private creators
        QVERIFY(!json.contains(QStringLiteral("SYNTHETIC")));  // nor the study description
        QVERIFY(!json.contains(phantomDir));

        Study s = phantom;
        s.series[0].description = QStringLiteral("HEAD MRN: 1234567 Dr. Jane Roe");
        const QString d = seriesIndex(s, PackRegistry::english()).at(0).toObject().value("description").toString();
        QVERIFY2(!d.contains(QStringLiteral("1234567")) && !d.contains(QStringLiteral("Roe")), qPrintable(d));
    }

    void guardSeriesInfo() {
        const QList<guard::SeriesInfo> info = seriesInfo(phantom);
        QCOMPARE(info.size(), 2);
        QCOMPARE(info.at(1).number, 3);
        QCOMPARE(info.at(1).firstImage, 1);
        QCOMPARE(info.at(1).lastImage, 56);
        QCOMPARE(info.at(1).images.size(), 56);
    }

    void transferSyntaxes_data() {
        QTest::addColumn<int>("syntax");
        QTest::addColumn<bool>("isSigned");
        QTest::newRow("explicit little") << int(dicom::Syntax::ExplicitLittle) << true;
        QTest::newRow("implicit little") << int(dicom::Syntax::ImplicitLittle) << true;
        QTest::newRow("explicit big") << int(dicom::Syntax::ExplicitBig) << true;
        QTest::newRow("deflated") << int(dicom::Syntax::Deflated) << true;
        QTest::newRow("JPEG lossless") << int(dicom::Syntax::JpegLossless) << false;
        QTest::newRow("JPEG-LS lossless") << int(dicom::Syntax::JpegLs) << true;
        QTest::newRow("JPEG 2000 lossless") << int(dicom::Syntax::Jpeg2000Lossless) << true;
        QTest::newRow("RLE") << int(dicom::Syntax::Rle) << true;
    }
    void transferSyntaxes() {
        QFETCH(int, syntax);
        QFETCH(bool, isSigned);
        dicom::WriteSpec w = small(9, 1, 0);
        w.width = 40;
        w.height = 30;
        w.syntax = dicom::Syntax(syntax);
        w.isSigned = isSigned;
        w.bitsStored = 16;
        w.intercept = isSigned ? 0 : -1024;
        QRandomGenerator rng(7);
        w.values.resize(w.width * w.height);
        for (float& v : w.values) v = float(rng.bounded(-1024, 3000));
        const QString file = path(QStringLiteral("ts/%1.dcm").arg(syntax));
        QString error;
        QVERIFY2(dicom::writeImage(file, w, &error), qPrintable(error));
        Decoder decoder;
        const Pixels px = decoder.decode({file, 0, 1, {}, {}, 0, 0, 30, 40, {}}, &error);
        QVERIFY2(!px.isNull(), qPrintable(error));
        QCOMPARE(px.values, w.values);
    }

    void signedValuesWithFewerStoredBits() {
        dicom::WriteSpec w = small(9, 1, 0);
        w.isSigned = true;
        w.bitsStored = 12;
        w.intercept = 0;
        for (int i = 0; i < w.values.size(); ++i) w.values[i] = float((i * 37) % 4096 - 2048);
        const QString file = path(QStringLiteral("signed12.dcm"));
        QString error;
        QVERIFY2(dicom::writeImage(file, w, &error), qPrintable(error));
        const Pixels px = Decoder().decode({file, 0, 1, {}, {}, 0, 0, 12, 16, {}}, &error);
        QCOMPARE(px.values, w.values);
        QCOMPARE(px.minValue, -2048.0f);
    }

    void monochrome1IsFlagged() {
        dicom::WriteSpec w = small(9, 1, 0);
        w.monochrome1 = true;
        w.modality = QStringLiteral("CR");
        const QString file = path(QStringLiteral("mono1.dcm"));
        QString error;
        QVERIFY2(dicom::writeImage(file, w, &error), qPrintable(error));
        const Pixels px = Decoder().decode({file, 0, 1, {}, {}, 0, 0, 12, 16, {}}, &error);
        QVERIFY(px.invert);
        QVERIFY(px.unit.isEmpty());
    }

    void multiFrameFilesBecomeImages() {
        const QString dir = path(QStringLiteral("multi"));
        dicom::WriteSpec w = small(5, 1, 0);
        w.frames = 3;
        w.values.clear();
        for (int f = 0; f < 3; ++f) w.values += QVector<float>(16 * 12, float(100 * (f + 1)));
        QString error;
        QVERIFY2(dicom::writeImage(dir + QStringLiteral("/mf.dcm"), w, &error), qPrintable(error));
        const Study s = loadStudy(dir);
        QCOMPARE(s.series.size(), 1);
        QCOMPARE(s.series.first().images.size(), 3);
        QCOMPARE(s.series.first().images.at(2).number, 3);
        QCOMPARE(s.series.first().images.at(2).frame, 2);
        Decoder decoder;
        QCOMPARE(decoder.decode(s.series.first().images.at(1)).at(3, 3), 200.0f);
        QCOMPARE(decoder.decode(s.series.first().images.at(2)).at(3, 3), 300.0f);
    }

    void sortsByPositionWhenNumbersAreMissingOrRepeated() {
        for (const bool missing : {true, false}) {
            const QString dir = path(missing ? QStringLiteral("nonum") : QStringLiteral("dupnum"));
            const double zs[] = {20, -10, 0, 10, -20};
            QString error;
            for (int i = 0; i < 5; ++i)
                QVERIFY(dicom::writeImage(dir + QStringLiteral("/f%1.dcm").arg(i),
                                          small(4, missing ? std::nullopt : std::optional(1), zs[i]), &error));
            const Study s = loadStudy(dir);
            QCOMPARE(s.series.size(), 1);
            const Series& series = s.series.first();
            for (int i = 0; i < 5; ++i) QCOMPARE(series.images.at(i).position->z(), float(-20 + 10 * i));
            if (missing)
                for (int i = 0; i < 5; ++i) QCOMPARE(series.images.at(i).number, i + 1);
        }
    }

    void sharedSeriesNumbersAreSeparated() {
        const QString dir = path(QStringLiteral("shared"));
        QString error;
        dicom::WriteSpec a = small(7, 1, 0), b = small(7, 1, 0);
        b.seriesUid = dicom::uidFor(QStringLiteral("another"));
        QVERIFY(dicom::writeImage(dir + QStringLiteral("/a.dcm"), a, &error));
        QVERIFY(dicom::writeImage(dir + QStringLiteral("/b.dcm"), b, &error));
        const Study s = loadStudy(dir);
        QCOMPARE(s.series.size(), 2);
        QVERIFY(s.series.at(0).number != s.series.at(1).number);
    }

    void zipArchives() {
        const QString zipPath = path(QStringLiteral("study.zip"));
        {
            QFile f(zipPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            QZipWriter zip(&f);
            for (const Image& im : phantom.series.at(0).images.mid(0, 3)) {
                QFile in(im.path);
                QVERIFY(in.open(QIODevice::ReadOnly));
                zip.addFile(QStringLiteral("CASE/") + QFileInfo(im.path).fileName(), in.readAll());
            }
        }
        const Study s = loadStudy(zipPath);
        QCOMPARE(s.series.size(), 1);
        QCOMPARE(s.series.first().images.size(), 3);

        const QString evil = path(QStringLiteral("evil.zip"));
        {
            QFile f(evil);
            QVERIFY(f.open(QIODevice::WriteOnly));
            QZipWriter zip(&f);
            zip.addFile(QStringLiteral("../../outside.dcm"), QByteArray("x"));
        }
        // Qt's reader drops "../" from entry names, and loadStudy checks every target too:
        // whatever the archive says, nothing is written outside the folder it is extracted to.
        const Study bad = loadStudy(evil);
        QVERIFY(bad.series.isEmpty());
        QCOMPARE(bad.skipped.size(), 1);
        const QString zipRoot =
            QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)).filePath(QStringLiteral("zip"));
        QVERIFY2(QFileInfo(bad.skipped.first().path).absoluteFilePath().startsWith(zipRoot + QLatin1Char('/')),
                 qPrintable(bad.skipped.first().path));
        QVERIFY(!QFile::exists(QFileInfo(zipRoot).absolutePath() + QStringLiteral("/outside.dcm")));
    }

    // The fictional report written for the phantom: its citations point at real images, and its
    // made-up identifiers are all redacted.
    void phantomReport() {
        QFile f(QFINDTESTDATA("../demo/phantom/report.txt"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const LanguagePack& en = PackRegistry::english();
        Report r = Report::parse(QString::fromUtf8(f.readAll()), en);
        deid::applyToReport(r, deid::find(r.source, en));
        if (qEnvironmentVariableIsSet("BTR_PRINT"))
            for (const Sentence& s : r.sentences)
                qInfo("%s [%s] %s", qPrintable(s.id), qPrintable(sectionKey(s.section)), qPrintable(s.outbound));
        int findings = 0, impression = 0;
        for (const Sentence& s : r.sentences) {
            findings += s.section == Section::Findings;
            impression += s.section == Section::Impression;
            for (const QString& id : {QStringLiteral("Demo Person"), QStringLiteral("0000000"), QStringLiteral("01/01/1900"),
                                      QStringLiteral("000123"), QStringLiteral("Jane Roe"), QStringLiteral("Alan Example"),
                                      QStringLiteral("13/12/2026")})
                QVERIFY2(!s.outbound.contains(id), qPrintable(s.outbound));
            for (const guard::Citation& c : guard::citations(s.outbound, en)) {
                QVERIFY(c.series);
                const Series* series = phantom.seriesByNumber(*c.series);
                QVERIFY2(series, qPrintable(s.text));
                if (c.imageFrom) QVERIFY(series->indexOf(*c.imageFrom) >= 0);
                if (c.imageTo) QVERIFY(series->indexOf(*c.imageTo) >= 0);
            }
        }
        QCOMPARE(findings, 8);
        QCOMPARE(impression, 3);
    }


    // ── the structure check run before GDCM ──

    void phantomFilesFit() {
        int files = 0;
        for (QDirIterator it(phantomDir, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
            const QString f = it.next();
            QString why;
            QVERIFY2(dicom::structureFitsFile(f, &why), qPrintable(f + QStringLiteral(": ") + why));
            ++files;
        }
        QVERIFY(files > 80);
    }

    void lengthPastTheEndIsRefused() {
        using namespace structure;
        QByteArray f = meta(kExplicit) + shortElement(0x0010, 0x0010, "PN", "Demo^Person ");
        QVERIFY(dicom::structureFits(f));
        // An OB element declaring 3.7 GB in a file of a few hundred bytes: what GDCM would allocate.
        f += tag(0x0009, 0x0010) + QByteArray("OB\0\0", 4) + le32(0xE00DFFFE) + QByteArray(16, 'x');
        QString why;
        QVERIFY(!dicom::structureFits(f, &why));
        QVERIFY2(why.startsWith(QStringLiteral("damaged DICOM file")), qPrintable(why));
        QVERIFY2(why.contains(QStringLiteral("(0009,0010)")), qPrintable(why));
    }

    void unclosedSequenceIsRefused() {
        using namespace structure;
        const QByteArray open = meta(kExplicit) + tag(0x0008, 0x1140) + QByteArray("SQ\0\0", 4) + le32(0xFFFFFFFF) +
                                tag(0xFFFE, 0xE000) + le32(0xFFFFFFFF) + shortElement(0x0008, 0x1150, "UI", "1.2");
        QVERIFY(!dicom::structureFits(open));
        const QByteArray closed = open + tag(0xFFFE, 0xE00D) + le32(0) + tag(0xFFFE, 0xE0DD) + le32(0);
        QString why;
        QVERIFY2(dicom::structureFits(closed, &why), qPrintable(why));
    }

    void deepNestingIsRefused() {
        using namespace structure;
        auto nested = [](int depth) {
            QByteArray body = shortElement(0x0008, 0x0100, "SH", "X ");
            for (int i = 0; i < depth; ++i)
                body = tag(0x0040, 0xA730) + QByteArray("SQ\0\0", 4) + le32(0xFFFFFFFF) + tag(0xFFFE, 0xE000) +
                       le32(0xFFFFFFFF) + body + tag(0xFFFE, 0xE00D) + le32(0) + tag(0xFFFE, 0xE0DD) + le32(0);
            return meta(kExplicit) + body;
        };
        QString why;
        QVERIFY2(dicom::structureFits(nested(8), &why), qPrintable(why));
        QVERIFY(!dicom::structureFits(nested(dicom::kMaxDepth + 2), &why));
    }

    void deflateBombIsRefused() {
        using namespace structure;
        // 200 MB of one element, deflated to a few hundred KB. qCompress writes a size, a zlib header
        // and a trailer around raw deflate data; the data set wants the raw stream.
        const qsizetype size = qsizetype(200) << 20;
        QByteArray dataSet = tag(0x0009, 0x1010) + QByteArray("OB\0\0", 4) + le32(quint32(size));
        dataSet += QByteArray(size, '\0');
        const QByteArray z = qCompress(dataSet, 9);
        const QByteArray raw = z.mid(4 + 2, z.size() - 4 - 2 - 4);
        dataSet = {};
        const QByteArray bomb = meta("1.2.840.10008.1.2.1.99") + raw;
        QVERIFY(bomb.size() < (2 << 20));
        QString why;
        QVERIFY(!dicom::structureFits(bomb, &why));
        QVERIFY2(why.contains(QStringLiteral("inflates past")), qPrintable(why));
    }

    void rawDataSetsAndGarbage() {
        using namespace structure;
        // No preamble: a raw explicit data set is read as one.
        QVERIFY(dicom::structureFits(shortElement(0x0008, 0x0060, "CS", "CT")));
        QString why;
        QVERIFY(!dicom::structureFits(QByteArray("not a dicom file at all, just some text\n"), &why));
        QCOMPARE(why, QStringLiteral("not a DICOM file"));
        QVERIFY(!dicom::structureFitsFile(tmp.filePath(QStringLiteral("missing.dcm")), &why));
    }

    void fuzzFindingsAreRefusedQuickly() {
        // Inputs fuzz/fuzz_dicom found that each made GDCM allocate gigabytes before the check existed.
        const QDir dir(QStringLiteral(BTR_SOURCE_DIR "/fuzz/corpus/dicom-regressions"));
        const QStringList files = dir.entryList({QStringLiteral("*-declares-*")}, QDir::Files);
        QVERIFY(files.size() >= 2);
        for (const QString& name : files) {
            QFile f(dir.filePath(name));
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QByteArray bytes = f.readAll().mid(1);  // the first byte is the fuzzer's file-kind selector
            QElapsedTimer t;
            t.start();
            QString why;
            QVERIFY2(!dicom::structureFits(bytes, &why), qPrintable(name));
            QVERIFY(t.elapsed() < 1000);
        }
    }

    void throwingFileIsRefused() {
        // fuzz/fuzz_dicom found it: an otherwise well-formed file whose Samples per Pixel is 13. GDCM
        // asserts on that (an abort in a debug build, an uncaught exception in a release one), which
        // ended the process. The check refuses it first, and the study skips the file with the reason.
        QFile f(QStringLiteral(BTR_SOURCE_DIR "/fuzz/corpus/dicom-regressions/image-samples-per-pixel-13.bin"));
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray bytes = f.readAll().mid(1);  // the first byte is the fuzzer's file-kind selector
        QString why;
        QVERIFY(!dicom::structureFits(bytes, &why));
        QCOMPARE(why, QStringLiteral("damaged DICOM file: Samples per Pixel is 13; DICOM allows 1, 3 or 4"));
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile out(dir.filePath(QStringLiteral("image.dcm")));
        QVERIFY(out.open(QIODevice::WriteOnly));
        out.write(bytes);
        out.close();
        const Study s = loadStudy(dir.path());
        QVERIFY(s.series.isEmpty());
        QCOMPARE(s.skipped.size(), 1);
        QVERIFY2(s.skipped.first().reason.contains(QLatin1String("Samples per Pixel is 13")), qPrintable(s.skipped.first().reason));
    }

    void unknownVrsAreReadAsGdcmReadsThem() {
        // GDCM reads a printable VR it does not know as UN: two reserved bytes, then a 32-bit length.
        // Explicit VR little endian: Specific Character Set, then Instance Number with the VR "HS".
        auto dataSet = [](quint32 length, int valueBytes) {
            QByteArray d(128, '\0');
            d.append("DICM");
            auto put16 = [&](quint16 v) { d.append(char(v & 0xFF)).append(char(v >> 8)); };
            put16(0x0002), put16(0x0010), d.append("UI"), put16(20), d.append("1.2.840.10008.1.2.1", 20);
            put16(0x0008), put16(0x0005), d.append("CS"), put16(10), d.append("ISO_IR 100");
            put16(0x0020), put16(0x0013), d.append("HS"), put16(0);
            put16(quint16(length & 0xFFFF)), put16(quint16(length >> 16));
            d.append(QByteArray(valueBytes, '1'));
            return d;
        };
        QString why;
        QVERIFY2(dicom::structureFits(dataSet(4, 4), &why), qPrintable(why));
        QVERIFY(!dicom::structureFits(dataSet(0xFFFE3931u, 4), &why));
        QVERIFY2(why.contains(QLatin1String("(0020,0013)")), qPrintable(why));
    }

    void samplesPerPixelIsChecked_data() {
        QTest::addColumn<int>("samples");
        QTest::addColumn<bool>("fits");
        for (int v : {0, 2, 5, 13, 65535}) QTest::addRow("%d", v) << v << false;
        for (int v : {1, 3, 4}) QTest::addRow("%d", v) << v << true;
    }

    void samplesPerPixelIsChecked() {
        // A raw explicit-VR little-endian data set: Samples per Pixel, then a short Rows.
        QFETCH(int, samples);
        QFETCH(bool, fits);
        QByteArray d;
        auto put16 = [&](quint16 v) { d.append(char(v & 0xFF)).append(char(v >> 8)); };
        put16(0x0028), put16(0x0002), d.append("US"), put16(2), put16(quint16(samples));
        put16(0x0028), put16(0x0010), d.append("US"), put16(2), put16(16);
        QCOMPARE(dicom::structureFits(d), fits);
    }

    void cleanupTestCase() {
        QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)).removeRecursively();
    }

    void phantomIsTheSameEveryRun() {
        const QString again = path(QStringLiteral("again"));
        QString error;
        QVERIFY(phantom::write(again, &error));
        for (const QString& rel : {QStringLiteral("DICOM/SE2/IM0014"), QStringLiteral("DICOM/SE3/IM0030"), QStringLiteral("DICOMDIR")}) {
            QFile a(QDir(phantomDir).filePath(rel)), b(QDir(again).filePath(rel));
            QVERIFY(a.open(QIODevice::ReadOnly) && b.open(QIODevice::ReadOnly));
            QVERIFY2(a.readAll() == b.readAll(), qPrintable(rel));
        }
    }
};

QTEST_GUILESS_MAIN(TestStudy)
#include "tst_study.moc"
