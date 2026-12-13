// SPDX-License-Identifier: MIT
#include "languagepack.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>

namespace btr {

QString sectionKey(Section s) {
    switch (s) {
        case Section::Preamble: return QStringLiteral("preamble");
        case Section::History: return QStringLiteral("history");
        case Section::Technique: return QStringLiteral("technique");
        case Section::Comparison: return QStringLiteral("comparison");
        case Section::Findings: return QStringLiteral("findings");
        case Section::Impression: return QStringLiteral("impression");
        case Section::Signoff: return QStringLiteral("signoff");
    }
    return {};
}

namespace {

QStringList list(const QJsonValue& v) {
    QStringList out;
    for (const QJsonValue& e : v.toArray()) {
        const QString s = e.toString().trimmed().toLower();
        if (!s.isEmpty() && !out.contains(s)) out.append(s);
    }
    std::stable_sort(out.begin(), out.end(), [](const QString& a, const QString& b) { return a.size() > b.size(); });
    return out;
}

}  // namespace

LanguagePack LanguagePack::fromJson(const QByteArray& json, QString* error) {
    QJsonParseError pe{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    auto fail = [&](const QString& why) {
        if (error) *error = why;
        return LanguagePack{};
    };
    if (pe.error != QJsonParseError::NoError) return fail(pe.errorString());
    const QJsonObject o = doc.object();
    LanguagePack p;
    p.lang = o.value("lang").toString().trimmed();
    p.name = o.value("name").toString(p.lang);
    if (p.lang.isEmpty()) return fail(QStringLiteral("missing \"lang\""));

    const QJsonObject sections = o.value("sections").toObject();
    const std::pair<Section, const char*> keys[] = {{Section::History, "history"},
                                                    {Section::Technique, "technique"},
                                                    {Section::Comparison, "comparison"},
                                                    {Section::Findings, "findings"},
                                                    {Section::Impression, "impression"},
                                                    {Section::Signoff, "signoff"}};
    for (const auto& [s, k] : keys) p.sectionHeaders.insert(s, list(sections.value(QLatin1String(k))));
    if (p.sectionHeaders.value(Section::Findings).isEmpty() || p.sectionHeaders.value(Section::Impression).isEmpty())
        return fail(QCoreApplication::translate("btr::lang", "a pack needs headers for findings and impression"));

    const QJsonObject sentence = o.value("sentence").toObject();
    p.abbreviations = list(sentence.value("abbreviations"));
    p.enumerator = QRegularExpression(
        sentence.value("enumerator").toString(QStringLiteral("^\\s*(?:\\(?\\d{1,2}[.)]|[-*])\\s+")),
        QRegularExpression::UseUnicodePropertiesOption);
    if (!p.enumerator.isValid()) return fail(QCoreApplication::translate("btr::lang", "invalid enumerator pattern"));

    const QJsonObject neg = o.value("negation").toObject();
    p.negationPre = list(neg.value("pre"));
    p.negationPost = list(neg.value("post"));
    p.negationTerminators = list(neg.value("terminators"));
    p.negationPseudo = list(neg.value("pseudo"));
    p.normalWords = list(neg.value("normal"));
    if (p.negationPre.isEmpty() && p.negationPost.isEmpty()) return fail(QCoreApplication::translate("btr::lang", "no negation cues"));

    for (const QString& w : list(o.value("stopwords"))) p.stopwords.insert(w);
    const QJsonObject nw = o.value("numberWords").toObject();
    for (auto it = nw.begin(); it != nw.end(); ++it) p.numberWords.insert(it.key().toLower(), it.value().toDouble());

    const QJsonObject lat = o.value("laterality").toObject();
    p.laterality.insert(Side::Right, list(lat.value("right")));
    p.laterality.insert(Side::Left, list(lat.value("left")));
    p.laterality.insert(Side::Bilateral, list(lat.value("bilateral")));
    p.units = list(o.value("units"));

    const QJsonObject cit = o.value("citation").toObject();
    p.seriesLabels = list(cit.value("series"));
    p.imageLabels = list(cit.value("image"));

    const QJsonObject pat = o.value("patient").toObject();
    p.advice = list(pat.value("advice"));
    p.prognosis = list(pat.value("prognosis"));
    p.medication = list(pat.value("medication"));
    p.dosing = list(pat.value("dosing"));
    p.patientFooter = pat.value("footer").toString().trimmed();
    if (p.patientFooter.isEmpty()) return fail(QStringLiteral("missing patient.footer"));

    const QJsonObject ids = o.value("identifiers").toObject();
    for (auto it = ids.begin(); it != ids.end(); ++it) p.identifiers.insert(it.key(), list(it.value()));
    p.months = list(o.value("months"));
    p.locationNotSpecified =
        o.value("ui").toObject().value("locationNotSpecified").toString(QCoreApplication::translate("btr::lang", "Location not specified"));
    p.exportLabels = o.value("export").toObject();
    p.ocrLanguage = o.value("ocr").toString();
    for (const QJsonValue& v : o.value("instructionCues").toArray()) {
        QRegularExpression cue(v.toString(), QRegularExpression::UseUnicodePropertiesOption);
        if (!cue.isValid()) return fail(QCoreApplication::translate("btr::lang", "instructionCues: %1: %2").arg(v.toString(), cue.errorString()));
        p.instructionCues << cue;
    }
    return p;
}

LanguagePack LanguagePack::fromFile(const QString& path, QString* error) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = f.errorString();
        return {};
    }
    return fromJson(f.readAll(), error);
}

PackRegistry::PackRegistry(const QString& userDir) {
    const QStringList builtIn = QDir(QStringLiteral(":/btr/lang")).entryList({QStringLiteral("*.json")}, QDir::Files);
    for (const QString& f : builtIn) addFile(QStringLiteral(":/btr/lang/") + f);
    if (!userDir.isEmpty())
        for (const QString& f : QDir(userDir).entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name))
            addFile(QDir(userDir).filePath(f));
}

void PackRegistry::addFile(const QString& path) {
    QString error;
    LanguagePack p = LanguagePack::fromFile(path, &error);
    if (!p.isValid()) {
        errors_.append(QStringLiteral("%1: %2").arg(path, error));
        return;
    }
    packs_.insert(p.lang, std::move(p));
}

const LanguagePack* PackRegistry::pack(const QString& lang) const {
    auto it = packs_.constFind(lang);
    return it == packs_.constEnd() ? nullptr : &it.value();
}

QStringList PackRegistry::languages() const {
    QStringList l = packs_.keys();
    l.sort();
    return l;
}

const LanguagePack& PackRegistry::english() {
    static const LanguagePack en = [] {
        QString error;
        LanguagePack p = LanguagePack::fromFile(QStringLiteral(":/btr/lang/en.json"), &error);
        if (!p.isValid()) qFatal("built-in English pack: %s", qPrintable(error));
        return p;
    }();
    return en;
}

}  // namespace btr
