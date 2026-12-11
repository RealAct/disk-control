// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
#include "theme.h"
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net

#include <QApplication>
#include <QEvent>
#include <QPalette>

#ifdef DC_WITH_DTK
#include <DGuiApplicationHelper>
DGUI_USE_NAMESPACE
#endif

Theme *Theme::instance()
{
    static Theme *t = new Theme(qApp);
    return t;
}

Theme::Theme(QObject *parent)
    : QObject(parent)
{
#ifdef DC_WITH_DTK
    connect(DGuiApplicationHelper::instance(), &DGuiApplicationHelper::themeTypeChanged, this, &Theme::changed);
    connect(DGuiApplicationHelper::instance(), &DGuiApplicationHelper::applicationPaletteChanged, this, &Theme::changed);
#endif
    qApp->installEventFilter(this);
}

bool Theme::eventFilter(QObject *o, QEvent *e)
{
    if (o == qApp && e->type() == QEvent::ApplicationPaletteChange)
        emit changed();
    return false;
}

bool Theme::isDark() const
{
#ifdef DC_WITH_DTK
    return DGuiApplicationHelper::instance()->themeType() == DGuiApplicationHelper::DarkType;
#else
    return qApp->palette().color(QPalette::Window).lightness() < 128;
#endif
}

QColor Theme::accent() const
{
    const QColor h = qApp->palette().color(QPalette::Highlight);
    // Fall back to Deepin blue when the palette has no real accent.
    return h.isValid() && h.saturation() > 40 ? h : QColor(0x00, 0x81, 0xFF);
}

QColor Theme::text() const { return isDark() ? QColor(0xF0, 0xF0, 0xF0) : QColor(0x1A, 0x1A, 0x1A); }
QColor Theme::secondaryText() const { return isDark() ? QColor(255, 255, 255, 150) : QColor(0, 0, 0, 140); }
QColor Theme::card() const { return isDark() ? QColor(255, 255, 255, 18) : QColor(255, 255, 255, 170); }
QColor Theme::cardBorder() const { return isDark() ? QColor(255, 255, 255, 22) : QColor(0, 0, 0, 14); }
QColor Theme::track() const { return isDark() ? QColor(255, 255, 255, 30) : QColor(0, 0, 0, 18); }
QColor Theme::windowTint() const { return isDark() ? QColor(30, 30, 34, 200) : QColor(246, 247, 250, 205); }

QColor Theme::levelColor(double f) const
{
    if (f >= 0.9) return bad();
    if (f >= 0.75) return warn();
    return accent();
}
