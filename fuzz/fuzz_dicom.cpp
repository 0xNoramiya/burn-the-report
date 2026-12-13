// SPDX-License-Identifier: MIT
// The DICOM import on any bytes: the first byte picks how the file is presented (a lone file, a
// DICOMDIR, a .zip), the rest is the file. The study loads or reports what it skipped; every image
// it keeps decodes or fails with a reason.
#include <cstdlib>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include "imaging/decode.h"
#include "lang/languagepack.h"
#include "study/seriesindex.h"
#include "study/study.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    using namespace btr;
    if (size < 1) return 0;
    static const char* names[] = {"image.dcm", "DICOMDIR", "study.zip", "IM0001"};
    QTemporaryDir dir;
    if (!dir.isValid()) return 0;
    {
        QFile f(dir.filePath(QLatin1String(names[data[0] % 4])));
        if (!f.open(QIODevice::WriteOnly)) return 0;
        f.write(reinterpret_cast<const char*>(data + 1), qint64(size - 1));
    }
    const Study s = loadStudy(dir.path());
    Decoder decoder(2);
    for (const Series& series : s.series) {
        for (const Image& image : series.images) {
            QString error;
            const Pixels p = decoder.decode(image, &error);
            if (!p.isNull() && qsizetype(p.width) * p.height > p.values.size()) std::abort();
        }
    }
    (void)seriesIndex(s, PackRegistry::english());
    (void)seriesInfo(s);
    return 0;
}
