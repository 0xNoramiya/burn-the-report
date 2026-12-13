// SPDX-License-Identifier: MIT
// Runs a fuzz target without libFuzzer, so every compiler and every CI runner exercises it: each
// seed as it is, then a fixed number of deterministic mutations of the seeds (bit flips, bytes set
// to 0x00 or 0xFF, truncation, insertion, duplicated runs, 16- and 32-bit length fields set to
// extremes). A crash fails the test; the seed and the step print first so it can be replayed.
//
//   driver [--runs N] [--seed S] [--timeout-ms T] [--phantom] [--write-seeds DIR] FILE_OR_DIR...
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <cstdio>
#include <random>

#ifdef BTR_FUZZ_PHANTOM
#include "study/phantom.h"
#endif

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size);

namespace {

QByteArray mutate(QByteArray b, std::mt19937& rng) {
    auto pick = [&rng](qsizetype n) { return n <= 0 ? qsizetype(0) : qsizetype(rng() % quint64(n)); };
    const int count = 1 + int(rng() % 8);
    for (int i = 0; i < count; ++i) {
        switch (rng() % 8) {
        case 0:
            if (!b.isEmpty()) b[pick(b.size())] ^= char(1 << (rng() % 8));
            break;
        case 1:
            if (!b.isEmpty()) b[pick(b.size())] = (rng() & 1) ? char(0) : char(0xFF);
            break;
        case 2:
            b.truncate(pick(b.size() + 1));
            break;
        case 3: {
            QByteArray junk(1 + pick(16), Qt::Uninitialized);
            for (char& c : junk) c = char(rng());
            b.insert(pick(b.size() + 1), junk);
            break;
        }
        case 4:
            if (b.size() > 2) {
                const qsizetype at = pick(b.size() - 1), len = 1 + pick(qMin<qsizetype>(64, b.size() - at));
                b.insert(pick(b.size() + 1), b.mid(at, len));
            }
            break;
        case 5:
            if (b.size() >= 4) {
                static const quint32 extremes[] = {0, 1, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0xFFFF, 0x10000};
                const quint32 v = extremes[rng() % 7];
                memcpy(b.data() + pick(b.size() - 3), &v, 4);
            }
            break;
        case 6:
            if (b.size() >= 2) {
                const quint16 v = (rng() & 1) ? 0xFFFF : quint16(rng());
                memcpy(b.data() + pick(b.size() - 1), &v, 2);
            }
            break;
        case 7:
            if (!b.isEmpty()) b[pick(b.size())] = char(rng());
            break;
        }
    }
    return b;
}

void addSeed(QList<QByteArray>& seeds, const QString& path) {
    QFile f(path);
    if (f.open(QIODevice::ReadOnly)) seeds << f.readAll();
}

}  // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    QStringList args = app.arguments().mid(1);
    int runs = 1000;
    qint64 timeoutMs = 2000;
    quint32 seed = 20261213;
    bool phantom = false;
    QString writeSeeds;
    QList<QByteArray> seeds;
    for (int i = 0; i < args.size(); ++i) {
        const QString& a = args.at(i);
        if (a == QLatin1String("--runs") && i + 1 < args.size()) runs = args.at(++i).toInt();
        else if (a == QLatin1String("--seed") && i + 1 < args.size()) seed = args.at(++i).toUInt();
        else if (a == QLatin1String("--timeout-ms") && i + 1 < args.size()) timeoutMs = args.at(++i).toLongLong();
        else if (a == QLatin1String("--phantom")) phantom = true;
        else if (a == QLatin1String("--write-seeds") && i + 1 < args.size()) writeSeeds = args.at(++i);
        else if (QFileInfo(a).isDir())
            for (QDirIterator it(a, QDir::Files); it.hasNext();) addSeed(seeds, it.next());
        else
            addSeed(seeds, a);
    }
    QTemporaryDir tmp;
    if (phantom) {
#ifdef BTR_FUZZ_PHANTOM
        // The phantom's DICOMDIR and two images, each behind the byte that presents it as a lone
        // file (0) or as the DICOMDIR (1).
        QString error;
        if (!btr::phantom::write(tmp.path(), &error)) {
            std::fprintf(stderr, "phantom: %s\n", qPrintable(error));
            return 2;
        }
        QStringList files;
        for (QDirIterator it(tmp.path(), QDir::Files, QDirIterator::Subdirectories); it.hasNext();) files << it.next();
        files.sort();
        for (const QString& f : std::as_const(files)) {
            const bool dicomdir = f.endsWith(QLatin1String("DICOMDIR"));
            if (!dicomdir && seeds.size() >= 3) continue;
            QFile in(f);
            if (in.open(QIODevice::ReadOnly)) seeds << QByteArray(1, dicomdir ? '\1' : '\0') + in.readAll();
        }
#else
        std::fprintf(stderr, "--phantom: this driver was built without the study library\n");
        return 2;
#endif
    }
    if (!writeSeeds.isEmpty()) {
        QDir().mkpath(writeSeeds);
        for (int i = 0; i < seeds.size(); ++i) {
            QFile out(QDir(writeSeeds).filePath(QStringLiteral("seed-%1").arg(i)));
            if (out.open(QIODevice::WriteOnly)) out.write(seeds.at(i));
        }
        return 0;
    }
    if (seeds.isEmpty()) seeds << QByteArray();
    for (const QByteArray& s : std::as_const(seeds))
        LLVMFuzzerTestOneInput(reinterpret_cast<const uint8_t*>(s.constData()), size_t(s.size()));
    std::mt19937 rng(seed);
    int slow = 0;
    for (int i = 0; i < runs; ++i) {
        const QByteArray input = mutate(seeds.at(qsizetype(rng() % quint64(seeds.size()))), rng);
        QElapsedTimer t;
        t.start();
        LLVMFuzzerTestOneInput(reinterpret_cast<const uint8_t*>(input.constData()), size_t(input.size()));
        // An input that takes this long is a finding too (a hang, or worse than linear time): it is
        // kept for replay and fails the run.
        if (t.elapsed() > timeoutMs) {
            const QString name = QStringLiteral("slow-%1-%2.bin").arg(seed).arg(i);
            QFile out(name);
            if (out.open(QIODevice::WriteOnly)) out.write(input);
            std::fprintf(stderr, "step %d: %lld ms on %lld bytes, saved as %s\n", i, t.elapsed(), qlonglong(input.size()), qPrintable(name));
            ++slow;
        }
    }
    if (slow) return 1;
    std::printf("%s: %d seeds, %d mutations (seed %u): no crash\n", argv[0], int(seeds.size()), runs, seed);
    return 0;
}
