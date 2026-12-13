// SPDX-License-Identifier: MIT
#include "seriesindex.h"

#include <QRegularExpression>
#include <algorithm>
#include <cmath>

#include "deid/redact.h"
#include "lang/languagepack.h"

namespace btr {

const QStringList& seriesIndexKeys() {
    // SeriesNumber, SeriesDescription, Modality, BodyPartExamined, the number of instances, the
    // instance number range, SliceThickness, ConvolutionKernel, ImageType. Nothing else.
    static const QStringList keys{QStringLiteral("series"),     QStringLiteral("description"),
                                  QStringLiteral("modality"),   QStringLiteral("bodyPart"),
                                  QStringLiteral("images"),     QStringLiteral("firstImage"),
                                  QStringLiteral("lastImage"),  QStringLiteral("sliceThicknessMm"),
                                  QStringLiteral("kernel"),     QStringLiteral("imageType")};
    return keys;
}

QString planeOf(const Series& series) {
    if (series.images.isEmpty() || !series.images.first().orientation) return {};
    const auto& o = *series.images.first().orientation;
    const double n[3] = {o[1] * o[5] - o[2] * o[4], o[2] * o[3] - o[0] * o[5], o[0] * o[4] - o[1] * o[3]};
    const double ax = std::abs(n[0]), ay = std::abs(n[1]), az = std::abs(n[2]);
    const double len = std::sqrt(ax * ax + ay * ay + az * az);
    if (len == 0) return {};
    if (az / len >= 0.8) return QStringLiteral("axial");
    if (ay / len >= 0.8) return QStringLiteral("coronal");
    if (ax / len >= 0.8) return QStringLiteral("sagittal");
    return QStringLiteral("oblique");
}

namespace {
QString clean(const QString& s, const LanguagePack& pack) {
    QString out = deid::apply(s, deid::find(s, pack));
    out.replace(QRegularExpression(QStringLiteral("[\\x00-\\x1f]")), QStringLiteral(" "));
    return out.simplified().left(64);
}
}  // namespace

QJsonArray seriesIndex(const Study& study, const LanguagePack& pack) {
    QJsonArray out;
    for (const Series& s : study.series) {
        if (s.images.isEmpty()) continue;
        QJsonObject e;
        e.insert(QStringLiteral("series"), s.number);
        if (!s.description.isEmpty()) e.insert(QStringLiteral("description"), clean(s.description, pack));
        if (!s.modality.isEmpty()) e.insert(QStringLiteral("modality"), clean(s.modality, pack).left(8));
        if (!s.bodyPart.isEmpty()) e.insert(QStringLiteral("bodyPart"), clean(s.bodyPart, pack));
        e.insert(QStringLiteral("images"), int(s.images.size()));
        // Lowest and highest number: images sorted by position need not be in number order.
        int lo = s.images.first().number, hi = lo;
        for (const Image& im : s.images) {
            lo = std::min(lo, im.number);
            hi = std::max(hi, im.number);
        }
        e.insert(QStringLiteral("firstImage"), lo);
        e.insert(QStringLiteral("lastImage"), hi);
        if (s.sliceThickness > 0) e.insert(QStringLiteral("sliceThicknessMm"), std::round(s.sliceThickness * 100) / 100);
        if (!s.kernel.isEmpty()) e.insert(QStringLiteral("kernel"), clean(s.kernel, pack));
        if (!s.imageType.isEmpty()) e.insert(QStringLiteral("imageType"), clean(s.imageType, pack));
        for (auto it = e.begin(); it != e.end(); ++it) Q_ASSERT(seriesIndexKeys().contains(it.key()));
        out.append(e);
    }
    return out;
}

QList<guard::SeriesInfo> seriesInfo(const Study& study) {
    QList<guard::SeriesInfo> out;
    for (const Series& s : study.series) {
        guard::SeriesInfo info;
        info.number = s.number;
        for (const Image& im : s.images) info.images.append(im.number);
        std::sort(info.images.begin(), info.images.end());
        if (!info.images.isEmpty()) {
            info.firstImage = info.images.first();
            info.lastImage = info.images.last();
        }
        out.append(info);
    }
    return out;
}

}  // namespace btr
