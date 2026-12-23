// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "flow/toflowbrowser.h"

#include "core/tolook.h"
#include "core/tolooktokens.h"
#include "flow/toflowicons.h"
#include "tools/tobrowser.h"

#include <QtGui/QAction>
#include <QtGui/QClipboard>
#include <QtWidgets/QApplication>
#include <QtWidgets/QBoxLayout>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtCore/QEvent>
#include <QtCore/QTimer>
#include <QtWidgets/QMenu>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QTabBar>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QTableView>
#include <QtWidgets/QToolBar>
#include <QtWidgets/QToolButton>

namespace
{
    const int SideWidth = 250;

    // the outline icon of an action of the browser, by the action's name
    QString iconOf(const QAction *action)
    {
        const QString name = action->objectName();
        if (name == QLatin1String("browserImportData"))
            return "import";
        if (name == QLatin1String("browserCompileCode"))
            return "layers";
        if (name == QLatin1String("browserLoadCode"))
            return "code";
        if (name == QLatin1String("browserDebugCode"))
            return "bug";
        return "spark";
    }

    // the icon of a kind of object, by the name of its page
    QString iconOfKind(const QString &label)
    {
        const QString l = label.toLower().remove(QLatin1Char('&'));
        if (l.contains("view"))
            return "view";
        if (l.contains("index"))
            return "index";
        if (l.contains("sequence"))
            return "sequence";
        if (l.contains("synonym"))
            return "synonym";
        if (l.contains("trigger"))
            return "trigger";
        if (l.contains("function"))
            return "func";
        if (l.contains("procedure"))
            return "proc";
        if (l.contains("package") || l.contains("code"))
            return "box";
        if (l.contains("type"))
            return "type";
        return "tables";
    }
}

toFlowBrowser::toFlowBrowser(toBrowser *browser)
    : QObject(browser)
    , Browser(browser)
{
    setObjectName("flowBrowser");
    Main = browser->findChild<QTabWidget*>(QString(), Qt::FindDirectChildrenOnly);
    OwnBar = browser->ObjectType ? qobject_cast<QToolBar*>(browser->ObjectType->parentWidget()) : nullptr;
    // out of sight here, the heading standing for it: still the control that chooses the kind
    if (browser->ObjectType)
        browser->ObjectType->setProperty("assistantShown", true);
    QBoxLayout *down = qobject_cast<QBoxLayout*>(browser->layout());
    if (!Main || !OwnBar || !down)
    {
        Undone = true;
        return;
    }
    FilterAct = browser->findChild<QAction*>("browserFilter");
    ClearAct = browser->findChild<QAction*>("browserClearFilter");
    Quick = browser->findChild<QLineEdit*>("browserQuickFilter");
    // the browser's key for its filter lands in the field that is on screen
    if (QAction *toQuick = browser->findChild<QAction*>("browserFocusQuickFilter"))
        connect(toQuick, &QAction::triggered, this, [this]()
        {
            if (Undone)
                return;
            for (const Side &side : std::as_const(Sides))
                if (side.names && side.names->isVisible())
                {
                    side.names->setFocus();
                    side.names->selectAll();
                }
        });

    Head = new QWidget(browser);
    Head->setObjectName("flowBrowserHead");
    Head->setAttribute(Qt::WA_StyledBackground);
    Head->setFixedHeight(48);
    QHBoxLayout *across = new QHBoxLayout(Head);
    across->setContentsMargins(0, 0, 0, 0);
    across->setSpacing(0);

    Left = new QWidget(Head);
    Left->setObjectName("flowBrowserHeadLeft");
    Left->setAttribute(Qt::WA_StyledBackground);
    QHBoxLayout *left = new QHBoxLayout(Left);
    left->setContentsMargins(10, 0, 10, 0);
    left->setSpacing(4);
    Kind = new QToolButton(Left);
    Kind->setObjectName("flowBrowserKind");
    Kind->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    Kind->setPopupMode(QToolButton::InstantPopup);
    Kind->setIconSize(QSize(18, 18));
    Kind->setToolTip(tr("The kind of object listed"));
    QMenu *kinds = new QMenu(Kind);
    connect(kinds, &QMenu::aboutToShow, this, [this, kinds]()
    {
        kinds->clear();
        if (!Browser || !Browser->ObjectType)
            return;
        for (int i = 0; i < Browser->ObjectType->count(); ++i)
        {
            const QString label = Browser->ObjectType->itemText(i);
            QAction *one = kinds->addAction(QIcon(toFlowIcons::pixmap(iconOfKind(label), toLook::tokens().soft, 17)), label);
            one->setCheckable(true);
            one->setChecked(i == Browser->ObjectType->currentIndex());
            connect(one, &QAction::triggered, this, [this, i]()
            {
                if (!Browser || !Browser->ObjectType)
                    return;
                Browser->ObjectType->setCurrentIndex(i);
                Browser->chooseObjectType(i);
            });
        }
    });
    Kind->setMenu(kinds);
    left->addWidget(Kind);
    left->addStretch(1);
    Refresh = new QToolButton(Left);
    Refresh->setObjectName("flowBrowserRefresh");
    Refresh->setAutoRaise(true);
    Refresh->setIconSize(QSize(17, 17));
    Refresh->setFixedSize(30, 30);
    Refresh->setToolTip(tr("Refresh: read the lists and the object shown again from the database"));
    connect(Refresh, &QToolButton::clicked, browser, &toBrowser::refresh);
    left->addWidget(Refresh);
    across->addWidget(Left);

    QWidget *right = new QWidget(Head);
    QHBoxLayout *line = new QHBoxLayout(right);
    line->setContentsMargins(18, 0, 12, 0);
    line->setSpacing(10);
    Mark = new QLabel(right);
    line->addWidget(Mark);
    Name = new QLabel(right);
    Name->setObjectName("flowBrowserName");
    Name->setTextFormat(Qt::RichText);
    Name->setTextInteractionFlags(Qt::TextSelectableByMouse);
    // a long name is cut in a narrow window, not the window held wide
    Name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    Name->setMinimumWidth(80);
    line->addWidget(Name, 1);
    Copy = new QToolButton(right);
    Copy->setObjectName("flowBrowserCopy");
    Copy->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    Copy->setText(tr("Copy name"));
    Copy->setIconSize(QSize(16, 16));
    Copy->setToolTip(tr("The name with its schema, to the clipboard"));
    connect(Copy, &QToolButton::clicked, this, [this]()
    {
        if (Browser && !Shown.isEmpty())
            QApplication::clipboard()->setText(Shown);
    });
    line->addWidget(Copy);
    Head->installEventFilter(this);
    Name->installEventFilter(this);
    Acts = new QHBoxLayout;
    Acts->setContentsMargins(0, 0, 0, 0);
    Acts->setSpacing(6);
    line->addLayout(Acts);
    across->addWidget(right, 1);

    down->insertWidget(qMax(0, down->indexOf(OwnBar)), Head);
    OwnBar->hide();

    // every page of a kind: the names at the left, what is known of one at the right
    for (QSplitter *page : Main->findChildren<QSplitter*>())
        if (page->orientation() == Qt::Horizontal && page->count() == 2 && page->widget(1)->inherits("toBrowserBaseWidget"))
            dressPage(page);

    // the object chosen names the tab: the head follows at once, not at the next pass over the window
    connect(browser, &QWidget::windowTitleChanged, this, [this]() { QTimer::singleShot(0, this, &toFlowBrowser::sync); });
    restyle();
    Copy->ensurePolished();
    Copy->setProperty("flowFull", Copy->sizeHint().width());
    Copy->setMinimumWidth(34);
    sync();
}

void toFlowBrowser::dressPage(QSplitter *page)
{
    Side side;
    side.page = page;
    side.wrap = new QWidget;
    side.wrap->setObjectName("flowBrowserSide");
    side.wrap->setAttribute(Qt::WA_StyledBackground);
    QVBoxLayout *down = new QVBoxLayout(side.wrap);
    down->setContentsMargins(0, 0, 0, 0);
    down->setSpacing(0);

    QWidget *find = new QWidget(side.wrap);
    QHBoxLayout *row = new QHBoxLayout(find);
    row->setContentsMargins(10, 10, 8, 8);
    row->setSpacing(4);
    side.names = new QLineEdit(find);
    side.names->setObjectName("flowBrowserNames");
    side.names->setPlaceholderText(tr("Filter names"));
    side.names->setClearButtonEnabled(true);
    {
        QAction *empty = new QAction(side.names);
        empty->setShortcut(Qt::Key_Escape);
        empty->setShortcutContext(Qt::WidgetShortcut);
        connect(empty, &QAction::triggered, side.names, &QLineEdit::clear);
        side.names->addAction(empty);
    }
    if (Quick)
    {
        side.names->setToolTip(Quick->toolTip());
        side.names->setText(Quick->text());
        QLineEdit *mine = side.names;
        // the browser's own field does the narrowing; this one is where it is typed
        connect(mine, &QLineEdit::textChanged, Quick, [this, mine](const QString &text)
        {
            if (Quick && Quick->text() != text)
                Quick->setText(text);
        });
        connect(Quick, &QLineEdit::textChanged, mine, [mine](const QString &text)
        {
            if (mine->text() != text)
                mine->setText(text);
        });
    }
    row->addWidget(side.names, 1);
    side.funnel = new QToolButton(find);
    side.funnel->setObjectName("flowBrowserFunnel");
    side.funnel->setAutoRaise(true);
    side.funnel->setFixedSize(30, 30);
    side.funnel->setIconSize(QSize(17, 17));
    if (FilterAct)
    {
        side.funnel->setToolTip(FilterAct->toolTip());
        connect(side.funnel, &QToolButton::clicked, FilterAct, &QAction::trigger);
    }
    if (ClearAct)
    {
        side.funnel->setContextMenuPolicy(Qt::ActionsContextMenu);
        side.funnel->addAction(ClearAct);
    }
    row->addWidget(side.funnel);
    down->addWidget(find);

    side.old = page->replaceWidget(0, side.wrap);
    down->addWidget(side.old, 1);
    side.old->show();
    for (QToolBar *bar : side.old->findChildren<QToolBar*>(QString(), Qt::FindDirectChildrenOnly))
    {
        side.bars << bar;
        bar->hide();
    }
    side.count = new QLabel(side.wrap);
    side.count->setObjectName("flowBrowserCount");
    side.count->setContentsMargins(14, 0, 10, 0);
    side.count->setFixedHeight(30);
    down->addWidget(side.count);

    // a list of names needs no heading of its own
    for (QTableView *list : side.wrap->findChildren<QTableView*>())
    {
        list->horizontalHeader()->hide();
        list->setShowGrid(false);
        list->setFrameShape(QFrame::NoFrame);
    }
    if (!page->property("flowSized").toBool())
    {
        page->setProperty("flowSized", true);
        page->setSizes({ SideWidth, qMax(400, page->width() - SideWidth) });
    }
    page->setHandleWidth(1);
    Sides << side;
}

const toFlowBrowser::Side *toFlowBrowser::front() const
{
    if (!Main)
        return nullptr;
    for (const Side &side : Sides)
        if (side.page && side.page == Main->currentWidget())
            return &side;
    return nullptr;
}

bool toFlowBrowser::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == Head && event->type() == QEvent::Resize)
    {
        fitActions();
        // the name is cut for the room it has now
        QTimer::singleShot(0, this, &toFlowBrowser::sync);
    }
    // the name's own place can change with the head staying as wide (the side list resized, a button shown)
    else if (watched == Name && event->type() == QEvent::Resize)
        QTimer::singleShot(0, this, &toFlowBrowser::sync);
    return QObject::eventFilter(watched, event);
}

void toFlowBrowser::fitActions()
{
    if (!Head || !Left || !Copy)
        return;
    QList<QToolButton*> named;
    named << Copy;
    int need = 0, others = 0;
    for (const QPointer<QToolButton> &button : std::as_const(ActButtons))
    {
        if (!button)
            continue;
        if (button->property("flowFull").isValid())
            named << button;
        else
            others += button->sizeHint().width() + 6;
    }
    for (QToolButton *button : std::as_const(named))
        need += button->property("flowFull").toInt() + 6;
    // margins, the mark, the least of the name and the gaps between them
    const int room = Head->width() - Left->width() - 30 - (Mark ? Mark->sizeHint().width() : 0) - 80 - 30 - others;
    const Qt::ToolButtonStyle style = need <= room ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly;
    for (QToolButton *button : std::as_const(named))
        if (button->toolButtonStyle() != style)
            button->setToolButtonStyle(style);
}

void toFlowBrowser::fillActions(const Side &side)
{
    for (const QPointer<QToolButton> &button : std::as_const(ActButtons))
        delete button;
    ActButtons.clear();
    const toLookTokens &t = toLook::tokens();
    int shown = 0;
    QToolButton *more = nullptr;
    for (const QPointer<QToolBar> &bar : side.bars)
    {
        if (!bar)
            continue;
        for (QAction *action : bar->actions())
        {
            if (action->isSeparator() || !action->isVisible() || action->text().isEmpty())
                continue;
            // the rest under More, so that a kind with many does not hold the window wide
            if (shown >= 4)
            {
                if (!more)
                {
                    more = new QToolButton(Head);
                    more->setObjectName("flowBrowserAct");
                    more->setToolButtonStyle(Qt::ToolButtonTextOnly);
                    more->setText(tr("More"));
                    more->setToolTip(tr("The other actions for this kind of object"));
                    more->setPopupMode(QToolButton::InstantPopup);
                    more->setMenu(new QMenu(more));
                }
                more->menu()->addAction(action);
                continue;
            }
            ++shown;
            QToolButton *button = new QToolButton(Head);
            button->setObjectName("flowBrowserAct");
            button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            button->setText(action->text().remove(QLatin1Char('&')));
            button->setIcon(QIcon(toFlowIcons::pixmap(iconOf(action), t.soft, 16)));
            button->setIconSize(QSize(16, 16));
            button->setToolTip(action->toolTip());
            button->setEnabled(action->isEnabled());
            button->setProperty("flowAction", QVariant::fromValue<QObject*>(action));
            connect(button, &QToolButton::clicked, action, &QAction::trigger);
            button->ensurePolished();
            button->setProperty("flowFull", button->sizeHint().width());
            button->setMinimumWidth(34);
            Acts->addWidget(button);
            ActButtons << button;
        }
    }
    if (more)
    {
        Acts->addWidget(more);
        ActButtons << more;
    }
    ActsOf = side.page;
    fitActions();
}

void toFlowBrowser::sync()
{
    if (Undone || !Browser || !Main)
        return;
    const toLookTokens &t = toLook::tokens();
    const Side *side = front();
    // a page made since, as when the connection changes
    if (!side && Main->currentWidget())
        if (QSplitter *page = qobject_cast<QSplitter*>(Main->currentWidget()); page && page->count() == 2
                && page->widget(1)->inherits("toBrowserBaseWidget"))
        {
            dressPage(page);
            restyle();
            side = front();
        }
    if (!OwnBar->isHidden())
        OwnBar->hide();

    const QString kind = Browser->ObjectType ? Browser->ObjectType->currentText().remove(QLatin1Char('&')) : QString();
    if (Kind->property("flowKind").toString() != kind)
    {
        Kind->setProperty("flowKind", kind);
        Kind->setText(kind + QStringLiteral("  \u25BE"));
        Kind->setIcon(QIcon(toFlowIcons::pixmap(iconOfKind(kind), t.mint, 18)));
        Mark->setPixmap(toFlowIcons::pixmap(iconOfKind(kind), t.mint, 18));
    }
    if (!side)
        return;
    if (ActsOf != side->page)
        fillActions(*side);
    for (const QPointer<QToolButton> &button : std::as_const(ActButtons))
        if (button)
            if (QAction *action = qobject_cast<QAction*>(button->property("flowAction").value<QObject*>()))
                button->setEnabled(action->isEnabled());

    const int width = side->page->sizes().value(0, SideWidth);
    if (Left->width() != width)
        Left->setFixedWidth(qMax(120, width));

    QString schema, name;
    try
    {
        schema = Browser->schema();
        name = Browser->currentItemText();
    }
    catch (...)
    {
    }
    const QString full = name.isEmpty() ? QString() : schema + QLatin1Char('.') + name;
    if (full != Shown || Name->text().isEmpty() || Name->width() != ShownWidth)
    {
        Shown = full;
        ShownWidth = Name->width();
        // a name wider than its place is cut in the middle, with a mark; the tooltip has it whole
        QFont strong = Name->font();
        strong.setPixelSize(16);
        const int owner = QFontMetrics(strong).horizontalAdvance(schema + QLatin1Char('.'));
        strong.setBold(true);
        const int room = Name->contentsRect().width();
        // no room for the schema and a readable rest: the name alone, cut to what there is
        const bool alone = room - owner - 28 < 60;
        const QString cut = QFontMetrics(strong).elidedText(name, Qt::ElideMiddle, alone ? qMax(30, room - 8) : room - owner - 28);
        if (alone)
            schema.clear();
        Name->setToolTip(cut == name && !alone ? QString() : full);
        Name->setText(name.isEmpty()
                      ? QStringLiteral("<span style='color:%1'>%2</span>").arg(t.soft.name(), tr("Nothing chosen").toHtmlEscaped())
                      : QStringLiteral("<span style='color:%1'>%2</span><b>%3</b>").arg(t.soft.name(), schema.isEmpty() ? QString() : (schema + QLatin1Char('.')).toHtmlEscaped(),
                              cut.toHtmlEscaped()));
        Copy->setEnabled(!name.isEmpty());
    }

    // how many names the list shows, the hidden ones left out
    if (QTableView *list = side->old ? (qobject_cast<QTableView*>(side->old) ? qobject_cast<QTableView*>(side->old)
                                        : side->old->findChild<QTableView*>()) : nullptr; list && list->model())
    {
        int shown = 0;
        const int all = list->model()->rowCount();
        for (int i = 0; i < all; ++i)
            shown += list->isRowHidden(i) ? 0 : 1;
        // "1 table", "4 tables"; a page whose name is no plural counts names
        QString many = kind.toLower(), one = many;
        if (many.endsWith(QLatin1String("xes")))
            one.chop(2);
        else if (many.endsWith(QLatin1String("ies")))
            one = many.left(many.size() - 3) + QLatin1Char('y');
        else if (many.endsWith(QLatin1Char('s')) && !many.endsWith(QLatin1String("ss")))
            one.chop(1);
        else
        {
            many = tr("names");
            one = tr("name");
        }
        const QString text = shown == all ? tr("%L1 %2").arg(all).arg(all == 1 ? one : many)
                             : tr("%L1 of %L2 %3").arg(shown).arg(all).arg(all == 1 ? one : many);
        if (side->count->text() != text)
            side->count->setText(text);
    }
    else if (side->count && !side->count->text().isEmpty())
        side->count->clear();

    // the name stands in the head: once is enough
    if (QWidget *detail = side->page->widget(1))
        if (QWidget *columns = detail->findChild<QWidget*>("columnsWidget"))
            if (QLabel *title = columns->findChild<QLabel*>(); title && !title->isHidden())
                title->hide();

    const bool filtered = FilterAct && FilterAct->isChecked();
    if (side->funnel && (!side->funnel->property("flowOn").isValid() || side->funnel->property("flowOn").toBool() != filtered))
    {
        side->funnel->setProperty("flowOn", filtered);
        side->funnel->setIcon(QIcon(toFlowIcons::pixmap("filter", filtered ? t.gold : t.soft, 17)));
    }
}

void toFlowBrowser::restyle()
{
    if (Undone || !Head)
        return;
    const toLookTokens &t = toLook::tokens();
    const auto c = [](const QColor &color) { return color.name(); };
    Refresh->setIcon(QIcon(toFlowIcons::pixmap("refresh", t.soft, 17)));
    Copy->setIcon(QIcon(toFlowIcons::pixmap("copy", t.soft, 16)));
    Kind->setProperty("flowKind", QVariant());
    Name->clear();
    ActsOf = nullptr;
    const QString buttons = QStringLiteral(
        "QToolButton { background: transparent; border: none; border-radius: 5px; padding: 5px 9px; color: %1; }"
        "QToolButton:hover, QToolButton:pressed { background: %2; }"
        "QToolButton:disabled { color: %3; }"
        "QToolButton::menu-indicator { image: none; }").arg(c(t.ink), c(t.hover), c(t.faint));
    Head->setStyleSheet(QStringLiteral(
        "QWidget#flowBrowserHead { background: %1; border-bottom: 1px solid %2; }"
        "QWidget#flowBrowserHeadLeft { background: %1; border-right: 1px solid %2; border-bottom: 1px solid %2; }"
        "QToolButton#flowBrowserKind { font-size: 15px; font-weight: 600; }"
        "QLabel#flowBrowserName { font-size: 16px; color: %3; background: transparent; }").arg(c(t.panel), c(t.line), c(t.ink)) + buttons);
    for (const Side &side : std::as_const(Sides))
    {
        if (!side.wrap)
            continue;
        side.wrap->setStyleSheet(QStringLiteral(
            "QWidget#flowBrowserSide { background: %1; border-right: 1px solid %2; }"
            "QLabel#flowBrowserCount { color: %3; background: %1; border-top: 1px solid %2; }"
            "QTableView, QTreeView { background: %1; border: none; }"
            "QTableView::item, QTreeView::item { padding: 7px 8px 0 12px; border: none; border-left: 3px solid transparent; }"
            "QTreeView::item { padding: 4px 8px; }"
            "QTableView::item:selected, QTreeView::item:selected { background: %4; color: %5; border-left: 3px solid %5; }").arg(c(t.panel), c(t.line), c(t.soft), c(t.row), c(t.mint))
            + buttons);
        if (side.funnel)
            side.funnel->setProperty("flowOn", QVariant());
    }
    // the tabs and grids of the object shown
    Main->setStyleSheet(QStringLiteral(
        "QTabWidget::pane { border: none; border-top: 1px solid %1; }"
        "QTabBar { background: transparent; }"
        "QTabBar::tab { background: transparent; color: %2; padding: 9px 13px; margin: 0; border: none; border-bottom: 2px solid transparent; }"
        "QTabBar::tab:hover { color: %3; }"
        "QTabBar::tab:selected { color: %3; border-bottom: 2px solid %4; }"
        "QHeaderView::section { background: %5; color: %2; }"
        "QSplitter::handle { background: %1; }").arg(c(t.line), c(t.soft), c(t.ink), c(t.gold), c(t.panel)));
    sync();
}

void toFlowBrowser::undo()
{
    if (Undone)
        return;
    Undone = true;
    if (Browser && Browser->ObjectType)
        Browser->ObjectType->setProperty("assistantShown", QVariant());
    for (const Side &side : std::as_const(Sides))
    {
        if (!side.page || !side.wrap || !side.old)
            continue;
        for (QTableView *list : side.wrap->findChildren<QTableView*>())
        {
            list->horizontalHeader()->show();
            list->setShowGrid(true);
            list->setFrameShape(QFrame::StyledPanel);
        }
        for (const QPointer<QToolBar> &bar : side.bars)
            if (bar)
                bar->show();
        side.page->replaceWidget(0, side.old);
        side.old->show();
        side.page->setHandleWidth(5);
        delete side.wrap;
    }
    Sides.clear();
    if (Main)
        Main->setStyleSheet(QString());
    delete Head;
    if (OwnBar)
        OwnBar->show();
}
