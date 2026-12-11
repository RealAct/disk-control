// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
#include "widgets.h"
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "theme.h"

#include <QApplication>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QSvgRenderer>
#include <QtMath>

QIcon tintedIcon(const QString &resource, const QColor &color)
{
    QIcon icon;
    QSvgRenderer r(resource);
    for (int s : {16, 20, 24, 32, 48}) {
        for (qreal dpr : {1.0, 2.0}) {
            QPixmap pm(QSize(s, s) * dpr);
            pm.setDevicePixelRatio(dpr);
            pm.fill(Qt::transparent);
            QPainter p(&pm);
            r.render(&p, QRectF(0, 0, s, s));
            p.setCompositionMode(QPainter::CompositionMode_SourceIn);
            p.fillRect(QRectF(0, 0, s, s), color);
            p.end();
            icon.addPixmap(pm);
        }
    }
    return icon;
}

QFont scaledFont(qreal factor, bool bold)
{
    QFont f = QApplication::font();
    if (f.pointSizeF() > 0)
        f.setPointSizeF(f.pointSizeF() * factor);
    else
        f.setPixelSize(qRound(f.pixelSize() * factor));
    f.setBold(bold);
    return f;
}

QLabel *makeLabel(const QString &text, qreal scale, bool bold, bool secondary)
{
    auto *l = new QLabel(text);
    l->setFont(scaledFont(scale, bold));
    if (secondary) {
        auto apply = [l] {
            QPalette pal = l->palette();
            pal.setColor(QPalette::WindowText, Theme::instance()->secondaryText());
            l->setPalette(pal);
        };
        apply();
        QObject::connect(Theme::instance(), &Theme::changed, l, apply);
    }
    return l;
}

// ---- Card -------------------------------------------------------------------

Card::Card(QWidget *parent)
    : QWidget(parent)
{
    connect(Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void Card::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const Theme *t = Theme::instance();
    p.setPen(QPen(t->cardBorder(), 1));
    p.setBrush(t->card());
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), Theme::Radius - 4, Theme::Radius - 4);
}

// ---- RingGauge --------------------------------------------------------------

RingGauge::RingGauge(QWidget *parent)
    : QWidget(parent)
{
    setMinimumSize(180, 180);
    m_anim.setDuration(450);
    m_anim.setEasingCurve(QEasingCurve::OutCubic);
    m_anim.setStartValue(0.0);
    m_anim.setEndValue(1.0);
    connect(&m_anim, &QVariantAnimation::valueChanged, this, qOverload<>(&QWidget::update));
    connect(Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void RingGauge::setSegments(const QVector<Segment> &segments, double used, const QColor &rest, const QString &caption)
{
    // Remember where the animation currently is, then glide to the new values.
    const double t = m_anim.state() == QAbstractAnimation::Running ? m_anim.currentValue().toDouble() : 1.0;
    QVector<Segment> from = segments;
    for (int i = 0; i < from.size(); ++i) {
        const double was = i < m_shown.size() ? m_shown.at(i).fraction : 0;
        const double target = i < m_segs.size() ? m_segs.at(i).fraction : 0;
        from[i].fraction = was + (target - was) * t;
    }
    m_shownUsed = m_shownUsed + (m_used - m_shownUsed) * t;
    m_shown = from;
    m_segs = segments;
    m_used = used;
    m_rest = rest;
    m_caption = caption;
    if (isVisible()) {
        m_anim.stop();
        m_anim.start();
    } else {
        m_shown = segments;
        m_shownUsed = used;
    }
    update();
}

void RingGauge::paintEvent(QPaintEvent *)
{
    const Theme *t = Theme::instance();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal side = qMin(width(), height());
    const qreal pen = side * 0.085;
    const QRectF r((width() - side) / 2 + pen / 2, (height() - side) / 2 + pen / 2, side - pen, side - pen);

    const double k = m_anim.state() == QAbstractAnimation::Running ? m_anim.currentValue().toDouble() : 1.0;
    auto lerp = [k](double a, double b) { return a + (b - a) * k; };

    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(t->track(), pen, Qt::SolidLine, Qt::FlatCap));
    p.drawEllipse(r);

    // Angles in 1/16 degree, clockwise from the top. The segments never run past the used part.
    const double used = qBound(0.0, lerp(m_shownUsed, m_used), 1.0);
    double at = 0;
    auto arc = [&](double from, double span, const QColor &c) {
        if (span <= 0)
            return;
        p.setPen(QPen(c, pen, Qt::SolidLine, Qt::FlatCap));
        p.drawArc(r, 90 * 16 - int(from * 360 * 16), -qMax(1, int(span * 360 * 16)));
    };
    // The rest of the used space first, underneath, so rounding never leaves a gap.
    arc(0, used, m_rest);
    for (int i = 0; i < m_segs.size(); ++i) {
        const double was = i < m_shown.size() ? m_shown.at(i).fraction : 0;
        double span = qMax(0.0, lerp(was, m_segs.at(i).fraction));
        if (m_segs.at(i).fraction > 0)
            span = qMax(span, 0.012); // anything found stays visible, if only as a sliver
        span = qMin(span, used - at);
        arc(at, span, m_segs.at(i).color);
        at += qMax(0.0, span);
    }

    // Centre text.
    p.setPen(t->text());
    QFont big = scaledFont(3.0, true);
    p.setFont(big);
    const QRectF inner = r.adjusted(pen, pen, -pen, -pen);
    QFontMetricsF fm(big);
    const QString pct = QString::number(qRound(m_used * 100)) + QLatin1Char('%');
    QRectF top = inner;
    top.setBottom(inner.center().y() + fm.height() * 0.3);
    p.drawText(top, Qt::AlignHCenter | Qt::AlignBottom, pct);

    QFont small = scaledFont(0.95);
    p.setFont(small);
    p.setPen(t->secondaryText());
    QRectF bottom = inner;
    bottom.setTop(top.bottom() + 2);
    p.drawText(bottom, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, m_caption);
}

// ---- HistoryGraph -----------------------------------------------------------

HistoryGraph::HistoryGraph(QWidget *parent)
    : QWidget(parent)
{
    setMinimumHeight(90);
    connect(Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void HistoryGraph::setSamples(const QVector<float> &samples, int capacity)
{
    m_samples = samples;
    m_capacity = qMax(2, capacity);
    update();
}

void HistoryGraph::paintEvent(QPaintEvent *)
{
    const Theme *t = Theme::instance();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(1, 4, -1, -1);

    // Gridlines at 25/50/75 %.
    p.setPen(QPen(t->track(), 1, Qt::DashLine));
    for (int i = 1; i < 4; ++i) {
        const qreal y = r.bottom() - r.height() * i / 4.0;
        p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
    }
    if (m_samples.size() < 2)
        return;

    const qreal step = r.width() / (m_capacity - 1);
    const qreal x0 = r.right() - step * (m_samples.size() - 1);
    QPainterPath line;
    for (int i = 0; i < m_samples.size(); ++i) {
        const QPointF pt(x0 + i * step, r.bottom() - r.height() * qBound(0.0f, m_samples[i], 1.0f));
        if (i == 0) line.moveTo(pt);
        else line.lineTo(pt);
    }
    QPainterPath area = line;
    area.lineTo(r.right(), r.bottom());
    area.lineTo(x0, r.bottom());
    area.closeSubpath();

    const QColor c = t->levelColor(m_samples.last());
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    QColor c1 = c, c2 = c;
    c1.setAlpha(90);
    c2.setAlpha(5);
    g.setColorAt(0, c1);
    g.setColorAt(1, c2);
    p.fillPath(area, g);
    p.setPen(QPen(c, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPath(line);
}

// ---- UsageBar ---------------------------------------------------------------

UsageBar::UsageBar(QWidget *parent)
    : QWidget(parent)
{
    setFixedHeight(8);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void UsageBar::setFraction(double f, const QColor &color)
{
    m_f = qBound(0.0, f, 1.0);
    m_color = color;
    update();
}

void UsageBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    const QRectF r = rect();
    const qreal rad = r.height() / 2;
    p.setBrush(Theme::instance()->track());
    p.drawRoundedRect(r, rad, rad);
    if (m_f > 0) {
        p.setBrush(m_color);
        p.drawRoundedRect(QRectF(r.left(), r.top(), qMax(r.height(), r.width() * m_f), r.height()), rad, rad);
    }
}

// ---- LegendRow --------------------------------------------------------------

LegendRow::LegendRow(const QString &label, QWidget *parent)
    : QWidget(parent)
    , m_label(label)
{
    connect(Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void LegendRow::setValue(const QString &value, const QColor &dot)
{
    m_value = value;
    m_dot = dot;
    update();
}

void LegendRow::setLabel(const QString &label)
{
    if (label == m_label)
        return;
    m_label = label;
    update();
}

QSize LegendRow::sizeHint() const
{
    return {200, fontMetrics().height() + 10};
}

QSize LegendRow::minimumSizeHint() const
{
    return {80, fontMetrics().height() + 4};
}

void LegendRow::paintEvent(QPaintEvent *)
{
    const Theme *t = Theme::instance();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal d = 10;
    p.setPen(Qt::NoPen);
    p.setBrush(m_dot);
    p.drawEllipse(QRectF(0, (height() - d) / 2, d, d));
    p.setPen(t->secondaryText());
    const QRect text = rect().adjusted(int(d) + 10, 0, 0, 0);
    p.drawText(text, Qt::AlignVCenter | Qt::AlignLeft, m_label);
    QFont f = font();
    f.setBold(true);
    p.setFont(f);
    p.setPen(t->text());
    p.drawText(text, Qt::AlignVCenter | Qt::AlignRight, m_value);
}

// ---- PillButton -------------------------------------------------------------

PillButton::PillButton(const QString &text, Kind kind, QWidget *parent)
    : QAbstractButton(parent)
    , m_kind(kind)
{
    setText(text);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    connect(Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

void PillButton::setBusy(bool busy)
{
    m_busy = busy;
    setEnabled(!busy);
    update();
}

QSize PillButton::sizeHint() const
{
    QFont f = font();
    if (m_kind == Primary || isCheckable()) f.setBold(true);
    const QFontMetrics fm(f);
    return {fm.horizontalAdvance(text()) + (m_kind == Primary ? 48 : 44), fm.height() + (m_kind == Primary ? 18 : 16)};
}

void PillButton::enterEvent(EnterEvent *e) { m_hover = true; update(); QAbstractButton::enterEvent(e); }
void PillButton::leaveEvent(QEvent *e) { m_hover = false; update(); QAbstractButton::leaveEvent(e); }

void PillButton::paintEvent(QPaintEvent *)
{
    const Theme *t = Theme::instance();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
    const qreal rad = qMin<qreal>(r.height() / 2, Theme::SmallRadius + 4);

    QColor bg, fg;
    // A checkable pill (segmented control) looks primary while checked.
    const bool primary = m_kind == Primary || (isCheckable() && isChecked());
    if (primary) {
        QColor a = t->accent();
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        QColor a1 = isDown() ? a.darker(115) : (m_hover ? a.lighter(110) : a);
        g.setColorAt(0, a1.lighter(108));
        g.setColorAt(1, a1);
        p.setPen(Qt::NoPen);
        p.setBrush(isEnabled() ? QBrush(g) : QBrush(t->track()));
        p.drawRoundedRect(r, rad, rad);
        fg = isEnabled() ? Qt::white : t->secondaryText();
    } else {
        bg = t->isDark() ? QColor(255, 255, 255, m_hover ? 40 : 24) : QColor(0, 0, 0, m_hover ? 22 : 12);
        if (isDown()) bg.setAlpha(bg.alpha() + 20);
        p.setPen(Qt::NoPen);
        p.setBrush(bg);
        p.drawRoundedRect(r, rad, rad);
        fg = m_kind == Danger ? t->bad() : (isEnabled() ? t->text() : t->secondaryText());
    }
    if (hasFocus()) {
        p.setPen(QPen(t->accent(), 2));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r.adjusted(1, 1, -1, -1), rad, rad);
    }
    QFont f = font();
    if (primary) f.setBold(true);
    p.setFont(f);
    p.setPen(fg);
    p.drawText(r, Qt::AlignCenter, m_busy ? tr("Working…") : text());
}

// ---- SidebarButton ----------------------------------------------------------

SidebarButton::SidebarButton(const QString &iconResource, const QString &text, QWidget *parent)
    : QAbstractButton(parent)
    , m_iconResource(iconResource)
{
    setText(text);
    setCheckable(true);
    setAutoExclusive(true);
    setCursor(Qt::PointingHandCursor);
    connect(Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

QSize SidebarButton::sizeHint() const
{
    // icon margin + icon + gap + text + right padding; taller with bigger fonts
    return {14 + 18 + 10 + fontMetrics().horizontalAdvance(text()) + 16, qMax(40, fontMetrics().height() + 18)};
}

void SidebarButton::enterEvent(EnterEvent *e) { m_hover = true; update(); QAbstractButton::enterEvent(e); }
void SidebarButton::leaveEvent(QEvent *e) { m_hover = false; update(); QAbstractButton::leaveEvent(e); }

void SidebarButton::paintEvent(QPaintEvent *)
{
    const Theme *t = Theme::instance();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(0, 2, 0, -2);
    QColor fg = t->text();
    if (isChecked()) {
        p.setPen(Qt::NoPen);
        p.setBrush(t->accent());
        p.drawRoundedRect(r, Theme::SmallRadius, Theme::SmallRadius);
        fg = Qt::white;
    } else if (m_hover) {
        p.setPen(Qt::NoPen);
        p.setBrush(t->isDark() ? QColor(255, 255, 255, 22) : QColor(0, 0, 0, 14));
        p.drawRoundedRect(r, Theme::SmallRadius, Theme::SmallRadius);
    }
    const int is = 18;
    const QRect iconRect(14, int(r.center().y() - is / 2.0), is, is);
    tintedIcon(m_iconResource, fg).paint(&p, iconRect);
    p.setPen(fg);
    p.drawText(r.adjusted(14 + is + 10, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft, text());
}

// ---- Badge ------------------------------------------------------------------

Badge::Badge(QWidget *parent)
    : QWidget(parent)
{
}

void Badge::set(const QString &text, const QColor &color)
{
    m_text = text;
    m_color = color;
    updateGeometry();
    update();
}

QSize Badge::sizeHint() const
{
    const QFontMetrics fm(font());
    return {fm.horizontalAdvance(m_text) + 22, fm.height() + 6};
}

void Badge::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QColor bg = m_color;
    bg.setAlpha(40);
    p.setPen(Qt::NoPen);
    p.setBrush(bg);
    const QRectF r = rect();
    p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    p.setPen(m_color.darker(Theme::instance()->isDark() ? 80 : 120));
    p.drawText(r, Qt::AlignCenter, m_text);
}
