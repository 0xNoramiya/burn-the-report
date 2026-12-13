// SPDX-License-Identifier: MIT
#include "summary.h"

#include <QCoreApplication>
#include <QFile>
#include <QFontMetricsF>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QTextLayout>
#include <functional>

namespace btr::exporting {

namespace {

constexpr double kMargin = 54;  // points
constexpr int kResolution = 144;

/// Flows text and images down A4 pages; calls `pageEnd(page)` as each page is finished, so the
/// footer goes on every page.
class Flow {
public:
    Flow(QPdfWriter& pdf, QPainter& p, std::function<void(int)> pageEnd)
        : pdf_(pdf), p_(p), pageEnd_(std::move(pageEnd)) {
        scale_ = kResolution / 72.0;
        page_ = QRectF(0, 0, p.device()->width(), p.device()->height());
        body_ = page_.adjusted(pt(kMargin), pt(kMargin), -pt(kMargin), -pt(kMargin + 34));
        y_ = body_.top();
    }
    [[nodiscard]] double pt(double v) const { return v * scale_; }
    [[nodiscard]] int page() const { return page_n_; }
    [[nodiscard]] QRectF body() const { return body_; }
    [[nodiscard]] QRectF pageRect() const { return page_; }

    void newPage() {
        pageEnd_(page_n_);
        pdf_.newPage();
        ++page_n_;
        y_ = body_.top();
    }
    void finish() { pageEnd_(page_n_); }
    void ensure(double h) {
        if (y_ + h > body_.bottom() && y_ > body_.top()) newPage();
    }
    void space(double v) { y_ += pt(v); }

    void text(const QString& t, const QFont& font, const QColor& color, double indent = 0, double after = 4) {
        QTextLayout layout(t, font, p_.device());
        QTextOption opt;
        opt.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        layout.setTextOption(opt);
        layout.beginLayout();
        double h = 0;
        QList<QTextLine> lines;
        for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine()) {
            line.setLineWidth(body_.width() - pt(indent));
            line.setPosition(QPointF(0, h));
            h += line.height();
            lines << line;
        }
        layout.endLayout();
        if (h < body_.height() / 3) ensure(h);  // short paragraphs stay together
        p_.setPen(color);
        for (const QTextLine& line : std::as_const(lines)) {
            if (y_ + line.height() > body_.bottom()) newPage();
            line.draw(&p_, QPointF(body_.left() + pt(indent), y_ - line.y()));
            y_ += line.height();
        }
        y_ += pt(after);
    }

    void rule() {
        ensure(pt(10));
        p_.setPen(QPen(QColor(0xCC, 0xCC, 0xCC), pt(0.6)));
        p_.drawLine(QPointF(body_.left(), y_), QPointF(body_.right(), y_));
        y_ += pt(10);
    }

    void image(const KeyImage& k, double maxSide, const QFont& captionFont) {
        if (k.image.isNull()) return;
        const QSizeF size = QSizeF(k.image.size()).scaled(QSizeF(pt(maxSide), pt(maxSide)), Qt::KeepAspectRatio);
        ensure(size.height() + pt(12));
        const QRectF target(body_.left() + pt(12), y_, size.width(), size.height());
        p_.fillRect(target, Qt::black);
        p_.drawImage(target, k.image);
        p_.setFont(captionFont);
        const QFontMetricsF fm(captionFont, p_.device());
        const QRectF badge(target.left() + pt(4), target.top() + pt(4), fm.horizontalAdvance(k.label) + pt(10),
                           fm.height() + pt(4));
        p_.fillRect(badge, QColor(0, 0, 0, 180));
        p_.setPen(Qt::white);
        p_.drawText(badge, Qt::AlignCenter, k.label);
        y_ += size.height() + pt(10);
    }

private:
    QPdfWriter& pdf_;
    QPainter& p_;
    std::function<void(int)> pageEnd_;
    QRectF page_, body_;
    double scale_ = 1, y_ = 0;
    int page_n_ = 1;
};

/// Lays the summary out; returns the number of pages.
int layOut(const Summary& s, const QString& path, int totalPages, QString* error) {
    QPdfWriter pdf(path);
    pdf.setPageSize(QPageSize(QPageSize::A4));
    pdf.setPageMargins(QMarginsF(0, 0, 0, 0));
    pdf.setResolution(kResolution);
    pdf.setTitle(s.labels.title);
    pdf.setCreator(QStringLiteral("Burn the Report"));
    QPainter p;
    if (!p.begin(&pdf)) {
        if (error) *error = QCoreApplication::translate("btr::export", "Cannot write %1.").arg(path);
        return 0;
    }
    QFont small(QStringLiteral("Helvetica"));
    small.setPointSizeF(8);
    Flow* self = nullptr;
    Flow flow(pdf, p, [&](int page) {
        const QRectF body = self->body();
        const QRectF r(body.left(), self->pageRect().bottom() - self->pt(kMargin + 26), body.width(), self->pt(26));
        p.save();
        p.setFont(small);
        p.setPen(QPen(QColor(0x88, 0x88, 0x88), self->pt(0.5)));
        p.drawLine(r.topLeft(), r.topRight());
        p.setPen(QColor(0x44, 0x44, 0x44));
        const QRectF inner = r.adjusted(0, self->pt(5), 0, 0);
        const QString number = s.labels.page.arg(page).arg(std::max(totalPages, page));
        const double numberWidth = QFontMetricsF(small, p.device()).horizontalAdvance(number) + self->pt(12);
        p.drawText(inner.adjusted(0, 0, -numberWidth, 0), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, s.footer);
        p.drawText(inner, Qt::AlignRight | Qt::AlignTop, number);
        p.restore();
    });
    self = &flow;

    QFont h1(QStringLiteral("Helvetica"));
    h1.setPointSizeF(18);
    h1.setBold(true);
    QFont h2(QStringLiteral("Helvetica"));
    h2.setPointSizeF(12);
    h2.setBold(true);
    QFont body(QStringLiteral("Helvetica"));
    body.setPointSizeF(10);
    QFont bold = body;
    bold.setBold(true);
    QFont quote(QStringLiteral("Times"));
    quote.setPointSizeF(10.5);
    quote.setItalic(true);
    const QColor ink(0x11, 0x11, 0x11), muted(0x55, 0x55, 0x55), accent(0x0B, 0x5C, 0x3A);

    flow.text(s.labels.title, h1, ink, 0, 3);
    if (!s.audienceLine.isEmpty()) flow.text(s.audienceLine, body, muted, 0, 1);
    if (!s.studyLine.isEmpty()) flow.text(s.studyLine, body, muted, 0, 1);
    flow.text(s.generated.toString(QStringLiteral("yyyy-MM-dd HH:mm")), small, muted, 0, 6);
    flow.text(s.guardLine, bold, accent, 0, 6);
    flow.rule();

    auto section = [&](const QString& heading, const QList<Item>& items, bool images) {
        if (items.isEmpty()) return;
        flow.space(2);
        flow.text(heading, h2, ink, 0, 6);
        for (const Item& it : items) {
            flow.text(it.title, bold, ink, 0, 1);
            flow.text(QStringLiteral("“%1”").arg(it.quote), quote, ink, 12, 1);
            QStringList meta{s.labels.sentence + QLatin1Char(' ') + it.sentence};
            if (!it.place.isEmpty()) meta << it.place;
            if (!it.window.isEmpty()) meta << it.window;
            flow.text(meta.join(QStringLiteral(" · ")), small, muted, 12, 3);
            for (const QString& e : it.explainers) flow.text(e, body, ink, 12, 3);
            if (images && it.image >= 0 && it.image < s.images.size()) flow.image(s.images.at(it.image), 200, small);
            flow.space(5);
        }
    };
    section(s.labels.impression, s.impression, true);
    section(s.labels.findings, s.findings, true);
    section(s.labels.recommendations, s.recommendations, false);
    section(s.labels.negatives, s.negatives, false);
    section(s.labels.other, s.other, false);
    if (!s.patientClosing.isEmpty()) {
        flow.rule();
        flow.text(s.patientClosing, bold, ink, 0, 4);
    }
    flow.finish();
    const int pages = flow.page();
    p.end();
    return pages;
}

}  // namespace

bool writePdf(const Summary& s, const QString& path, QString* error) {
    // First pass counts the pages, so every footer can say "Page n of N".
    const QString counting = path + QStringLiteral(".part");
    const int pages = layOut(s, counting, 0, error);
    QFile::remove(counting);
    if (pages == 0) return false;
    return layOut(s, path, pages, error) == pages;
}

}  // namespace btr::exporting
