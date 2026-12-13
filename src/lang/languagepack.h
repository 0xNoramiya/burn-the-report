// SPDX-License-Identifier: MIT
// Language packs: every language-specific rule the app applies, loaded from a JSON file.
#pragma once

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QStringList>

namespace btr {

/// Signoff: "Dictated by:", "Electronically signed by" lines that close the report.
enum class Section { Preamble, History, Technique, Comparison, Findings, Impression, Signoff };
QString sectionKey(Section s);

enum class Side { Right, Left, Bilateral };

/// One language's rules. Every list is lower case and sorted longest first, so a longer phrase wins
/// over a shorter one that starts it ("no evidence of" before "no").
struct LanguagePack {
    QString lang, name;
    QHash<Section, QStringList> sectionHeaders;
    QStringList abbreviations;
    QRegularExpression enumerator;
    QStringList negationPre, negationPost, negationTerminators, negationPseudo;
    /// Words that state something is normal ("preserved", "none"): a pertinent negative may quote
    /// them though they negate nothing.
    QStringList normalWords;
    QSet<QString> stopwords;              // function words: not "content" for the polarity check
    QHash<QString, double> numberWords;   // "two" -> 2: numbers written out still count as numbers
    QHash<Side, QStringList> laterality;
    QStringList units;
    QStringList seriesLabels, imageLabels;
    QStringList advice, prognosis, medication, dosing;
    QString patientFooter;
    QHash<QString, QStringList> identifiers;  // name, honorifics, mrn, accession, ... (see en.json)
    QStringList months;
    QString locationNotSpecified;
    QJsonObject exportLabels;  // headings of a patient export in this language (see en.json "export")
    QString ocrLanguage;       // Tesseract's code for this language
    /// Patterns that mark a sentence as an instruction to a model, matched against
    /// foldForInstructions() text (report/instructions.h).
    QList<QRegularExpression> instructionCues;

    [[nodiscard]] bool isValid() const { return !lang.isEmpty(); }

    /// Parses a pack. On failure returns an invalid pack and sets `error`.
    static LanguagePack fromJson(const QByteArray& json, QString* error = nullptr);
    static LanguagePack fromFile(const QString& path, QString* error = nullptr);
};

/// The packs that are installed: the built-in ones (compiled in as resources) plus every `*.json`
/// in the user's pack folder. Adding a language means adding a file; no code changes.
class PackRegistry {
public:
    /// Loads the built-in packs and, when `userDir` is set, the packs in it. A user pack with the
    /// same `lang` as a built-in one replaces it.
    explicit PackRegistry(const QString& userDir = {});
    void addFile(const QString& path);
    [[nodiscard]] const LanguagePack* pack(const QString& lang) const;
    [[nodiscard]] QStringList languages() const;  // sorted
    [[nodiscard]] QStringList errors() const { return errors_; }

    /// The built-in English pack.
    static const LanguagePack& english();

private:
    QHash<QString, LanguagePack> packs_;
    QStringList errors_;
};

}  // namespace btr
