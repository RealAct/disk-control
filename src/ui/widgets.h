// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
// Small custom-painted widgets in the Deepin visual language: rounded,
// translucent cards, soft accents, no hard borders.
#pragma once
#include <QAbstractButton>
#include <QIcon>
#include <QVariantAnimation>
#include <QVector>
#include <QWidget>

class QLabel;

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
using EnterEvent = QEnterEvent;
#else
using EnterEvent = QEvent;
#endif

QIcon tintedIcon(const QString &resource, const QColor &color);
QFont scaledFont(qreal factor, bool bold = false);
QLabel *makeLabel(const QString &text, qreal scale = 1.0, bool bold = false, bool secondary = false);

// Rounded translucent panel. Lays out its children like any QWidget.
class Card : public QWidget
{
    Q_OBJECT
public:
    explicit Card(QWidget *parent = nullptr);
protected:
    void paintEvent(QPaintEvent *) override;
};

// Donut chart of memory: app memory, cache and free, with the used share in the middle.
class RingGauge : public QWidget
{
    Q_OBJECT
public:
    explicit RingGauge(QWidget *parent = nullptr);
    struct Segment {
        double fraction; // of the whole ring
        QColor color;
    };
    // Coloured segments from the top, clockwise; then the rest of usedFraction in restColor.
    void setSegments(const QVector<Segment> &segments, double usedFraction, const QColor &restColor,
                     const QString &caption);
    QSize sizeHint() const override { return {220, 220}; }
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QVector<Segment> m_segs, m_shown; // m_shown: where the animation starts from
    double m_used = 0, m_shownUsed = 0;
    QColor m_rest;
    QString m_caption;
    QVariantAnimation m_anim;
};

// Area chart of recent usage (fractions, oldest first).
class HistoryGraph : public QWidget
{
    Q_OBJECT
public:
    explicit HistoryGraph(QWidget *parent = nullptr);
    void setSamples(const QVector<float> &samples, int capacity);
    QSize sizeHint() const override { return {300, 110}; }
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QVector<float> m_samples;
    int m_capacity = 90;
};

// Thin rounded progress bar.
class UsageBar : public QWidget
{
    Q_OBJECT
public:
    explicit UsageBar(QWidget *parent = nullptr);
    void setFraction(double f, const QColor &color);
    QSize sizeHint() const override { return {120, 8}; }
protected:
    void paintEvent(QPaintEvent *) override;
private:
    double m_f = 0;
    QColor m_color;
};

// Coloured dot, label and right-aligned value.
class LegendRow : public QWidget
{
    Q_OBJECT
public:
    LegendRow(const QString &label, QWidget *parent = nullptr);
    void setValue(const QString &value, const QColor &dot);
    void setLabel(const QString &label);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override; // never squeezed into overlapping its neighbours
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QString m_label, m_value;
    QColor m_dot;
};

// Rounded button: Primary is filled with the accent, Secondary is a soft tint,
// Danger is red text on a soft tint.
class PillButton : public QAbstractButton
{
    Q_OBJECT
public:
    enum Kind { Primary, Secondary, Danger };
    PillButton(const QString &text, Kind kind = Secondary, QWidget *parent = nullptr);
    void setBusy(bool busy);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); } // never squash the label
protected:
    void paintEvent(QPaintEvent *) override;
    void enterEvent(EnterEvent *) override;
    void leaveEvent(QEvent *) override;
private:
    Kind m_kind;
    bool m_hover = false;
    bool m_busy = false;
};

// Navigation entry of the sidebar.
class SidebarButton : public QAbstractButton
{
    Q_OBJECT
public:
    SidebarButton(const QString &iconResource, const QString &text, QWidget *parent = nullptr);
    QSize sizeHint() const override;
protected:
    void paintEvent(QPaintEvent *) override;
    void enterEvent(EnterEvent *) override;
    void leaveEvent(QEvent *) override;
private:
    QString m_iconResource;
    bool m_hover = false;
};

// Small coloured pill with text, e.g. the memory pressure state.
class Badge : public QWidget
{
    Q_OBJECT
public:
    explicit Badge(QWidget *parent = nullptr);
    void set(const QString &text, const QColor &color);
    QSize sizeHint() const override;
protected:
    void paintEvent(QPaintEvent *) override;
private:
    QString m_text;
    QColor m_color;
};
