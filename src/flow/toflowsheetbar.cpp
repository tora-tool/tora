// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "flow/toflowsheetbar.h"

#include "flow/toflowicons.h"
#include "tools/toworksheettrace.h"
#include "core/tolooktokens.h"

#include <QtGui/QResizeEvent>
#include <QtWidgets/QLayout>
#include <QtGui/QAction>
#include <QtGui/QPainter>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMenu>
#include <QtWidgets/QToolBar>
#include <QtWidgets/QWidgetAction>

namespace
{
    const int High = 34, Pad = 11, IconExtent = 17, Gap = 8;

    QAction *withRole(QToolBar *bar, QObject *owner, const char *role)
    {
        for (QAction *action : bar->actions())
            if (action->property("barRole").toString() == QLatin1String(role))
                return action;
        // one that the tool keeps off its own row
        if (owner)
            for (QAction *action : owner->findChildren<QAction*>())
                if (action->property("barRole").toString() == QLatin1String(role))
                    return action;
        return nullptr;
    }
}

toFlowBarButton::toFlowBarButton(QAction *action, const QString &icon, const QString &name, Kind kind, QWidget *parent)
    : QToolButton(parent)
    , Action(action)
    , Icon(icon)
    , Name(name)
    , Sort(kind)
{
    setFocusPolicy(Qt::TabFocus);
    setCursor(Qt::ArrowCursor);
    setAutoRaise(true);
    connect(this, &QToolButton::clicked, this, [this]()
    {
        if (Action)
            Action->trigger();
    });
    connect(action, &QAction::changed, this, &toFlowBarButton::follow);
    follow();
}

void toFlowBarButton::follow()
{
    if (!Action)
        return;
    Key = Action->shortcut().toString(QKeySequence::NativeText);
    setEnabled(Action->isEnabled());
    // the row may have put the action under More for want of room
    setVisible(Action->isVisible() && !property("flowDropped").toBool());
    setCheckable(Action->isCheckable());
    setChecked(Action->isChecked());
    setToolTip(Action->toolTip());
    setAccessibleName(Name);
    updateGeometry();
    update();
}

QSize toFlowBarButton::sizeHint() const
{
    QFont strong = font();
    strong.setWeight(Sort == Plain ? QFont::Medium : QFont::DemiBold);
    QFont small = font();
    small.setPointSizeF(small.pointSizeF() * 0.86);
    int wide = Pad * 2;
    if (!Icon.isEmpty())
        wide += IconExtent + (Name.isEmpty() ? 0 : Gap);
    wide += QFontMetrics(strong).horizontalAdvance(Name);
    if (!Key.isEmpty())
        wide += Gap + QFontMetrics(small).horizontalAdvance(Key);
    return QSize(wide, High);
}

void toFlowBarButton::paintEvent(QPaintEvent *)
{
    const toLookTokens &t = toLook::tokens();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool on = isEnabled(), over = on && underMouse(), held = isDown() || isChecked();
    const QRectF box = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QColor text = on ? t.ink : t.faint, quiet = on ? t.soft : t.faint, mark = on ? t.soft : t.faint;
    if (Sort == Primary)
    {
        QColor fill = on ? t.mint : t.hover;
        if (over)
            fill = fill.lighter(110);
        p.setPen(Qt::NoPen);
        p.setBrush(fill);
        p.drawRoundedRect(box, 5, 5);
        text = quiet = mark = on ? t.solid : t.faint;
    }
    else if (Sort == Outlined)
    {
        p.setPen(QPen(on ? t.mark : t.line, 1));
        p.setBrush(over || held ? t.hover : Qt::transparent);
        p.drawRoundedRect(box, 5, 5);
        if (on)
            text = quiet = mark = t.gold;
    }
    else if (over || held)
    {
        p.setPen(Qt::NoPen);
        p.setBrush(held ? t.on : t.hover);
        p.drawRoundedRect(box, 5, 5);
        if (isChecked())
            text = mark = t.mint;
    }
    if (hasFocus())
    {
        p.setPen(QPen(t.blue, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(box, 5, 5);
    }
    int x = Pad;
    if (!Icon.isEmpty())
    {
        p.drawPixmap(QRect(x, (height() - IconExtent) / 2, IconExtent, IconExtent), toFlowIcons::pixmap(Icon, mark, IconExtent));
        x += IconExtent + Gap;
    }
    QFont strong = font();
    strong.setWeight(Sort == Plain ? QFont::Medium : QFont::DemiBold);
    p.setFont(strong);
    p.setPen(text);
    const int named = QFontMetrics(strong).horizontalAdvance(Name);
    p.drawText(QRect(x, 0, named + 2, height()), Qt::AlignVCenter | Qt::AlignLeft, Name);
    x += named + Gap;
    if (!Key.isEmpty())
    {
        QFont small = font();
        small.setPointSizeF(small.pointSizeF() * 0.86);
        p.setFont(small);
        p.setPen(quiet);
        p.drawText(QRect(x, 1, width() - x, height()), Qt::AlignVCenter | Qt::AlignLeft, Key);
    }
}

toFlowSheetBar::toFlowSheetBar(QToolBar *toolbar, QWidget *parent)
    : QWidget(parent)
    , Bar(toolbar)
{
    setObjectName("flowSheetBar");
    setFixedHeight(49);
    QHBoxLayout *row = new QHBoxLayout(this);
    row->setContentsMargins(14, 0, 14, 0);
    row->setSpacing(4);
    QObject *tool = toolbar->parent();
    const auto place = [&](const char *role, const QString &icon, const QString &name, toFlowBarButton::Kind kind) -> toFlowBarButton*
    {
        QAction *action = withRole(toolbar, tool, role);
        if (!action)
            return nullptr;
        toFlowBarButton *button = new toFlowBarButton(action, icon, name, kind, this);
        button->setObjectName(QStringLiteral("flowSheet_") + QLatin1String(role));
        row->addWidget(button);
        Placed << action;
        Parts << Part { button, action, QLatin1String(role), kind == toFlowBarButton::Plain };
        return button;
    };
    const auto rule = [&]()
    {
        QFrame *line = new QFrame(this);
        line->setObjectName("flowSheetRule");
        line->setFixedSize(1, 22);
        row->addSpacing(7);
        row->addWidget(line);
        row->addSpacing(7);
    };
    // The tab's own Commit and Rollback stand with its other actions, named as
    // the tab's: the top bar has the connection's pair. Only a tool with a
    // transaction of its own has these.
    const auto transaction = [&]()
    {
        ThisTab = new QLabel(tr("This tab"), this);
        ThisTab->setObjectName("flowSheetThisTab");
        TabWord = withRole(toolbar, tool, "commit") != nullptr;
        ThisTab->setVisible(TabWord);
        if (!TabWord)
            return;
        rule();
        row->addWidget(ThisTab);
        row->addSpacing(2);
        place("commit", "tick", tr("Commit"), toFlowBarButton::Plain);
        place("rollback", "back", tr("Rollback"), toFlowBarButton::Plain);
    };
    // A tool that names its own row (barPlan on its toolbar: roles in order,
    // "|" a rule) has each action say its icon, name and weight
    const QStringList plan = toolbar->property("barPlan").toStringList();
    if (!plan.isEmpty())
    {
        for (const QString &role : plan)
        {
            if (role == QLatin1String("|"))
            {
                rule();
                continue;
            }
            QAction *action = withRole(toolbar, tool, role.toLatin1().constData());
            if (!action)
                continue;
            const QString weight = action->property("barKind").toString();
            place(role.toLatin1().constData(), action->property("barIcon").toString(), action->property("barName").toString(),
                  weight == QLatin1String("primary") ? toFlowBarButton::Primary
                  : weight == QLatin1String("outlined") ? toFlowBarButton::Outlined : toFlowBarButton::Plain);
            if (weight == QLatin1String("primary"))
                row->addSpacing(4);
        }
    }
    else
    {
        // Flow hides the native toolbar. Keep the same Stop action ahead
        // of optional commands, and out of More even in a narrow window.
        if (auto *trace = tool->findChild<toWorksheetTrace *>())
        {
            auto *button = trace->createToolbarStop(this);
            row->addWidget(button);
            Placed << button->defaultAction();
            connect(trace, &toWorksheetTrace::stopOnToolbar, this, &toFlowSheetBar::fit);
        }
        place("run", "run", tr("Run"), toFlowBarButton::Primary);
        row->addSpacing(4);
        place("debug", "bug", tr("Debug"), toFlowBarButton::Outlined);
        place("script", "script", tr("Run script"), toFlowBarButton::Plain);
        place("explain", "plan", tr("Explain"), toFlowBarButton::Plain);
        place("stop", "stop", QString(), toFlowBarButton::Plain);
        transaction();
        rule();
        place("focus", "focus", tr("Focus"), toFlowBarButton::Plain);
        place("sqlTrace", {}, tr("SQL Trace"), toFlowBarButton::Plain);
    }
    if (!ThisTab)
        transaction();
    More = new QToolButton(this);
    More->setObjectName("flowSheetMore");
    More->setAutoRaise(true);
    More->setToolTip(tr("More of this tab"));
    More->setPopupMode(QToolButton::InstantPopup);
    More->setFixedSize(High, High);
    More->setIconSize(QSize(IconExtent, IconExtent));
    MoreMenu = new QMenu(More);
    More->setMenu(MoreMenu);
    connect(MoreMenu, &QMenu::aboutToShow, this, &toFlowSheetBar::fillMore);
    row->addWidget(More);
    row->addStretch(1);
    // what the tool says about its session
    Keeps = new QLabel(this);
    Keeps->setObjectName("flowSheetKeeps");
    Keeps->hide();
    row->addWidget(Keeps);
    if (QLabel *said = toolbar->findChild<QLabel*>("worksheetKeepsSession"))
        for (QAction *action : toolbar->actions())
            if (toolbar->widgetForAction(action) == said)
            {
                Keeps->setText(said->text());
                Keeps->setToolTip(said->toolTip());
                Keeps->setVisible(action->isVisible());
                connect(action, &QAction::changed, Keeps, [this, action]() { Keeps->setVisible(action->isVisible()); });
                Placed << action;
            }
    restyle();
}

void toFlowSheetBar::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    fit();
}

void toFlowSheetBar::fit()
{
    if (!layout())
        return;
    const auto tooWide = [this]()
    {
        layout()->invalidate();
        // room for each button as it wants to be drawn, not as far as it can be squeezed
        return layout()->sizeHint().width() > width();
    };
    Dropped.clear();
    for (const Part &part : std::as_const(Parts))
        if (part.button && part.action)
        {
            part.button->setProperty("flowDropped", false);
            part.button->setVisible(part.action->isVisible());
        }
    ThisTab->setVisible(TabWord);
    // first the words before Commit and Rollback, then the lesser actions
    // from the right, then the outlined ones; never the first action, Stop
    // or the transaction's two
    if (tooWide())
        ThisTab->setVisible(false);
    for (int round = 0; round < 2; ++round)
        for (int i = Parts.size() - 1; i > 0 && tooWide(); --i)
        {
            const Part &part = Parts.at(i);
            if (!part.button || part.button->isHidden() || part.plain != (round == 0)
                || part.role == QLatin1String("stop") || part.role == QLatin1String("commit") || part.role == QLatin1String("rollback"))
                continue;
            part.button->setProperty("flowDropped", true);
            part.button->setVisible(false);
            Dropped.prepend(part.action);
        }
}

void toFlowSheetBar::fillMore()
{
    MoreMenu->clear();
    if (!Bar)
        return;
    // what the row had no room for comes first
    for (QAction *action : std::as_const(Dropped))
        MoreMenu->addAction(action);
    if (!Dropped.isEmpty())
        MoreMenu->addSeparator();
    // everything else of the tool's row, in its order
    bool rule = false;
    for (QAction *action : Bar->actions())
    {
        if (action->isSeparator())
        {
            rule = !MoreMenu->isEmpty();
            continue;
        }
        if (Placed.contains(action) || !action->isVisible() || qobject_cast<QWidgetAction*>(action))
            continue;
        if (action->text().isEmpty() && action->toolTip().isEmpty())
            continue;
        if (rule)
            MoreMenu->addSeparator();
        rule = false;
        MoreMenu->addAction(action);
    }
}

void toFlowSheetBar::paintEvent(QPaintEvent *)
{
    const toLookTokens &t = toLook::tokens();
    QPainter p(this);
    p.fillRect(rect(), t.paper);
    p.setPen(t.line);
    p.drawLine(0, height() - 1, width(), height() - 1);
}

void toFlowSheetBar::restyle()
{
    const toLookTokens &t = toLook::tokens();
    const auto c = [](const QColor &color) { return color.name(); };
    More->setIcon(QIcon(toFlowIcons::pixmap("more", t.soft, IconExtent)));
    setStyleSheet(QStringLiteral(
        "QLabel#flowSheetThisTab { color: %1; background: transparent; }"
        "QLabel#flowSheetKeeps { color: %2; background: transparent; }"
        "QFrame#flowSheetRule { background: %3; border: none; }"
        "QToolButton#flowSheetMore { background: transparent; border: none; border-radius: 5px; }"
        "QToolButton#flowSheetMore:hover, QToolButton#flowSheetMore:pressed { background: %4; }"
        "QToolButton#flowSheetMore::menu-indicator { image: none; }")
        .arg(c(t.soft), c(t.gold), c(t.line), c(t.hover)));
    update();
}
