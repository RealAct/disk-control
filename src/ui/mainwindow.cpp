// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#include "mainwindow.h"
#include "appicon.h"
#include "duplicatespage.h"
#include "junkpage.h"
#include "largefilespage.h"
#include "leftoverspage.h"
#include "overviewpage.h"
#include "theme.h"
#include "widgets.h"

#include <QCloseEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QScreen>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <memory>

#ifdef DC_WITH_DTK
#include <DTitlebar>
#include <DWindowManagerHelper>
DWIDGET_USE_NAMESPACE
DGUI_USE_NAMESPACE
#endif

namespace {
// Paints the window body: a tint over the blurred desktop (DTK), or opaque otherwise.
class Backdrop : public QWidget
{
public:
    explicit Backdrop(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        connect(Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
    }
    void setTranslucent(bool on) { m_translucent = on; update(); }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        QColor c = Theme::instance()->windowTint();
        if (!m_translucent)
            c.setAlpha(255);
        p.fillRect(rect(), c);
    }
private:
    bool m_translucent = false;
};

class Sidebar : public QWidget
{
public:
    using QWidget::QWidget;
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const Theme *t = Theme::instance();
        p.setPen(QPen(t->cardBorder(), 1));
        p.setBrush(t->card());
        p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), Theme::Radius - 4, Theme::Radius - 4);
    }
};

QWidget *pageWrap(QWidget *page, bool scroll)
{
    auto *wrap = new QWidget;
    auto *wl = new QVBoxLayout(wrap);
    wl->setContentsMargins(20, 20, 24, 24);
    wl->addWidget(page);
    if (!scroll)
        return wrap;
    // Only matters on a screen too short for the page (or with a very large font).
    auto *area = new QScrollArea;
    area->setWidget(wrap);
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->viewport()->setAutoFillBackground(false);
    wrap->setAutoFillBackground(false);
    return area;
}
} // namespace

MainWindow::MainWindow(Settings *settings, Privileged *priv, QWidget *parent)
    : MainWindowBase(parent)
{
    setWindowTitle(tr("Disk Control"));
    setMinimumSize(900, 600);

#ifdef DC_WITH_DTK
    titlebar()->setIcon(AppIcon::plain());
    titlebar()->setTitle(QString());
    titlebar()->setBackgroundTransparent(true);
    auto *menu = new QMenu(this);
    menu->addAction(tr("Options…"), this, &MainWindow::optionsRequested);
    titlebar()->setMenu(menu);
#endif

    auto *body = new Backdrop;
#ifdef DC_WITH_DTK
    // Deepin: rounded corners come from the window manager; we add translucency with
    // blur behind, but only when the compositor can blur (otherwise it would be unreadable).
    auto applyBlur = [this, body] {
        const bool blur = DWindowManagerHelper::instance()->hasBlurWindow();
        setTranslucentBackground(blur);
        setEnableBlurWindow(blur);
        body->setTranslucent(blur);
    };
    applyBlur();
    connect(DWindowManagerHelper::instance(), &DWindowManagerHelper::hasBlurWindowChanged, this, applyBlur);
#endif
    auto *h = new QHBoxLayout(body);
    h->setContentsMargins(0, 0, 0, 0);
    h->setSpacing(0);

    // ---- Sidebar ----
    auto *side = new Sidebar;
    auto *sv = new QVBoxLayout(side);
    sv->setContentsMargins(10, 16, 10, 12);
    sv->setSpacing(4);
    auto *brand = new QHBoxLayout;
    auto *logo = new QLabel;
    logo->setPixmap(AppIcon::plain().pixmap(32, 32));
    brand->addWidget(logo);
    brand->addWidget(makeLabel(tr("Disk Control"), 1.08, true));
    brand->addStretch();
    sv->addLayout(brand);
    sv->addSpacing(18);
    m_nav[0] = new SidebarButton(QStringLiteral(":/icons/nav-overview.svg"), tr("Overview"));
    m_nav[1] = new SidebarButton(QStringLiteral(":/icons/junk.svg"), tr("Junk Files"));
    m_nav[2] = new SidebarButton(QStringLiteral(":/icons/large.svg"), tr("Large & Old Files"));
    m_nav[3] = new SidebarButton(QStringLiteral(":/icons/duplicates.svg"), tr("Duplicates"));
    m_nav[4] = new SidebarButton(QStringLiteral(":/icons/leftovers.svg"), tr("App Leftovers"));
    for (int i = 0; i < 5; ++i) {
        sv->addWidget(m_nav[i]);
        connect(m_nav[i], &QAbstractButton::clicked, this, [this, i] { showModule(SisterApp::Module(i)); });
    }
    sv->addStretch();
    auto *mc = new SidebarButton(QStringLiteral(":/icons/nav-memory.svg"), tr("Memory Control"));
    mc->setCheckable(false);
    mc->setToolTip(tr("Open Memory Control, the RAM monitor"));
    connect(mc, &QAbstractButton::clicked, this, &MainWindow::memoryControlRequested);
    sv->addWidget(mc);
    auto *opts = new SidebarButton(QStringLiteral(":/icons/nav-options.svg"), tr("Options"));
    opts->setCheckable(false);
    connect(opts, &QAbstractButton::clicked, this, &MainWindow::optionsRequested);
    sv->addWidget(opts);
    auto *about = new SidebarButton(QStringLiteral(":/icons/nav-about.svg"), tr("About"));
    about->setCheckable(false);
    connect(about, &QAbstractButton::clicked, this, &MainWindow::aboutRequested);
    sv->addWidget(about);
    // Wide enough for the longest entry in the current language and font size.
    int sideW = 210;
    for (QWidget *w : side->findChildren<QWidget *>())
        if (qobject_cast<SidebarButton *>(w) || qobject_cast<QLabel *>(w))
            sideW = qMax(sideW, w->sizeHint().width() + 24 + (qobject_cast<QLabel *>(w) ? 40 : 0));
    side->setFixedWidth(qMin(sideW, 300));
    auto *sideBox = new QWidget;
    auto *sb = new QVBoxLayout(sideBox);
    sb->setContentsMargins(20, 20, 0, 24); // lines up with the cards on the right
    sb->addWidget(side);
    h->addWidget(sideBox);

    // ---- Pages ----
    m_stack = new QStackedWidget;
    m_overview = new OverviewPage(settings);
    m_junk = new JunkPage(settings, priv);
    m_large = new LargeFilesPage(settings);
    m_dupes = new DuplicatesPage(settings);
    m_leftovers = new LeftoversPage(settings, priv);
    m_tools[1] = m_junk;
    m_tools[2] = m_large;
    m_tools[3] = m_dupes;
    m_tools[4] = m_leftovers;
    m_overviewArea = qobject_cast<QScrollArea *>(pageWrap(m_overview, true));
    m_stack->addWidget(m_overviewArea);
    for (int i = 1; i < 5; ++i)
        m_stack->addWidget(pageWrap(m_tools[i], false));
    h->addWidget(m_stack, 1);
    connect(m_overview, &OverviewPage::toolRequested, this, &MainWindow::showModule);
    connect(m_overview, &OverviewPage::memoryControlRequested, this, &MainWindow::memoryControlRequested);
    for (int i = 1; i < 5; ++i) {
        const auto module = SisterApp::Module(i);
        connect(m_tools[i], &ToolPage::measured, m_overview, [this, module](qint64 bytes, int items, bool known) {
            m_overview->setMeasure(module, bytes, items, known);
        });
    }

    setCentralWidget(body);

    // Room for the results lists, within the screen.
    // The content area keeps the width it has in English (850 px) when a
    // translation makes the sidebar wider, and never less than the pages need.
    int contentW = 850;
    for (int i = 1; i < 5; ++i)
        contentW = qMax(contentW, m_tools[i]->minimumSizeHint().width() + 24);
    // Tall enough for the whole Overview (its disk rows and the cards' notes) without scrolling.
    const int overviewH = m_overview->sizeHint().height() + 44 /* page margins */ + 50 /* title bar */ ;
    QSize want(qMax(1060, side->width() + 20 + contentW), qMax(780, overviewH));
    if (const QScreen *s = screen()) {
        const QSize avail = s->availableGeometry().size();
        want = want.boundedTo(avail - QSize(40, 40));
    }
    resize(want.expandedTo(minimumSizeHint()));
    showModule(SisterApp::Module::Overview);
}

void MainWindow::showModule(SisterApp::Module m)
{
    const int i = int(m);
    m_nav[i]->setChecked(true);
    m_stack->setCurrentIndex(i);
    if (i == 0)
        m_overview->refresh();
    else if (isVisible())
        m_tools[i]->activate();
}

void MainWindow::measureNext()
{
    while (!m_measureQueue.isEmpty()) {
        const int i = m_measureQueue.takeFirst();
        ToolPage *page = m_tools[i];
        if (!page->measureQuietly())
            continue; // already scanned (or busy) because the user got there first
        m_overview->setChecking(SisterApp::Module(i));
        auto conn = std::make_shared<QMetaObject::Connection>();
        *conn = connect(page, &ToolPage::busyChanged, this, [this, conn](bool busy) {
            if (busy)
                return;
            disconnect(*conn);
            QTimer::singleShot(200, this, &MainWindow::measureNext);
        });
        return;
    }
}

bool MainWindow::isBusy() const
{
    for (ToolPage *t : m_tools)
        if (t && t->isBusyForUser())
            return true;
    return false;
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (m_closeHandler && !m_closeHandler())
        e->ignore();
    else
        MainWindowBase::closeEvent(e);
}

void MainWindow::showEvent(QShowEvent *e)
{
    MainWindowBase::showEvent(e);
    const int i = m_stack->currentIndex();
    if (i > 0)
        m_tools[i]->activate();
    if (!m_shownOnce) {
        m_shownOnce = true;
        // Grow to fit the whole Overview (its text wraps, so only now is its height known).
        QTimer::singleShot(0, this, [this] {
            const int need = m_overviewArea->widget()->heightForWidth(m_overviewArea->viewport()->width());
            const int extra = need - m_overviewArea->viewport()->height();
            const QScreen *s = screen();
            if (extra > 0 && s) {
                const int room = s->availableGeometry().height() - frameGeometry().height();
                resize(width(), height() + qMin(extra, qMax(0, room)));
            }
        });
        // Measure each tool quietly in the background, one after the other, for the
        // Overview's cards. Each scan runs at low priority and only once per session.
        m_measureQueue = {1, 4, 2, 3}; // junk, leftovers, large files, then the slowest: duplicates
        QTimer::singleShot(400, this, &MainWindow::measureNext);
    }
}
