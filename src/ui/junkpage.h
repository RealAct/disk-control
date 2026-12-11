// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#pragma once
#include "core/junk.h"
#include "toolpage.h"

class Privileged;

class JunkPage : public ToolPage
{
    Q_OBJECT
public:
    JunkPage(Settings *settings, Privileged *priv, QWidget *parent = nullptr);
    void startScan() override;
    qint64 foundBytes() const { return m_found; }
    static QString categoryName(JunkKind k);
    static QString categoryHint(JunkKind k);

protected:
    void updateSummary() override;
    qint64 reclaimable(int *items) const override { *items = int(m_cats.size()); return m_found; }

private:
    void populate();
    void clean();
    void finishClean(qint64 userFreed, int problems, bool cancelled);
    qint64 selectedBytes(QVector<CleanItem> *items, QStringList *lines, QStringList *systemWords) const;

    Privileged *m_priv;
    QVector<JunkCategory> m_cats;
    qint64 m_found = 0;
    PillButton *m_clean;
};
