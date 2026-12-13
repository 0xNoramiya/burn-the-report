// SPDX-License-Identifier: MIT
// The report path on any bytes: transcription clean-up, sentence and section parsing, instruction
// detection, redaction, the outbound text and the message, citations and negation scope.
#include <cstdlib>
#include <QString>

#include "deid/redact.h"
#include "guard/guard.h"
#include "lang/languagepack.h"
#include "llm/payload.h"
#include "report/ingest.h"
#include "report/report.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    using namespace btr;
    const LanguagePack& en = PackRegistry::english();
    const QString text = ingest::normalizeTranscription(QString::fromUtf8(reinterpret_cast<const char*>(data), qsizetype(size)));
    Report r = Report::parse(text, en);
    // Every sentence lies inside the source, in order.
    qsizetype last = 0;
    for (const Sentence& s : r.sentences) {
        if (s.start < last || s.end < s.start || s.end > r.source.size()) std::abort();
        if (r.source.mid(s.start, s.end - s.start) != s.text) std::abort();
        last = s.end;
    }
    const QList<deid::Span> spans = deid::find(r.source, en);
    for (const deid::Span& sp : spans)
        if (sp.start < 0 || sp.end > r.source.size() || sp.end < sp.start) std::abort();
    (void)deid::apply(r.source, spans);
    llm::prepareOutbound(r, spans);
    (void)llm::reportMessage(r, {}, QStringLiteral("clinician"), QStringLiteral("en"));
    for (const Sentence& s : r.sentences) {
        (void)guard::citations(s.text, en);
        (void)guard::polarity(s.outbound, en);
    }
    (void)r.covered();
    return 0;
}
