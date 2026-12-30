// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "flow/toflowshell.h"
#include "core/toshellpart.h"
#include <QtWidgets/QSplitter>

#include "flow/toflowicons.h"
#include "flow/toflowconnectiontree.h"
#include "flow/toflowsheetbar.h"
#include "flow/toflowbrowser.h"
#include "flow/toflowbars.h"
#include <QtWidgets/QStyle>
#include <QtCore/QRegularExpression>
#include "flow/toflowgrids.h"
#include "tools/tobrowser.h"
#include "flow/toflowquerycards.h"
#include "flow/toflowfiles.h"
#include "docklets/toviewdirectory.h"
#include "docklets/toquerymodel.h"
#include "docklets/tocodeoutline.h"
#include "core/tolook.h"
#include "core/toicons.h"
#include "core/tolooktokens.h"
#include "core/todocklet.h"
#include "docklets/toviewconnections.h"
#include "core/totool.h"
#include "core/toconfiguration.h"
#include "core/todatabaseconfig.h"
#include "core/toconnectionregistry.h"
#include "core/toconnection.h"
#include "core/tomainwindow.h"
#include "widgets/todockbar.h"
#include "widgets/toworkspace.h"

#include <QtCore/QSettings>
#include <QtCore/QTimer>
#include <QtWidgets/QTabBar>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QLayout>
#include <QtGui/QPainter>
#include <QtWidgets/QApplication>
#include <QtWidgets/QButtonGroup>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QFrame>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QStatusBar>
#include <QtWidgets/QToolBar>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

namespace
{
    const char Framed[] = "Look/FlowFrame";
    const char ColumnShownKey[] = "Look/ColumnShown";
    const char SeparateKey[] = "Look/SeparatePanels";
    const char ColumnPanelsKey[] = "Look/ColumnPanels";   // the panels shown before the column took them
    const char ColumnWidthKey[] = "Look/ColumnWidth";
    // each look remembers its own page: Flow has no Outline page, and a choice in one is not a choice in the other
    const char FlowPageKey[] = "Look/FlowSidePage";
    const char ColumnPageKey[] = "Look/ColumnPage";
    enum Role { OnBar, OnHead, OnTop, OnRow };

    QFrame *rule(QWidget *parent, const char *name)
    {
        QFrame *line = new QFrame(parent);
        line->setObjectName(name);
        line->setFixedSize(1, 20);
        return line;
    }
}

/** A choice drawn as the study draws it: an outlined field with a dot or an
 * icon, the name, a quieter second part and the mark of a menu. */
class toFlowChip : public QToolButton
{
    public:
        explicit toFlowChip(QWidget *parent) : QToolButton(parent)
        {
            setPopupMode(QToolButton::InstantPopup);
            setCursor(Qt::PointingHandCursor);
            setFocusPolicy(Qt::TabFocus);
        }
        void set(const QString &strong, const QString &dim, const QString &icon, bool dot)
        {
            Strong = strong;
            Dim = dim;
            Icon = icon;
            Dot = dot;
            updateGeometry();
            update();
        }
        QSize sizeHint() const override
        {
            QFont bold = font();
            bold.setWeight(QFont::DemiBold);
            int wide = 11 + (Dot ? 8 + 8 : Icon.isEmpty() ? 0 : 17 + 7) + QFontMetrics(bold).horizontalAdvance(Strong);
            if (!Dim.isEmpty())
                wide += 8 + fontMetrics().horizontalAdvance(Dim);
            return QSize(wide + 8 + 17 + 9, 30);
        }
        QSize minimumSizeHint() const override
        {
            return sizeHint();
        }
    protected:
        void paintEvent(QPaintEvent *) override
        {
            const toLookTokens &t = toLook::tokens();
            QPainter p(this);
            p.setRenderHint(QPainter::Antialiasing);
            const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
            p.setPen(hasFocus() ? t.blue : t.line);
            p.setBrush(underMouse() || isDown() ? t.hover : t.paper);
            p.drawRoundedRect(box, 5.5, 5.5);
            int x = 11;
            const int middle = height() / 2;
            if (Dot)
            {
                p.setPen(Qt::NoPen);
                p.setBrush(isEnabled() ? t.live : t.faint);
                p.drawEllipse(QPointF(x + 4, middle), 4, 4);
                x += 16;
            }
            else if (!Icon.isEmpty())
            {
                p.drawPixmap(x, middle - 8, toFlowIcons::pixmap(Icon, t.ink, 17));
                x += 24;
            }
            QFont bold = font();
            bold.setWeight(QFont::DemiBold);
            p.setFont(bold);
            p.setPen(isEnabled() ? t.ink : t.faint);
            const int strong = QFontMetrics(bold).horizontalAdvance(Strong);
            p.drawText(QRect(x, 0, strong + 2, height()), Qt::AlignVCenter | Qt::AlignLeft, Strong);
            x += strong;
            if (!Dim.isEmpty())
            {
                x += 8;
                p.setFont(font());
                p.setPen(t.soft);
                const int dim = fontMetrics().horizontalAdvance(Dim);
                p.drawText(QRect(x, 0, dim + 2, height()), Qt::AlignVCenter | Qt::AlignLeft, Dim);
            }
            p.drawPixmap(width() - 9 - 17, middle - 8, toFlowIcons::pixmap("down", t.ink, 17));
        }
    private:
        QString Strong, Dim, Icon;
        bool Dot = false;
};

namespace
{
    /** The command row in less room: first without the word before the
     * schema, then its buttons by their marks alone. Their tips name them. */
    class toFlowNarrowRow : public QObject
    {
        public:
            toFlowNarrowRow(QWidget *row, QWidget *word) : QObject(row), Row(row), Word(word) {}
        protected:
            bool eventFilter(QObject *, QEvent *event) override
            {
                if (event->type() == QEvent::Resize && !Fitting)
                {
                    Fitting = true;
                    words(true);
                    Word->setVisible(true);
                    if (!fits())
                        Word->setVisible(false);
                    if (!fits())
                        words(false);
                    Fitting = false;
                }
                return false;
            }
        private:
            bool fits() const
            {
                Row->layout()->invalidate();
                return Row->layout()->minimumSize().width() <= Row->width();
            }
            void words(bool shown)
            {
                for (QToolButton *button : Row->findChildren<QToolButton*>(QString(), Qt::FindDirectChildrenOnly))
                    if (!button->text().isEmpty() && !button->inherits("toFlowChip") && button->property("flowWords").toBool())
                        button->setToolButtonStyle(shown ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
            }
            QWidget *Row, *Word;
            bool Fitting = false;
    };
}

toFlowShell::toFlowShell(const Parts &parts, QObject *parent)
    : QObject(parent)
    , P(parts)
{
    // what the assistant may choose in every look: light or dark
    toShellPart *look = new toShellPart("shell.appearance", tr("Light or dark for all of TOra; say what it was, so that it can be put back"), toShellPart::Choice, this);
    look->options = [](int) { return QStringList { "System", "Light", "Dark" }; };
    look->current = []()
    {
        const toLook::Appearance now = toLook::appearance();
        return QString(now == toLook::Appearance::Dark ? "Dark" : now == toLook::Appearance::Light ? "Light" : "System");
    };
    look->choose = [](const QString &wanted)
    {
        toLook::Appearance choice;
        if (wanted.compare("dark", Qt::CaseInsensitive) == 0)
            choice = toLook::Appearance::Dark;
        else if (wanted.compare("light", Qt::CaseInsensitive) == 0)
            choice = toLook::Appearance::Light;
        else if (wanted.compare("system", Qt::CaseInsensitive) == 0)
            choice = toLook::Appearance::System;
        else
            return QString("it is System, Light or Dark");
        toLook::setAppearance(choice);
        toLook::apply();
        if (toMainWindow *main = toMainWindow::lookup())
            main->lookChanged();
        return QString();
    };

    // the column in the looks other than Flow: View menu entries
    ColumnAct = new QAction(tr("Left &Column"), this);
    ColumnAct->setObjectName("viewLeftColumn");
    ColumnAct->setCheckable(true);
    ColumnAct->setChecked(QSettings().value(ColumnShownKey, true).toBool());
    ColumnAct->setToolTip(tr("Show or hide the column at the left: connections, Query Model and files"));
    connect(ColumnAct, &QAction::toggled, this, [this](bool on)
    {
        QSettings().setValue(ColumnShownKey, on);
        if (ColumnIn && Side)
            Side->setVisible(on);
    });
    SeparateAct = new QAction(tr("&Separate Panels"), this);
    SeparateAct->setObjectName("viewSeparatePanels");
    SeparateAct->setCheckable(true);
    SeparateAct->setChecked(QSettings().value(SeparateKey, false).toBool());
    SeparateAct->setToolTip(tr("Connections, Query Model and files as panels of their own, in place of the column at the left"));
    connect(SeparateAct, &QAction::toggled, this, [this](bool on)
    {
        QSettings().setValue(SeparateKey, on);
        apply();
    });
}

QToolButton *toFlowShell::barButton(QWidget *parent, const QString &icon, const QString &text, QAction *action)
{
    QToolButton *button = new QToolButton(parent);
    button->setObjectName("flowBarButton");
    button->setAutoRaise(true);
    button->setToolButtonStyle(text.isEmpty() ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
    button->setProperty("flowWords", !text.isEmpty());
    button->setText(text.isEmpty() ? text : QStringLiteral(" ") + text);
    button->setIconSize(QSize(17, 17));
    button->setFocusPolicy(Qt::TabFocus);
    Icons << Tinted { button, icon, OnBar };
    if (action)
    {
        // the action stays the one thing that acts and that knows when it can
        button->setToolTip(action->toolTip());
        button->setEnabled(action->isEnabled());
        connect(button, &QToolButton::clicked, action, &QAction::trigger);
        connect(action, &QAction::changed, button, [button, action]()
        {
            button->setEnabled(action->isEnabled());
            button->setToolTip(action->toolTip());
        });
    }
    return button;
}

namespace
{
    // editors and dialogs that are windows of their own: their toolbars follow the workspace too
    QList<QWidget*> otherWindows(QWidget *window)
    {
        QList<QWidget*> found;
        for (QWidget *top : QApplication::topLevelWidgets())
            if (top != window && top->isVisible() && top->inherits("QDialog"))
                found.append(top);
        return found;
    }
}

void toFlowShell::build()
{
    Built = true;
    QMainWindow *window = P.window;

    // ---- the top row: the mark beside the menus, the appearance and the two columns at the right
    Brand = new QWidget(window->menuBar());
    Brand->setObjectName("flowBrand");
    {
        QHBoxLayout *line = new QHBoxLayout(Brand);
        line->setContentsMargins(14, 0, 6, 0);
        line->setSpacing(6);
        BrandMark = new QLabel(Brand);
        line->addWidget(BrandMark);
        QLabel *name = new QLabel(QStringLiteral("TOra"), Brand);
        name->setObjectName("flowBrandName");
        line->addWidget(name);
        line->addSpacing(8);
        line->addWidget(rule(Brand, "flowTopRule"));
    }
    TopRight = new QWidget(window->menuBar());
    TopRight->setObjectName("flowTopRight");
    {
        QHBoxLayout *line = new QHBoxLayout(TopRight);
        line->setContentsMargins(6, 0, 12, 0);
        line->setSpacing(4);
        Look = new QToolButton(TopRight);
        Look->setObjectName("flowLook");
        Look->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        Look->setPopupMode(QToolButton::InstantPopup);
        Look->setIconSize(QSize(17, 17));
        Look->setToolTip(tr("Light or dark for all of TOra"));
        QMenu *choices = new QMenu(Look);
        const auto offer = [this, choices](const QString &text, toLook::Appearance choice)
        {
            QAction *one = choices->addAction(text);
            one->setCheckable(true);
            one->setData(int(choice));
            connect(one, &QAction::triggered, this, [choice]()
            {
                toLook::setAppearance(choice);
                toLook::apply();
                if (toMainWindow *main = toMainWindow::lookup())
                    main->lookChanged();
            });
        };
        offer(tr("Dark"), toLook::Appearance::Dark);
        offer(tr("Light"), toLook::Appearance::Light);
        offer(tr("As the system"), toLook::Appearance::System);
        connect(choices, &QMenu::aboutToShow, this, [choices]()
        {
            for (QAction *one : choices->actions())
                one->setChecked(one->data().toInt() == int(toLook::appearance()));
        });
        Look->setMenu(choices);
        line->addWidget(Look);
        line->addSpacing(8);
        line->addWidget(rule(TopRight, "flowTopRule"));
        line->addSpacing(6);
        LeftToggle = new QToolButton(TopRight);
        LeftToggle->setObjectName("flowTopToggle");
        LeftToggle->setCheckable(true);
        LeftToggle->setChecked(true);
        LeftToggle->setAutoRaise(true);
        LeftToggle->setIconSize(QSize(18, 18));
        LeftToggle->setToolTip(tr("Show or hide the column at the left"));
        line->addWidget(LeftToggle);
        RightToggle = new QToolButton(TopRight);
        RightToggle->setObjectName("flowTopToggle");
        RightToggle->setCheckable(true);
        RightToggle->setAutoRaise(true);
        RightToggle->setIconSize(QSize(18, 18));
        RightToggle->setToolTip(tr("Show or hide the Assistant"));
        line->addWidget(RightToggle);
        Icons << Tinted { LeftToggle, "leftdock", OnTop } << Tinted { RightToggle, "rightdock", OnTop };
    }

    // ---- the command row
    Bar = new QToolBar(tr("Commands"), window);
    Bar->setObjectName("flowCommandBar");
    Bar->setMovable(false);
    Bar->setFloatable(false);
    Bar->toggleViewAction()->setVisible(false);
    {
        QWidget *inner = new QWidget(Bar);
        inner->setObjectName("flowCommands");
        // as narrow as the window gets: the row drops words before it holds the window wide
        inner->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        inner->setMinimumWidth(320);
        QHBoxLayout *line = new QHBoxLayout(inner);
        line->setContentsMargins(14, 0, 14, 0);
        line->setSpacing(3);
        const auto gap = [inner, line]()
        {
            line->addSpacing(9);
            line->addWidget(rule(inner, "flowBarRule"));
            line->addSpacing(9);
        };
        ConnectionChip = new toFlowChip(inner);
        ConnectionChip->setToolTip(P.connection->toolTip());
        QMenu *connections = new QMenu(ConnectionChip);
        connect(connections, &QMenu::aboutToShow, this, [this, connections]()
        {
            connections->clear();
            for (int i = 0; i < P.connection->count(); ++i)
            {
                QAction *one = connections->addAction(P.connection->itemText(i));
                one->setCheckable(true);
                one->setChecked(i == P.connection->currentIndex());
                connect(one, &QAction::triggered, this, [this, i]() { P.connection->setCurrentIndex(i); });
            }
            if (connections->isEmpty())
                connections->addAction(P.newConnection);
        });
        ConnectionChip->setMenu(connections);
        line->addWidget(ConnectionChip);
        gap();
        QLabel *schemaLabel = new QLabel(tr("Schema"), inner);
        schemaLabel->setObjectName("flowBarLabel");
        line->addWidget(schemaLabel);
        line->addSpacing(6);
        SchemaChip = new toFlowChip(inner);
        SchemaChip->setToolTip(P.schema->toolTip());
        QMenu *schemas = new QMenu(SchemaChip);
        connect(schemas, &QMenu::aboutToShow, this, [this, schemas]()
        {
            schemas->clear();
            for (int i = 0; i < P.schema->count(); ++i)
            {
                const QString text = P.schema->itemText(i);
                QAction *one = schemas->addAction(text);
                one->setCheckable(true);
                one->setChecked(i == P.schema->currentIndex());
                // as a choice in the box itself: tools listen to its signals
                connect(one, &QAction::triggered, this, [this, i, text]()
                {
                    P.schema->setCurrentIndex(i);
                    emit P.schema->textActivated(text);
                });
            }
        });
        SchemaChip->setMenu(schemas);
        line->addWidget(SchemaChip);
        gap();
        line->addWidget(barButton(inner, "tick", tr("Commit"), P.commit));
        line->addWidget(barButton(inner, "back", tr("Rollback"), P.rollback));
        gap();
        // the three tools of the row; every other one is under "..."
        const auto tool = [](const char *name) -> QAction*
        {
            for (toTool *one : ToolsRegistrySing::Instance())
                if (one->name() == QLatin1String(name) && one->offered())
                    return one->getAction();
            return nullptr;
        };
        if (QAction *editor = tool("SQL Editor"))
        {
            QToolButton *add = barButton(inner, "plus", tr("SQL Editor"), editor);
            // on the connection chosen in the tree, made the one in front before the action opens it
            connect(add, &QToolButton::pressed, this, [this]() { if (Schema) Schema->takeChosen(); });
            line->addWidget(add);
        }
        P.browser = tool("Schema Browser");
        if (P.browser)
            line->addWidget(barButton(inner, "tables", tr("Schema Browser"), P.browser));
        if (QAction *sessions = tool("Sessions"))
            line->addWidget(barButton(inner, "clock", tr("Sessions"), sessions));
        QToolButton *all = barButton(inner, "more", QString(), nullptr);
        all->setToolTip(tr("All tools"));
        all->setPopupMode(QToolButton::InstantPopup);
        QMenu *tools = new QMenu(all);
        QMenu *utilities = new QMenu(tr("&Utilities"), tools);
        ToolsRegistrySing::Instance().toolsMenu(tools, utilities);
        if (!utilities->isEmpty())
        {
            tools->addSeparator();
            tools->addMenu(utilities);
        }
        tools->setToolTipsVisible(true);
        all->setMenu(tools);
        line->addWidget(all);
        line->addStretch(1);
        line->addWidget(barButton(inner, "folder", QString(), P.open));
        line->addWidget(barButton(inner, "save", QString(), P.save));
        gap();
        line->addWidget(barButton(inner, "search", QString(), P.search));
        // Where the menus are the system's, at the top of the screen, there
        // is no row of ours for the appearance and the two columns: they
        // close this one.
        TopInRow = window->menuBar()->isNativeMenuBar();
        if (TopInRow)
        {
            gap();
            TopRight->setParent(inner);
            TopRight->layout()->setContentsMargins(0, 0, 0, 0);
            line->addWidget(TopRight);
        }
        Bar->addWidget(inner);
        inner->installEventFilter(new toFlowNarrowRow(inner, schemaLabel));
    }
    window->addToolBar(Qt::TopToolBarArea, Bar);
    Bar->hide();

    // ---- the column at the left: one tool above, the rows that choose it below
    Side = new QDockWidget(window);
    Side->setObjectName("flowSidebar");
    Side->setFeatures(QDockWidget::NoDockWidgetFeatures);
    Side->setTitleBarWidget(new QWidget(Side));
    Side->toggleViewAction()->setVisible(false);
    {
        QWidget *column = new QWidget(Side);
        column->setObjectName("flowSide");
        QVBoxLayout *down = new QVBoxLayout(column);
        down->setContentsMargins(0, 0, 0, 0);
        down->setSpacing(0);
        QWidget *head = new QWidget(column);
        head->setObjectName("flowSideHead");
        head->setFixedHeight(45);
        QHBoxLayout *line = new QHBoxLayout(head);
        line->setContentsMargins(16, 0, 8, 0);
        line->setSpacing(0);
        SideName = new QLabel(head);
        SideName->setObjectName("flowSideName");
        line->addWidget(SideName, 1);
        SideAdd = new QToolButton(head);
        SideAdd->setObjectName("flowHeadButton");
        SideAdd->setAutoRaise(true);
        SideAdd->setIconSize(QSize(17, 17));
        SideAdd->setToolTip(tr("New connection"));
        connect(SideAdd, &QToolButton::clicked, P.newConnection, &QAction::trigger);
        Icons << Tinted { SideAdd, "plus", OnHead };
        line->addWidget(SideAdd);
        SideRefresh = new QToolButton(head);
        SideRefresh->setObjectName("flowHeadButton");
        SideRefresh->setAutoRaise(true);
        SideRefresh->setIconSize(QSize(17, 17));
        SideRefresh->setToolTip(tr("Read the objects again"));
        connect(SideRefresh, &QToolButton::clicked, this, [this]() { if (Schema) Schema->reload(); });
        Icons << Tinted { SideRefresh, "refresh", OnHead };
        line->addWidget(SideRefresh);
        down->addWidget(head);
        Pages = new QStackedWidget(column);
        Pages->setObjectName("flowSidePages");
        down->addWidget(Pages, 1);
        QWidget *nav = new QWidget(column);
        nav->setObjectName("flowNav");
        QVBoxLayout *rows = new QVBoxLayout(nav);
        rows->setContentsMargins(0, 0, 0, 0);
        rows->setSpacing(0);
        Rows = new QButtonGroup(this);
        Rows->setExclusive(true);
        const auto row = [this, nav, rows](const QString &icon, const QString &text)
        {
            QToolButton *one = new QToolButton(nav);
            one->setObjectName("flowNavRow");
            one->setCheckable(true);
            one->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
            one->setText(QStringLiteral("  ") + text);
            one->setIconSize(QSize(17, 17));
            one->setFixedHeight(42);
            one->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            one->setProperty("flowName", text);
            Rows->addButton(one, Rows->buttons().size());
            rows->addWidget(one);
            Icons << Tinted { one, icon, OnRow };
        };
        row("db", tr("Connections"));
        row("plan", tr("Query Model"));
        row("folder", tr("Files"));
        // of the column under the other looks only: the workspace has no outline panel
        row("layers", tr("Outline"));
        Rows->button(3)->hide();
        connect(Rows, &QButtonGroup::idClicked, this, &toFlowShell::choosePage);
        down->addWidget(nav);
        Side->setWidget(column);
    }
    window->addDockWidget(Qt::LeftDockWidgetArea, Side);
    Side->hide();
    connect(LeftToggle, &QToolButton::toggled, Side, &QWidget::setVisible);

    // ---- what the assistant may choose here, as the user does with the mouse
    {
        const auto here = [this]() { return In; };
        const auto column = [this]() { return In || ColumnIn; };
        toShellPart *rail = new toShellPart("shell.rail", tr("The page of the column at the left"), toShellPart::Choice, this);
        rail->shown = column;
        rail->options = [this](int)
        {
            QStringList names;
            for (QAbstractButton *row : Rows->buttons())
                if (Pages->widget(Rows->id(row)))   // by the pages there are, not by what shows: the column may be closed
                    names << row->property("flowName").toString();
            return names;
        };
        rail->current = [this]() { return Rows->checkedButton() ? Rows->checkedButton()->property("flowName").toString() : QString(); };
        rail->choose = [this](const QString &wanted)
        {
            for (QAbstractButton *row : Rows->buttons())
                if (Pages->widget(Rows->id(row)) && row->property("flowName").toString().compare(wanted, Qt::CaseInsensitive) == 0)
                {
                    LeftToggle->setChecked(true);
                    if (ColumnIn)
                        ColumnAct->setChecked(true);
                    choosePage(Rows->id(row));
                    return QString();
                }
            return QString("the column has no page \"%1\"").arg(wanted);
        };
        toShellPart *left = new toShellPart("shell.panel.left", tr("The column at the left shows"), toShellPart::Toggle, this);
        left->shown = column;
        left->current = [this]() { return QString((ColumnIn ? ColumnAct->isChecked() : LeftToggle->isChecked()) ? "on" : "off"); };
        left->choose = [this](const QString &wanted)
        {
            if (wanted != "on" && wanted != "off")
                return QString("it is on or off");
            if (ColumnIn)
                ColumnAct->setChecked(wanted == "on");
            else
                LeftToggle->setChecked(wanted == "on");
            return QString();
        };
        toShellPart *right = new toShellPart("shell.panel.right", tr("The Assistant's column shows"), toShellPart::Toggle, this);
        right->shown = here;
        right->current = [this]() { return QString(RightToggle->isChecked() ? "on" : "off"); };
        right->choose = [this](const QString &wanted)
        {
            if (wanted == "off")
                return QString("not done: that hides the Assistant, and with it this conversation from the user; it is theirs to hide");
            if (wanted != "on")
                return QString("it is on or off");
            if (!RightToggle->isChecked())
                RightToggle->click();
            return QString();
        };
    }

    // ---- the status bar: the connection at its left, the message beside it
    Status = new QWidget(window->statusBar());
    Status->setObjectName("flowStatus");
    {
        QHBoxLayout *line = new QHBoxLayout(Status);
        line->setContentsMargins(12, 0, 0, 0);
        line->setSpacing(0);
        const auto gap = [this, line]()
        {
            line->addSpacing(12);
            QFrame *bar = rule(Status, "flowStatusRule");
            bar->setFixedHeight(14);
            line->addWidget(bar);
            line->addSpacing(12);
        };
        State = new QLabel(Status);
        State->setTextFormat(Qt::RichText);
        State->setToolTip(tr("Whether the connection in front is open"));
        line->addWidget(State);
        gap();
        StatusConnection = new QLabel(Status);
        StatusConnection->setToolTip(tr("The connection in front: what is opened next is opened on it"));
        line->addWidget(StatusConnection);
        gap();
        Commit = new QLabel(Status);
        Commit->setObjectName("flowStatusCommit");
        Commit->setToolTip(tr("Whether a statement's changes are committed at once (Auto Commit) or wait for your Commit"));
        line->addWidget(Commit);
        line->addSpacing(20);
        Message = new QLabel(Status);
        Message->setObjectName("flowStatusMessage");
        Message->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        line->addWidget(Message, 1);
    }
    // first of the permanent ones and wide: the bar's own message has no room left, the label shows it
    window->statusBar()->insertPermanentWidget(0, Status, 1);
    Status->hide();
    connect(window->statusBar(), &QStatusBar::messageChanged, Message, &QLabel::setText);
    connect(P.connection, &QComboBox::currentIndexChanged, this, &toFlowShell::refresh);
    connect(&toConnectionRegistrySing::Instance(), &QAbstractItemModel::rowsInserted, this, &toFlowShell::refresh);
    connect(&toConnectionRegistrySing::Instance(), &QAbstractItemModel::rowsRemoved, this, &toFlowShell::refresh);

    for (const auto docklets = toDocklet::docklets(); toDocklet *let : docklets)
    {
        if (let->inherits("toViewConnections"))
            ConnectionsLet = let;
        else if (let->inherits("toQueryModel"))
            ModelLet = let;
        else if (let->inherits("toAssistantDock"))
            AssistantLet = let;
        else if (let->inherits("toViewDirectory"))
            FilesLet = let;
        else if (let->inherits("toCodeOutline"))
            OutlineLet = let;
    }
    if (AssistantLet)
    {
        connect(RightToggle, &QToolButton::clicked, this, [this](bool on) { if (AssistantLet) P.showDocklet(AssistantLet, on); });
        connect(AssistantLet, &QDockWidget::visibilityChanged, this, [this](bool) { if (AssistantLet) RightToggle->setChecked(!AssistantLet->isHidden()); });
    }
    // the panels of the column are pages of it here: their own windows stay away
    for (toDocklet *let : { ConnectionsLet.data(), ModelLet.data(), FilesLet.data(), OutlineLet.data() })
        if (let)
            connect(let, &QDockWidget::visibilityChanged, this, [this, let](bool shown)
            {
                if ((let == OutlineLet ? ColumnIn : In || ColumnIn) && shown)
                {
                    let->hide();
                    // here the strips of tabs at the sides stay: its tab leaves with it
                    if (ColumnIn)
                        QTimer::singleShot(0, this, [this, let]() { if (ColumnIn && let) P.showDocklet(let, false); });
                    choosePage(let == ConnectionsLet ? 0 : let == ModelLet ? 1 : let == FilesLet ? 2 : 3);
                }
            });
}

void toFlowShell::dress()
{
    if (!In)
        return;
    // A maximized window on Windows takes its saved arrangement only when it
    // is first sized, and that drops what was added since: the row of
    // commands is then put back at the top and the column at the left.
    if (P.window->toolBarArea(Bar) == Qt::NoToolBarArea)
    {
        P.window->addToolBar(Qt::TopToolBarArea, Bar);
        Bar->show();
    }
    if (!Side->isFloating() && P.window->dockWidgetArea(Side) == Qt::NoDockWidgetArea)
    {
        const bool shown = !Side->isHidden();
        P.window->addDockWidget(Qt::LeftDockWidgetArea, Side);
        Side->setVisible(shown);
        P.window->resizeDocks({ Side }, { 302 }, Qt::Horizontal);
    }
    const toLookTokens &t = toLook::tokens();
    // every SQL editor's own row stays out of sight; ours stands in its place
    for (QToolBar *own : P.window->findChildren<QToolBar*>())
    {
        if (own->objectName() != QLatin1String("worksheetToolbar") && !own->property("barPlan").isValid())
            continue;
        QWidget *tool = own->parentWidget();
        if (!tool || !tool->layout())
            continue;
        if (!tool->findChild<toFlowSheetBar*>(QString(), Qt::FindDirectChildrenOnly))
        {
            toFlowSheetBar *row = new toFlowSheetBar(own, tool);
            if (QBoxLayout *box = qobject_cast<QBoxLayout*>(tool->layout()))
                box->insertWidget(qMax(0, box->indexOf(own)), row);
            else
                tool->layout()->addWidget(row);
        }
        if (!own->isHidden())
            own->hide();
    }
    // the Schema Browser: its parts where the workspace has them
    for (toBrowser *browser : P.window->findChildren<toBrowser*>())
    {
        toFlowBrowser *frame = browser->findChild<toFlowBrowser*>(QString(), Qt::FindDirectChildrenOnly);
        if (!frame)
            frame = new toFlowBrowser(browser);
        frame->sync();
    }
    // the PL/SQL Editor: its list of code as wide as a list of names, until the user sizes it
    for (QWidget *tool : P.window->findChildren<QWidget*>())
        if (tool->inherits("toPLSQL") && !tool->property("flowSized").toBool() && tool->isVisible())
            if (QSplitter *split = tool->findChild<QSplitter*>(QString(), Qt::FindDirectChildrenOnly); split && split->width() > 600)
            {
                tool->setProperty("flowSized", true);
                split->setSizes({ 270, split->width() - 270 });
            }
    // the import window: room around what it asks and offers
    for (QWidget *pane : P.window->findChildren<QWidget*>(QRegularExpression("^import(Top|Bottom)$")))
        if (!pane->property("flowRoom").isValid() && pane->layout())
        {
            const QMargins was = pane->layout()->contentsMargins();
            pane->setProperty("flowRoom", QVariant::fromValue(was));
            pane->layout()->setContentsMargins(14, pane->objectName() == QLatin1String("importTop") ? 12 : 8, 14,
                                               pane->objectName() == QLatin1String("importTop") ? 8 : 10);
            pane->layout()->setSpacing(8);
        }
    // the grids of every tool
    for (QWidget *space : P.window->findChildren<QWidget*>())
        if (space->inherits("toWorkSpace"))
        {
            toFlowGrids::dress(space);
            toFlowBars::dress(space);
            // a code pane has no frame of its own. The sheet's rule is not enough
            // where the platform's style draws the frame of a scroll area itself.
            for (QFrame *pane : space->findChildren<QFrame*>())
                if (!pane->property("flowFrameWas").isValid() && pane->frameShape() != QFrame::NoFrame
                        && (pane->inherits("QsciScintilla") || pane->inherits("Views::toSqlTextView") || pane->inherits("QPlainTextEdit")))
                {
                    pane->setProperty("flowFrameWas", int(pane->frameShape()));
                    pane->setFrameShape(QFrame::NoFrame);
                }
        }
    for (QWidget *other : otherWindows(P.window))
        toFlowBars::dress(other);
    toFlowBars::dressMenus(P.window->menuBar());
    // the tabs of the tools
    if (!Tabs)
    {
        // the workspace's own bar, not a tool's
        for (QTabBar *bar : P.window->findChildren<QTabBar*>())
            if (bar->parent() && bar->parent()->inherits("toWorkSpace"))
                Tabs = bar;
        if (Tabs)
        {
            // beside the row, not in it: where the row is full it takes room of its own
            NewTab = new QToolButton(Tabs->parentWidget());
            NewTab->setObjectName("flowNewTab");
            NewTab->setAutoRaise(true);
            NewTab->setToolTip(tr("New SQL Editor tab"));
            NewTab->setFixedSize(30, 30);
            NewTab->setIconSize(QSize(17, 17));
            // a title that grows moves the tabs at once: the "+" goes with them
            class Follow : public QObject
            {
                public:
                    Follow(toFlowShell *shell, QObject *parent) : QObject(parent), Shell(shell) {}
                    bool eventFilter(QObject *, QEvent *event) override
                    {
                        if (event->type() == QEvent::Paint || event->type() == QEvent::Resize)
                            Shell->placeNewTab();
                        return false;
                    }
                    toFlowShell *Shell;
            };
            Follow *follow = new Follow(this, NewTab);
            Tabs->installEventFilter(follow);
            Tabs->parentWidget()->installEventFilter(follow);
            connect(NewTab, &QToolButton::clicked, this, [this]()
            {
                // a saved connection chosen in the tree is the one meant: never an
                // editor on the connection that happens to be in front
                if (Schema && Schema->connectChosen())
                    return;
                if (Schema)
                    Schema->takeChosen();
                for (toTool *tool : ToolsRegistrySing::Instance())
                    if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->getAction())
                    {
                        tool->getAction()->trigger();
                        break;
                    }
            });
            restyle();
        }
    }
    if (!Tabs)
        return;
    for (int i = 0; i < Tabs->count(); ++i)
    {
        const bool front = i == Tabs->currentIndex();
        const QString wanted = front ? QStringLiteral("front") : QStringLiteral("back");
        // an outline close mark in place of the style's
        QToolButton *close = qobject_cast<QToolButton*>(Tabs->tabButton(i, QTabBar::RightSide));
        if (!close || close->objectName() != QLatin1String("flowTabClose"))
        {
            close = new QToolButton(Tabs);
            close->setObjectName("flowTabClose");
            close->setAutoRaise(true);
            close->setFixedSize(20, 20);
            close->setIconSize(QSize(13, 13));
            close->setToolTip(tr("Close this tab"));
            QTabBar *bar = Tabs;
            connect(close, &QToolButton::clicked, bar, [bar, close]()
            {
                for (int at = 0; at < bar->count(); ++at)
                    if (bar->tabButton(at, QTabBar::RightSide) == close)
                    {
                        emit bar->tabCloseRequested(at);
                        break;
                    }
            });
            Tabs->setTabButton(i, QTabBar::RightSide, close);
            close->setProperty("flowTone", QString());
        }
        // (the workspace puts a tool's own picture back when a title changes)
        if (close->property("flowTone").toString() != wanted + Tone
                || close->property("flowTabIcon").toLongLong() != Tabs->tabIcon(i).cacheKey())
        {
            close->setProperty("flowTone", wanted + Tone);
            close->setIcon(QIcon(toFlowIcons::pixmap("x", front ? t.soft : t.faint, 13)));
            Tabs->setTabIcon(i, QIcon(toFlowIcons::pixmap("file", front ? t.mint : t.soft, 17)));
            close->setProperty("flowTabIcon", Tabs->tabIcon(i).cacheKey());
        }
    }
    placeNewTab();
}

// The "+" stands behind the last tab. With more tabs than the row holds the
// row gives up its end to it, so that it covers no tab's close mark.
void toFlowShell::placeNewTab()
{
    if (!NewTab || !Tabs || !Tabs->parentWidget())
        return;
    const int whole = Tabs->parentWidget()->width(), room = 34;
    int arrows = 0;
    for (QToolButton *arrow : Tabs->findChildren<QToolButton*>(QString(), Qt::FindDirectChildrenOnly))
        if (arrow->isVisible() && arrow->objectName() != QLatin1String("flowTabClose"))
            arrows += arrow->width();
    int after = Tabs->count() ? Tabs->tabRect(Tabs->count() - 1).right() + 8 : 8;
    const bool crowded = arrows > 0 || after + room > whole;
    const int widest = crowded ? qMax(0, whole - room) : QWIDGETSIZE_MAX;
    if (Tabs->maximumWidth() != widest)
        Tabs->setMaximumWidth(widest);
    if (NewTab->property("flowCrowded").toBool() != crowded)
    {
        NewTab->setProperty("flowCrowded", crowded);
        NewTab->style()->unpolish(NewTab);
        NewTab->style()->polish(NewTab);
    }
    const QSize size = crowded ? QSize(room, Tabs->height()) : QSize(30, 30);
    if (NewTab->size() != size)
        NewTab->setFixedSize(size);
    const QPoint place = Tabs->pos() + QPoint(crowded ? whole - room : after, (Tabs->height() - size.height()) / 2);
    if (NewTab->pos() != place)
        NewTab->move(place);
    NewTab->raise();
    if (NewTab->isHidden() == Tabs->isVisible())
        NewTab->setVisible(Tabs->isVisible());
}

void toFlowShell::undress()
{
    if (Tick)
        Tick->stop();
    for (QWidget *space : P.window->findChildren<QWidget*>())
        if (space->inherits("toWorkSpace"))
        {
            toFlowGrids::undress(space);
            toFlowBars::undress(space);
            for (QFrame *pane : space->findChildren<QFrame*>())
                if (pane->property("flowFrameWas").isValid())
                {
                    pane->setFrameShape(QFrame::Shape(pane->property("flowFrameWas").toInt()));
                    pane->setProperty("flowFrameWas", QVariant());
                }
        }
    for (QWidget *other : otherWindows(P.window))
        toFlowBars::undress(other);
    toFlowBars::undressMenus(P.window->menuBar());
    for (QWidget *pane : P.window->findChildren<QWidget*>(QRegularExpression("^import(Top|Bottom)$")))
        if (pane->property("flowRoom").isValid() && pane->layout())
        {
            pane->layout()->setContentsMargins(pane->property("flowRoom").value<QMargins>());
            pane->layout()->setSpacing(pane->style()->pixelMetric(QStyle::PM_LayoutVerticalSpacing));
            pane->setProperty("flowRoom", QVariant());
        }
    for (toFlowBrowser *frame : P.window->findChildren<toFlowBrowser*>())
    {
        frame->undo();
        frame->deleteLater();
    }
    for (toFlowSheetBar *row : P.window->findChildren<toFlowSheetBar*>())
    {
        if (QToolBar *own = row->bar())
            own->show();
        row->hide();
        row->deleteLater();
    }
    if (Tabs)
    {
        Tabs->setStyleSheet(QString());
        // the style's own close buttons come back with the property
        for (int i = 0; i < Tabs->count(); ++i)
            if (QWidget *close = Tabs->tabButton(i, QTabBar::RightSide); close && close->objectName() == QLatin1String("flowTabClose"))
            {
                Tabs->setTabButton(i, QTabBar::RightSide, nullptr);
                close->deleteLater();
            }
        Tabs->setTabsClosable(false);
        Tabs->setTabsClosable(true);
        Tabs->setMinimumHeight(0);
    }
    delete NewTab;
    if (Tabs)
        Tabs->setMaximumWidth(QWIDGETSIZE_MAX);
    Tabs = nullptr;
}

void toFlowShell::choosePage(int index)
{
    if (!Pages || index < 0 || index >= Pages->count())
        return;
    Pages->setCurrentIndex(index);
    if (QAbstractButton *row = Rows->button(index))
    {
        row->setChecked(true);
        SideName->setText(row->property("flowName").toString());
    }
    SideAdd->setVisible(index == 0);
    SideRefresh->setVisible(index == 0);
    QSettings().setValue(ColumnIn ? ColumnPageKey : FlowPageKey, index);
}

void toFlowShell::fillPages()
{
    if (Pages->count() > 0)
        return;
    // the panels' own contents, as pages; the unfinished one says so
    ModelPage = ModelLet ? ModelLet->widget() : nullptr;
    const auto page = [this](QWidget *content, const QString &missing)
    {
        if (content)
        {
            Pages->addWidget(content);
            return;
        }
        QLabel *note = new QLabel(missing, Pages);
        note->setObjectName("flowSideNote");
        note->setAlignment(Qt::AlignCenter);
        note->setWordWrap(true);
        Pages->addWidget(note);
    };
    // its files are shown as a tree of the workspace's own; the panel keeps its widget
    FilesPage = nullptr;
    // the connections with their objects under them: the panel's rows, drawn as a tree
    Schema = new toFlowConnectionTree(qobject_cast<toViewConnections*>(ConnectionsLet.data()), P.browser, Pages);
    Pages->addWidget(Schema);
    // The Query Model: its tables as cards; the panel's own graph for a
    // query with subqueries, which cards in a row cannot show
    if (toQueryModel *model = qobject_cast<toQueryModel*>(ModelLet.data()); model && ModelPage)
    {
        QStackedWidget *both = new QStackedWidget(Pages);
        both->setObjectName("flowModel");
        QLabel *none = new QLabel(tr("The tables of the query at the cursor,\nand how it joins them"), both);
        none->setObjectName("flowSideNote");
        none->setAlignment(Qt::AlignCenter);
        none->setWordWrap(true);
        QScrollArea *scroll = new QScrollArea(both);
        scroll->setObjectName("flowModelScroll");
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidgetResizable(true);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        toFlowQueryCards *cards = new toFlowQueryCards(scroll);
        scroll->setWidget(cards);
        both->addWidget(none);
        both->addWidget(scroll);
        both->addWidget(ModelPage);
        ModelPage->show();
        model->setStandIn(both);
        connect(model, &toQueryModel::shapeChanged, both, [both, cards](const toQueryShape &shape)
        {
            cards->show(shape);
            both->setCurrentIndex(shape.tables.isEmpty() ? 0 : shape.nested ? 2 : 1);
        });
        Pages->addWidget(both);
    }
    else
        page(ModelPage, tr("No Query Model panel"));
    if (toViewDirectory *files = qobject_cast<toViewDirectory*>(FilesLet.data()))
    {
        toFlowFiles *tree = new toFlowFiles(files, Pages);
        Pages->addWidget(tree);
    }
    else
        page(FilesPage, tr("No panel of files"));
    OutlinePage = nullptr;
    if (toCodeOutline *outline = qobject_cast<toCodeOutline*>(OutlineLet.data()); outline && ColumnIn)
    {
        OutlinePage = outline->widget();
        Pages->addWidget(OutlinePage);
        outline->setStandIn(OutlinePage);
    }
    Rows->button(3)->setVisible(OutlinePage);
}

void toFlowShell::resetColumn(bool shown)
{
    if (!ColumnIn)
    {
        // the workspace's own column, by its button at the top
        if (LeftToggle && shown)
            LeftToggle->setChecked(true);
        return;
    }
    ColumnAct->setChecked(shown);
    choosePage(0);
}

QList<toDocklet*> toFlowShell::columnLets() const
{
    QList<toDocklet*> lets;
    for (toDocklet *let : { ConnectionsLet.data(), ModelLet.data(), FilesLet.data(), OutlineLet.data() })
        if (let)
            lets << let;
    return lets;
}

void toFlowShell::emptyPages()
{
    // the pages go back into their panels
    if (ModelLet && ModelPage)
    {
        ModelLet->setWidget(ModelPage);
        if (toQueryModel *model = qobject_cast<toQueryModel*>(ModelLet.data()))
        {
            model->setStandIn(nullptr);
            model->disconnect(SIGNAL(shapeChanged(toQueryShape)));
        }
    }
    if (FilesLet && FilesPage)
        FilesLet->setWidget(FilesPage);
    if (OutlineLet && OutlinePage)
    {
        OutlineLet->setWidget(OutlinePage);
        if (toCodeOutline *outline = qobject_cast<toCodeOutline*>(OutlineLet.data()))
            outline->setStandIn(nullptr);
    }
    Rows->button(3)->hide();
    Schema = nullptr;
    while (Pages->count())
    {
        QWidget *left = Pages->widget(0);
        Pages->removeWidget(left);
        if (left != ModelPage && left != FilesPage && left != OutlinePage)
            left->deleteLater();
    }
}

void toFlowShell::enter()
{
    QSettings settings;
    QMainWindow *window = P.window;
    if (!settings.value(Framed, false).toBool())
    {
        // the arrangement that was there comes back when Flow is left
        settings.setValue("Look/BeforeFlow/Window", window->saveState());
        for (int i = 0; i < P.sideBars.size(); ++i)
            settings.setValue(QStringLiteral("Look/BeforeFlow/Side%1").arg(i), P.sideBars.at(i)->saveState());
        settings.setValue(Framed, true);
        for (const auto docklets = toDocklet::docklets(); toDocklet *let : docklets)
        {
            P.showDocklet(let, false);
            let->setFloating(false);
        }
        if (AssistantLet)
            P.showDocklet(AssistantLet, true);
    }
    In = true;
    frameAssistant(true);
    for (QToolBar *bar : P.classicBars)
        bar->hide();
    for (toDockbar *bar : P.sideBars)
        bar->setSuppressed(true);
    for (toDocklet *let : { ConnectionsLet.data(), ModelLet.data(), FilesLet.data() })
        if (let)
            let->hide();
    if (!TopInRow)
    {
        window->menuBar()->setCornerWidget(Brand, Qt::TopLeftCorner);
        window->menuBar()->setCornerWidget(TopRight, Qt::TopRightCorner);
        Brand->show();
    }
    TopRight->show();
    Bar->show();
    fillPages();
    Side->show();
    window->resizeDocks({ Side }, { 302 }, Qt::Horizontal);
    if (AssistantLet && !AssistantLet->isHidden())
        window->resizeDocks({ AssistantLet }, { 378 }, Qt::Horizontal);
    LeftToggle->setChecked(true);
    RightToggle->setChecked(AssistantLet && !AssistantLet->isHidden());
    choosePage(qBound(0, settings.value(FlowPageKey, 0).toInt(), Pages->count() - 1));
    // tools come and go: what is new is dressed as it shows up
    if (!Tick)
    {
        Tick = new QTimer(this);
        Tick->setInterval(300);
        connect(Tick, &QTimer::timeout, this, &toFlowShell::dress);
    }
    Tick->start();
    dress();
    Status->show();
    Message->setText(window->statusBar()->currentMessage());
    if (P.memory)
        P.memory->hide();
}

void toFlowShell::leave()
{
    QSettings settings;
    QMainWindow *window = P.window;
    In = false;
    frameAssistant(false);
    settings.setValue(Framed, false);
    Bar->hide();
    Side->hide();
    Status->hide();
    Brand->hide();
    TopRight->hide();
    undress();
    window->menuBar()->setStyleSheet(QString());
    emptyPages();
    if (P.memory)
        P.memory->show();
    for (toDockbar *bar : P.sideBars)
        bar->setSuppressed(false);
    const QByteArray before = settings.value("Look/BeforeFlow/Window").toByteArray();
    if (!before.isEmpty())
    {
        window->restoreState(before);
        for (int i = 0; i < P.sideBars.size(); ++i)
            P.sideBars.at(i)->restoreState(settings.value(QStringLiteral("Look/BeforeFlow/Side%1").arg(i)).toByteArray());
    }
    else
        for (QToolBar *bar : P.classicBars)
            bar->show();
    Bar->hide();
    Side->hide();
}

void toFlowShell::enterColumn()
{
    ColumnIn = true;
    toLook::tokensFromPalette(true);
    // the panels it takes: given back as they were when the column goes
    QStringList shown;
    for (toDocklet *let : columnLets())
        if (let && !let->isHidden())
            shown << let->objectName();
    QSettings().setValue(ColumnPanelsKey, shown);
    for (toDocklet *let : columnLets())
        if (let)
            P.showDocklet(let, false);
    fillPages();
    Side->setVisible(ColumnAct->isChecked());
    // the width it was left with; given again once the window has its size
    const auto widen = [this]()
    {
        if (ColumnIn && Side->isVisible())
            P.window->resizeDocks({ Side }, { QSettings().value(ColumnWidthKey, 302).toInt() }, Qt::Horizontal);
    };
    widen();
    QTimer::singleShot(0, this, widen);
    Side->installEventFilter(this);
    choosePage(qBound(0, QSettings().value(ColumnPageKey, 0).toInt(), Pages->count() - 1));
}

bool toFlowShell::eventFilter(QObject *watched, QEvent *event)
{
    // a width the user gave the column, by its edge
    if (watched == Side && ColumnIn && event->type() == QEvent::Resize && Side->isVisible()
            && QApplication::mouseButtons() & Qt::LeftButton)
        QSettings().setValue(ColumnWidthKey, Side->width());
    return QObject::eventFilter(watched, event);
}

void toFlowShell::leaveColumn()
{
    ColumnIn = false;
    toLook::tokensFromPalette(false);
    Side->removeEventFilter(this);
    Side->hide();
    Side->setStyleSheet(QString());
    emptyPages();
    const QStringList shown = QSettings().value(ColumnPanelsKey).toStringList();
    for (toDocklet *let : columnLets())
        if (let && shown.contains(let->objectName()))
            P.showDocklet(let, true);
}

void toFlowShell::restyleColumn()
{
    // the window's own colors and the icons its panels have in this look
    const toLookTokens &t = toLook::tokens();
    const auto c = [](const QColor &color) { return color.name(); };
    Side->setStyleSheet(QStringLiteral(
        "QWidget#flowSide, QStackedWidget#flowSidePages { background: %1; }"
        "QWidget#flowSideHead { background: %1; border-bottom: 1px solid %2; }"
        "QLabel#flowSideName { color: %3; font-weight: bold; background: transparent; }"
        "QLabel#flowSideNote { color: %4; background: %1; padding: 24px; }"
        "QToolButton#flowHeadButton { background: transparent; border: none; border-radius: 3px; padding: 4px; }"
        "QToolButton#flowHeadButton:hover { background: %5; }"
        "QWidget#flowNav { background: %1; border-top: 1px solid %2; }"
        "QToolButton#flowNavRow { background: %1; color: %3; border: none; border-bottom: 1px solid %2; border-radius: 0;"
        " padding: 0 0 0 17px; text-align: left; }"
        "QToolButton#flowNavRow:hover { background: %5; }"
        "QToolButton#flowNavRow:checked { background: %6; color: %3; border-left: 3px solid %7; padding-left: 14px; font-weight: bold; }"
        "QToolButton#flowNavRow:focus { border-top: 1px solid %7; }")
        .arg(c(t.panel), c(t.line), c(t.ink), c(t.soft), c(t.hover), c(t.on), c(t.mark)));
    const QList<QPointer<toDocklet>> lets { ConnectionsLet, ModelLet, FilesLet, OutlineLet };
    for (int i = 0; i < lets.size(); ++i)
        if (QAbstractButton *row = Rows->button(i); row && lets.at(i))
            row->setIcon(lets.at(i)->icon());
    SideAdd->setIcon(P.newConnection->icon());
    SideRefresh->setIcon(toIcons::icon("refresh"));
    if (Schema)
        Schema->restyle();
    for (toFlowFiles *files : Side->findChildren<toFlowFiles*>())
        files->restyle();
    for (toFlowQueryCards *cards : Side->findChildren<toFlowQueryCards*>())
        cards->update();
}

void toFlowShell::apply()
{
    const bool flow = toLook::theme() == toLook::Theme::Flow;
    const bool column = !flow && !SeparateAct->isChecked();
    ColumnAct->setVisible(!flow);
    ColumnAct->setEnabled(column);
    SeparateAct->setVisible(!flow);
    if ((flow || column) && !Built)
        build();
    if (!Built)
        return;
    // the one in effect goes before the other comes: both take the same panels
    if (!flow && In)
        leave();
    if (!column && ColumnIn)
        leaveColumn();
    if (flow && !In)
        enter();
    if (column && !ColumnIn)
        enterColumn();
    if (In)
    {
        restyle();
        refresh();
    }
    if (ColumnIn)
    {
        restyleColumn();
        refresh();
    }
}

void toFlowShell::restyle()
{
    const toLookTokens &t = toLook::tokens();
    const auto c = [](const QColor &color) { return color.name(); };
    QMenuBar *menus = P.window->menuBar();
    menus->setStyleSheet(QStringLiteral(
        "QMenuBar { background: %1; color: %2; border: none; border-bottom: 1px solid %3; padding: 8px 2px; font-size: 14px; }"
        "QMenuBar::item { background: transparent; color: %2; padding: 7px 11px; border-radius: 5px; font-size: 14px; }"
        "QMenuBar::item:selected, QMenuBar::item:pressed { background: %4; }"
        "QWidget#flowBrand, QWidget#flowTopRight { background: %1; }"
        "QLabel#flowBrandName { color: %2; font-size: 23px; font-weight: 700; background: transparent; }"
        "QFrame#flowTopRule { background: %6; border: none; }"
        "QToolButton#flowLook { background: %5; color: %2; border: 1px solid %6; border-radius: 5px;"
        " padding: 6px 12px; min-width: 62px; font-weight: 600; }"
        "QToolButton#flowLook:hover { background: %4; }"
        "QToolButton#flowLook::menu-indicator { image: none; }"
        "QToolButton#flowTopToggle { background: transparent; border: none; border-radius: 5px; padding: 6px 8px; }"
        "QToolButton#flowTopToggle:hover { background: %4; }")
        .arg(c(t.top), c(t.topInk), c(t.topLine), c(t.topHover), c(t.lookFill), c(t.lookLine)));
    BrandMark->setPixmap(toIcons::application().pixmap(QSize(28, 28)));   // TOra's own icon, in either appearance
    const bool dark = toLook::dark();
    if (TopInRow)
        // in the command row: its colors, not the top row's
        TopRight->setStyleSheet(QStringLiteral(
            "QWidget#flowTopRight { background: transparent; }"
            "QFrame#flowTopRule { background: %2; border: none; }"
            "QToolButton#flowLook { background: %1; color: %3; border: 1px solid %2; border-radius: 5px;"
            " padding: 5px 10px; min-width: 62px; font-weight: 600; }"
            "QToolButton#flowLook:hover { background: %4; }"
            "QToolButton#flowLook::menu-indicator { image: none; }"
            "QToolButton#flowTopToggle { background: transparent; border: none; border-radius: 5px; padding: 6px 8px; }"
            "QToolButton#flowTopToggle:hover { background: %4; }")
            .arg(c(t.paper), c(t.line), c(t.ink), c(t.hover)));
    Look->setIcon(QIcon(toFlowIcons::pixmap(dark ? "moon" : "sun", TopInRow ? t.gold : t.lookIcon, 17)));
    Look->setText(dark ? tr("Dark") : tr("Light"));

    Bar->setStyleSheet(QStringLiteral(
        "QToolBar#flowCommandBar { background: %1; border: none; border-bottom: 1px solid %2; padding: 0; spacing: 0; min-height: 48px; }"
        "QWidget#flowCommands { background: %1; }"
        "QFrame#flowBarRule { background: %2; border: none; }"
        "QLabel#flowBarLabel { color: %3; font-size: 12px; background: transparent; }"
        "QToolButton#flowBarButton { background: transparent; color: %4; border: none; border-radius: 5px; padding: 7px 9px; }"
        "QToolButton#flowBarButton:hover:enabled { background: %5; }"
        "QToolButton#flowBarButton:disabled { color: %6; }"
        "QToolButton#flowBarButton:focus { border: 1px solid %7; padding: 6px 8px; }"
        "QToolButton#flowBarButton::menu-indicator { image: none; }")
        .arg(c(t.panel), c(t.line), c(t.soft), c(t.ink), c(t.hover), c(t.faint), c(t.blue)));

    Side->setStyleSheet(QStringLiteral(
        "QWidget#flowSide, QStackedWidget#flowSidePages { background: %1; }"
        "QWidget#flowSideHead { background: %1; border-bottom: 1px solid %2; }"
        "QLabel#flowSideName { color: %3; font-size: 15px; font-weight: 650; background: transparent; }"
        "QLabel#flowSideNote { color: %4; background: %1; padding: 24px; }"
        "QToolButton#flowHeadButton { background: transparent; border: none; border-radius: 5px; padding: 6px; }"
        "QToolButton#flowHeadButton:hover { background: %5; }"
        "QWidget#flowNav { background: %6; border-top: 1px solid %2; }"
        "QToolButton#flowNavRow { background: %6; color: %3; border: none; border-bottom: 1px solid %2; border-radius: 0;"
        " padding: 0 0 0 17px; font-weight: 570; text-align: left; }"
        "QToolButton#flowNavRow:hover { background: %5; }"
        "QToolButton#flowNavRow:checked { background: %7; color: %8; border-left: 3px solid %8; padding-left: 14px; font-weight: 690; }"
        "QToolButton#flowNavRow:focus { border-top: 1px solid %9; }")
        .arg(c(t.panel), c(t.line), c(t.ink), c(t.soft), c(t.hover), c(t.sub), c(t.on), c(t.mint), c(t.blue)));

    if (AssistantLet)
        AssistantLet->setStyleSheet(QStringLiteral(
            "QWidget#assistantHeader { background: %1; }"
            "QLabel#assistantTitle { color: %3; font-size: 15px; font-weight: 650; background: transparent; padding-right: 8px; }"
            "QToolButton#assistantAgent { color: %4; font-weight: 500; background: transparent; border: none; border-radius: 5px; padding: 5px 7px; }"
            "QToolButton#assistantAgent:hover { background: %5; color: %3; }"
            "QToolButton#assistantNew, QToolButton#assistantReload, QToolButton#assistantMore"
            " { background: transparent; border: none; border-radius: 5px; padding: 6px; }"
            "QToolButton#assistantNew:hover, QToolButton#assistantReload:hover, QToolButton#assistantMore:hover { background: %5; }"
            "QPushButton#assistantStart { background: %6; color: %7; border: 1px solid %6; border-radius: 5px; padding: 6px 14px; font-weight: 600; }"
            "QPushButton#assistantStart:hover { background: %8; border-color: %8; }"
            "QPushButton#assistantContinue { background: transparent; color: %3; border: 1px solid %2; border-radius: 5px; padding: 6px 14px; }"
            "QPushButton#assistantContinue:hover { background: %5; }"
            "QPushButton#assistantStart:focus, QPushButton#assistantContinue:focus { border: 1px solid %9; }")
            .arg(c(t.panel), c(t.line), c(t.ink), c(t.soft), c(t.hover), c(t.mint), dark ? QStringLiteral("#04242b") : QStringLiteral("#ffffff"), c(t.glow), c(t.blue)));

    Tone = dark ? QStringLiteral("dark") : QStringLiteral("light");
    for (toFlowSheetBar *row : P.window->findChildren<toFlowSheetBar*>())
        row->restyle();
    for (QWidget *space : P.window->findChildren<QWidget*>())
        if (space->inherits("toWorkSpace"))
            toFlowBars::restyle(space);
    for (QWidget *other : otherWindows(P.window))
        toFlowBars::restyle(other);
    toFlowBars::restyleMenus(P.window->menuBar());
    for (toFlowBrowser *frame : P.window->findChildren<toFlowBrowser*>())
        frame->restyle();
    for (toFlowFiles *files : P.window->findChildren<toFlowFiles*>())
        files->restyle();
    for (toFlowQueryCards *cards : P.window->findChildren<toFlowQueryCards*>())
        cards->update();
    if (Tabs)
    {
        Tabs->setStyleSheet(QStringLiteral(
            "QTabBar { background: %1; border: none; border-bottom: 1px solid %2; }"
            "QTabBar::tab { background: %1; color: %3; height: 44px; padding: 0 12px 0 14px; margin: 0;"
            " border: none; border-right: 1px solid %2; border-bottom: 1px solid %2; }"
            "QTabBar::tab:hover { color: %4; }"
            "QTabBar::tab:selected { background: %5; color: %4; font-weight: 630; border-bottom: 3px solid %6; }"
            "QToolButton#flowTabClose, QToolButton#flowNewTab { background: transparent; border: none; border-radius: 4px; }"
            "QToolButton#flowTabClose:hover, QToolButton#flowNewTab:hover { background: %7; }")
            .arg(c(t.sub), c(t.line), c(t.soft), c(t.ink), c(t.paper), c(t.mark), c(t.hover)));
        Tabs->setMinimumHeight(45);
        if (NewTab)
        {
            NewTab->setIcon(QIcon(toFlowIcons::pixmap("plus", t.soft, 17)));
            NewTab->setStyleSheet(QStringLiteral(
                "QToolButton#flowNewTab { background: transparent; border: none; border-radius: 4px; }"
                "QToolButton#flowNewTab[flowCrowded=\"true\"] { background: %1; border-radius: 0; border-bottom: 1px solid %2; }"
                "QToolButton#flowNewTab:hover { background: %3; }").arg(c(t.sub), c(t.line), c(t.hover)));
        }
    }

    P.window->statusBar()->setStyleSheet(QStringLiteral(
        "QStatusBar { background: %1; color: %2; border-top: 1px solid %3; min-height: 26px; font-size: 12px; }"
        "QStatusBar::item { border: none; }"
        "QStatusBar QLabel { color: %2; background: transparent; font-size: 12px; }"
        "QFrame#flowStatusRule { background: %3; border: none; }"
        "QLabel#flowStatusCommit { color: %4; }"
        "QLabel#flowStatusCommit[on=\"true\"] { color: %2; }")
        .arg(c(t.panel), c(t.soft), c(t.line), c(t.gold)));

    for (const Tinted &one : std::as_const(Icons))
    {
        if (!one.button)
            continue;
        const int extent = one.button->iconSize().width();
        if (one.role == OnTop)
        {
            QIcon both;
            both.addPixmap(toFlowIcons::pixmap(one.icon, TopInRow ? t.faint : t.topSoft, extent), QIcon::Normal, QIcon::Off);
            both.addPixmap(toFlowIcons::pixmap(one.icon, TopInRow ? t.ink : t.topInk, extent), QIcon::Normal, QIcon::On);
            one.button->setIcon(both);
        }
        else if (one.role == OnRow)
        {
            QIcon both;
            both.addPixmap(toFlowIcons::pixmap(one.icon, t.soft, extent), QIcon::Normal, QIcon::Off);
            both.addPixmap(toFlowIcons::pixmap(one.icon, t.mint, extent), QIcon::Normal, QIcon::On);
            one.button->setIcon(both);
        }
        else
            one.button->setIcon(toFlowIcons::icon(one.icon, one.role == OnHead ? t.soft : t.ink, t.faint, extent));
    }
    ConnectionChip->update();
    SchemaChip->update();
    if (Schema)
        Schema->restyle();
}

void toFlowShell::frameAssistant(bool on)
{
    if (!AssistantLet)
        return;
    // the button of the top row shows and hides the column: no title bar with a close button of its own
    if (on && !AssistantBar)
    {
        AssistantBar = new QWidget(AssistantLet);
        AssistantLet->setTitleBarWidget(AssistantBar);
    }
    else if (!on && AssistantBar)
    {
        AssistantLet->setTitleBarWidget(nullptr);
        delete AssistantBar;
    }
    if (QWidget *head = AssistantLet->findChild<QWidget*>("assistantHeader"))
    {
        if (on)
            head->setFixedHeight(45);
        else
        {
            head->setMinimumHeight(0);
            head->setMaximumHeight(QWIDGETSIZE_MAX);
        }
        if (head->layout())
            head->layout()->setContentsMargins(on ? QMargins(16, 0, 8, 0) : QMargins(6, 3, 4, 3));
        if (QWidget *title = head->findChild<QWidget*>("assistantTitle"))
            title->setVisible(on);
    }
    static const char *const buttons[][3] = { { "assistantNew", "plus", "add" }, { "assistantReload", "refresh", "refresh" }, { "assistantMore", "more", "" } };
    for (const auto &each : buttons)
        if (QToolButton *button = AssistantLet->findChild<QToolButton*>(QLatin1String(each[0])))
        {
            if (on)
            {
                button->setIconSize(QSize(17, 17));
                bool known = false;
                for (const Tinted &one : std::as_const(Icons))
                    known = known || one.button == button;
                if (!known)
                    Icons << Tinted { button, QLatin1String(each[1]), OnHead };
            }
            else
            {
                for (int i = Icons.size() - 1; i >= 0; --i)
                    if (Icons.at(i).button == button)
                        Icons.removeAt(i);
                button->setIconSize(QSize());
                button->setIcon(*each[2] ? toIcons::icon(QLatin1String(each[2])) : QIcon());
            }
        }
    if (!on)
        AssistantLet->setStyleSheet(QString());
}

void toFlowShell::refresh()
{
    if (!In && !ColumnIn)
        return;
    const bool connected = P.connection->count() > 0;
    // The left column lists the schema of the tab in front, in every look.
    // A tool without a schema of its own (the box is off and holds a word for that): the tree keeps what it shows
    if (Schema && (!connected || P.schema->isEnabled()))
    {
        toToolWidget *front = toWorkSpaceSingle::Instance().currentTool();
        Schema->setSchema(connected ? P.schema->currentText() : QString(), connected && front ? &front->connection() : nullptr);
    }
    // what follows is Flow's own
    if (!In)
        return;
    const toLookTokens &t = toLook::tokens();
    // "user@database [version]": the name, and the rest quieter
    QString name = P.connection->currentText(), detail;
    if (const int at = name.indexOf(QLatin1String(" [")); at > 0)
    {
        detail = name.mid(at + 2).chopped(name.endsWith(']') ? 1 : 0);
        name = name.left(at);
    }
    // who and which database; the whole address is in the tooltip and in the tree
    QString brief = name;
    if (connected)
        try
        {
            toConnection &front = toConnectionRegistrySing::Instance().currentConnection();
            QString database = front.database();
            if (const int at = database.lastIndexOf('/'); at >= 0)
                database = database.mid(at + 1);
            if (!front.user().isEmpty() && !database.isEmpty())
                brief = tr("%1 · %2").arg(front.user(), database);
            // the name the user gave it, as the tree and the tabs show it
            if (!front.name().isEmpty())
                brief = front.name();
        }
        catch (...)
        {
        }
    ConnectionChip->set(connected ? brief : tr("Not connected"), connected ? detail : QString(), QString(), true);
    ConnectionChip->setToolTip(connected ? name : QString());
    ConnectionChip->setEnabled(true);
    const QString schema = P.schema->currentText();
    SchemaChip->set(schema.isEmpty() ? tr("none") : schema, QString(), "user", false);
    SchemaChip->setEnabled(connected && P.schema->count() > 0);
    State->setText(QStringLiteral("<span style='color:%1'>&#9679;</span>&nbsp;&nbsp;%2")
                   .arg(connected ? t.live.name() : t.faint.name(), connected ? tr("Connected") : tr("Not connected")));
    StatusConnection->setVisible(connected);
    StatusConnection->setText(name);
    const bool autoCommit = toConfigurationNewSingle::Instance().option(ToConfiguration::Database::AutoCommitBool).toBool();
    if (Commit->property("on").toBool() != autoCommit || Commit->text().isEmpty())
    {
        Commit->setText(autoCommit ? tr("Auto commit on") : tr("Auto commit off"));
        Commit->setProperty("on", autoCommit);
        Commit->style()->unpolish(Commit);
        Commit->style()->polish(Commit);
    }
    Commit->setVisible(connected);
}
