// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
#pragma once
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include <QColor>
#include <QObject>

// Colours for the custom-painted widgets. Follows the Deepin light/dark theme and
// accent colour when built with DTK, otherwise the Qt palette.
class Theme : public QObject
{
    Q_OBJECT
public:
    static Theme *instance();

    bool isDark() const;
    QColor accent() const;
    QColor text() const;
    QColor secondaryText() const;
    QColor card() const;        // translucent card fill
    QColor cardBorder() const;
    QColor track() const;       // empty part of gauges and bars
    QColor windowTint() const;  // background tint over the blurred desktop

    QColor appColor() const { return accent(); }
    QColor cacheColor() const { return QColor(0x00, 0xB8, 0xD9); }
    QColor freeColor() const { return isDark() ? QColor(255, 255, 255, 40) : QColor(0, 0, 0, 22); }
    QColor swapColor() const { return QColor(0xFF, 0x98, 0x00); }
    QColor good() const { return QColor(0x2E, 0xC4, 0x6B); }
    QColor warn() const { return QColor(0xFF, 0x9F, 0x0A); }
    QColor bad() const { return QColor(0xFF, 0x45, 0x3A); }
    QColor levelColor(double fraction) const;

    static constexpr int Radius = 18;      // window and large card radius (Deepin uses 18 for windows)
    static constexpr int SmallRadius = 10; // buttons, list rows

signals:
    void changed();

private:
    explicit Theme(QObject *parent = nullptr);
    bool eventFilter(QObject *o, QEvent *e) override;
};
