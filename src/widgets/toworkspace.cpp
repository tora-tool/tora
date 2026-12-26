
/* BEGIN_COMMON_COPYRIGHT_HEADER
 *
 * TOra - An Oracle Toolkit for DBA's and developers
 *
 * Shared/mixed copyright is held throughout files in this product
 *
 * Portions Copyright (C) 2000-2001 Underscore AB
 * Portions Copyright (C) 2003-2005 Quest Software, Inc.
 * Portions Copyright (C) 2004-2013 Numerous Other Contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation;  only version 3 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * https://www.gnu.org/licenses/.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#include "core/toconnectionlabel.h"
#include "widgets/toworkspace.h"
#include <QPointer>
#include "core/tosingletonimpl.h"
#include "widgets/totoolwidget.h"
#include "core/totool.h"
#include "core/toconnection.h"
#include "core/toglobalevent.h"
#include "core/utils.h"
#include "ts_log/ts_log_utils.h"

#include <QTabBar>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QLabel>
#include <QtCore/QVariant>
#include <QtCore/QHash>
#include <QtCore/QSet>
#include <QtGui/QPixmap>
#include <QtGui/QIcon>

toWorkSpace::toWorkSpace(QWidget *parent)
    : QWidget(parent)
    , m_lastWidget(NULL)
{
    //setAutoFillBackground(true);
    //setPalette(QPalette(Qt::white));


    QVBoxLayout *vbox = new QVBoxLayout(this);
    vbox->setSpacing(0);
    vbox->setContentsMargins(0, 0, 0, 0);

    m_tabBar = new QTabBar(this);
    m_tabBar->setObjectName(QString::fromUtf8("MainToolBar"));
    m_tabBar->setTabsClosable(true);
    m_tabBar->setMovable(true);
    // as wide as what they say, not stretched over the window; when they
    // do not fit they scroll: a title cut to a letter names nothing
    m_tabBar->setExpanding(false);
    m_tabBar->setUsesScrollButtons(true);
    m_tabBar->setElideMode(Qt::ElideNone);
    // a closed tab gives way to the one used before it, not to its neighbor (which may be another connection's)
    m_tabBar->setSelectionBehaviorOnRemove(QTabBar::SelectPreviousTab);
    m_tabBar->setFocusPolicy(Qt::NoFocus);
    connect(m_tabBar, &QTabBar::currentChanged   , this, &toWorkSpace::slotCurrentIndexChanged);
    connect(m_tabBar, &QTabBar::tabMoved     , this, &toWorkSpace::slotTabMoved);
    connect(m_tabBar, &QTabBar::tabCloseRequested, this, &toWorkSpace::slotTabCloseRequested);

    vbox->addWidget(m_tabBar);

    m_stackedWidget = new QStackedWidget(this);
    m_tabBar->setObjectName(QString::fromUtf8("ToolWidgetArea"));
    QWidget *page = new QWidget();
    page->setObjectName(QString::fromUtf8("page"));
    m_stackedWidget->addWidget(page);

    vbox->addWidget(m_stackedWidget);

#if defined(TORA_EXPERIMENTAL)
    m_label = new QLabel("Blablabla", this);
    vbox->addWidget(m_label);
#endif
}

void toWorkSpace::addToolWidget(toToolWidget *toolWidget)
{
    Q_ASSERT_X(!m_toolsRegistry.contains(toolWidget), qPrintable(__QHERE__), "Tool window already added");
    // Create the tab and the stacked widget
    ToolIndex i;
    i.WidgetIndex = m_stackedWidget->addWidget(toolWidget);
    i.TabBarIndex = m_tabBar->insertTab(m_tabBar->count(), toolWidget->windowTitle()); // note this emits currentIndexChanged
    m_toolsRegistry.insert(toolWidget, i);

    m_tabBar->setTabIcon(i.TabBarIndex, toolWidget->tool().toolIcon());

    // associate the tab with some useful QVariant data
    QVariant data = QVariant::fromValue(static_cast<QWidget*>(toolWidget));
    m_tabBar->setTabData(i.TabBarIndex, data);
    retitle();
    // the tab bar made the first tab current as it was inserted, before it
    // had its widget (slotCurrentIndexChanged did nothing then)
    if (m_tabBar->currentIndex() == i.TabBarIndex)
    {
        m_lastWidget = toolWidget;
        m_stackedWidget->setCurrentWidget(m_lastWidget);
        emit activeToolChaged(toolWidget); // => toTool::slotWindowActivated
        ///toolWidget->setFocus(); //(does not work for unknown reason - toTool::slotWindowActivated should handle this)
    }
    else
    {
        m_tabBar->setCurrentIndex(i.TabBarIndex); // also sometimes called from m_tabBar->insertTab
    }

    connect(toolWidget, &toToolWidget::toolCaptionChanged, this, [this, toolWidget]() { slotToolCaptionChanged(toolWidget); });

    Q_ASSERT_X(m_lastWidget != NULL, qPrintable(__QHERE__), "Tool widgets list corrupted");
    toGlobalEventSingle::Instance().toolWidgetAdded(toolWidget);
}

void toWorkSpace::slotCurrentIndexChanged(int idx)
{
    if (idx == -1)
        return; // no tab opened

    QWidget *wp = m_tabBar->tabData(idx).value<QWidget*>();
    toToolWidget *w  = dynamic_cast<toToolWidget*>(wp);
    if (w)
    {
        ToolIndex i = m_toolsRegistry.value(w);
        if (i.TabBarIndex != idx) // Some tool was closed and numerical indexes were shifted
        {
            i.TabBarIndex = idx;
            i.WidgetIndex = m_stackedWidget->indexOf(w);
            m_toolsRegistry.insert(w, i);
        }

        m_lastWidget = w;
        int WidgetIndex = m_toolsRegistry.value(w).WidgetIndex;
        m_stackedWidget->setCurrentWidget(m_lastWidget);
        emit activeToolChaged(w);  // => toTool::slotWindowActivated
        ///w->setFocus(); // (does not work for unknown reason - toTool::slotWindowActivated should handle this)
    }
    else
    {
        // w == NULL => this was called from insertTab
        // new tab was added but so far it has NO widget
        // and also has no UserData
        // NOTE: this applies to 0th tab only
        //Q_ASSERT_X(false, (__HERE__).c_str(), "No tool widget for index");
        m_lastWidget = NULL;
    }

#if defined(TORA_EXPERIMENTAL)
    m_label->setText(QString("%1").arg(idx));
#endif
}

void toWorkSpace::slotTabMoved(int from, int to)
{
#if defined(TORA_EXPERIMENTAL)
    m_label->setText(QString("%1 %2").arg(from).arg(to));
#endif

    toToolWidget *w  = dynamic_cast<toToolWidget*>(m_tabBar->tabData(to).value<QWidget*>());
    if (!w)
        return;

    ToolIndex i = m_toolsRegistry.value(w);
    if (i.TabBarIndex != to) // Some tool was closed and numerical indexes were shifted
    {
        i.TabBarIndex = to;
        i.WidgetIndex = m_stackedWidget->indexOf(w);
        m_toolsRegistry.insert(w, i);
    }
    toGlobalEventSingle::Instance().toolWidgetsReordered();
}

// A dialog in close() can let another tab close or move before this one.
static int currentTabIndex(QTabBar *bar, toToolWidget *tool)
{
    for (int index = 0; index < bar->count(); ++index)
        if (bar->tabData(index).value<QWidget*>() == tool)
            return index;
    return -1;
}

void toWorkSpace::slotTabCloseRequested(int idx)
{
    toToolWidget *w = dynamic_cast<toToolWidget*>(m_tabBar->tabData(idx).value<QWidget*>());
    Q_ASSERT_X(w != NULL, qPrintable(__QHERE__), "Trying to close non-existing tab");

    m_tabBar->setCurrentIndex(idx); // show tab before showing Save dialog
    QPointer<toToolWidget> alive(w);
    if (w->close())
    {
        if (!alive || (idx = currentTabIndex(m_tabBar, w)) < 0)
            return;
        m_lastWidget = NULL;
        m_stackedWidget->removeWidget(w);
        m_tabBar->removeTab(idx);            // this may emit currentChanged => m_lastWidget will be overwritten

        int i = m_toolsRegistry.remove(w);
        Q_ASSERT_X(i == 1, qPrintable(__QHERE__), "m_toolsRegistry.remove() <> 1");

        delete w;
        retitle();
#if defined(TORA_EXPERIMENTAL)
        m_label->setText(QString("*%1->%2").arg(idx).arg(m_tabBar->currentIndex()));
#endif
        toGlobalEventSingle::Instance().toolWidgetRemoved(w);
    }
}

void toWorkSpace::slotToolCaptionChanged(QWidget *w)
{
    toToolWidget *tool = dynamic_cast<toToolWidget*>(w);
    Q_ASSERT_X(tool != NULL, qPrintable(__QHERE__), "signal has unknown source");

    retitle();
    //m_tabBar->setTabIcon(index, tool->windowIcon());
}

void toWorkSpace::retitle()
{
    struct Tab { int index; QString whole, connection, user, database, name, kind, host, key; };
    QList<Tab> tabs;
    QSet<QString> connections;
    for (int at = 0; at < m_tabBar->count(); ++at)
    {
        toToolWidget *window = dynamic_cast<toToolWidget*>(m_tabBar->tabData(at).value<QWidget*>());
        if (!window || !m_toolsRegistry.contains(window))
            continue;
        Tab tab { at, window->windowTitle(), QString(), QString(), QString(), QString(), QString(), QString(), QString() };
        try
        {
            const toConnection &connection = window->connection();
            tab.connection = connection.description();
            tab.user = connection.user();
            tab.database = connection.database();
            tab.name = connection.name();
            // Oracle folds a login's name to upper case; the others keep it as typed
            if (connection.providerIs("Oracle"))
                tab.user = tab.user.toUpper();
            tab.kind = connection.providerIs("Oracle") ? QStringLiteral("Oracle") : connection.providerIs("QPSQL") ? QStringLiteral("PostgreSQL")
                       : connection.providerIs("QMYSQL") ? (connection.mariaDb() ? QStringLiteral("MariaDB") : QStringLiteral("MySQL"))
                       : connection.provider();
            tab.host = connection.host();
            tab.key = QString::number(quintptr(&connection), 16);
            // by the connection itself: two logins to one database on two servers read alike
            connections << QString::number(quintptr(&connection), 16);
        }
        catch (...)
        {
            // a window of no connection: its title as it is
        }
        tabs << tab;
    }
    // Two connections that read alike as user@database are told apart by
    // the kind of database, and by the server where that is the same too
    const auto brief = [](const Tab &tab) { return tab.user + QLatin1Char('@') + tab.database.section(QLatin1Char('/'), -1); };
    QHash<QString, QSet<QString>> alike, alikeOfKind;
    for (const Tab &tab : std::as_const(tabs))
        if (tab.name.isEmpty() && !tab.key.isEmpty())
        {
            alike[brief(tab)] << tab.key;
            alikeOfKind[brief(tab) + QLatin1Char('|') + tab.kind] << tab.key;
        }
    // the order the connections were met in, for those that name no server
    QHash<QString, int> serverNumbers;
    for (const Tab &tab : std::as_const(tabs))
        if (!tab.key.isEmpty() && !serverNumbers.contains(tab.key))
            serverNumbers.insert(tab.key, serverNumbers.size() + 1);
    for (const Tab &tab : std::as_const(tabs))
    {
        if (tab.index < 0 || tab.index >= m_tabBar->count())
            continue;
        QString text = tab.whole;
        if (!tab.connection.isEmpty() && text.startsWith(tab.connection + QLatin1Char(' ')))
        {
            text = text.mid(tab.connection.size() + 1);
            // the service of "//host:1521/SERVICE", the alias of a TNS name
            const QString database = tab.database.section(QLatin1Char('/'), -1);
            if (connections.size() > 1)
            {
                QString who = tab.user + QLatin1Char('@') + database;
                if (alikeOfKind.value(brief(tab) + QLatin1Char('|') + tab.kind).size() > 1)
                    who += QStringLiteral(" (%1)").arg(toConnectionLabel::server(tab.host, tab.database, serverNumbers.value(tab.key)));
                else if (alike.value(brief(tab)).size() > 1)
                    who += QStringLiteral(" (%1)").arg(tab.kind);
                text = tab.name.isEmpty() ? QStringLiteral("%1: %2").arg(who, text) : QStringLiteral("%1: %2").arg(tab.name, text);
            }
        }
        if (m_tabBar->tabText(tab.index) != text)
            m_tabBar->setTabText(tab.index, text);
        if (m_tabBar->tabToolTip(tab.index) != tab.whole)
            m_tabBar->setTabToolTip(tab.index, tab.whole);
    }
}

QList<toToolWidget*> toWorkSpace::toolWindowList() const
{
    QList<toToolWidget*> retval;
    for (int idx = 0; idx < m_tabBar->count(); idx++)
    {
        toToolWidget *w = dynamic_cast<toToolWidget*>(m_tabBar->tabData(idx).value<QWidget*>());
        if (w)
            retval << w;
    }
    return retval;
}

toToolWidget* toWorkSpace::currentTool() const
{
    int idx = m_tabBar->currentIndex();
    if (idx == -1)
        return NULL;
    toToolWidget *w = dynamic_cast<toToolWidget*>(m_tabBar->tabData(idx).value<QWidget*>());
    return w;
}

void toWorkSpace::setCurrentTool(toToolWidget* tool)
{
    Q_ASSERT_X(tool != NULL, qPrintable(__QHERE__), "Tool widget == NULL");
    int idx = -1;
    for (int i = 0; i < m_tabBar->count(); i++)
    {
        toToolWidget *w = dynamic_cast<toToolWidget*>(m_tabBar->tabData(i).value<QWidget*>());
        if (tool == w)
        {
            idx = i;
            break;
        }
    }
    if (idx == -1)
        return;

    ToolIndex i = m_toolsRegistry.value(tool);
    if (i.TabBarIndex != idx) // Some tool was closed and numerical indexes were shifted
    {
        i.TabBarIndex = idx;
        i.WidgetIndex = m_stackedWidget->indexOf(tool);
        m_toolsRegistry.insert(tool, i);
    }

    m_lastWidget = tool;
    int WidgetIndex = m_toolsRegistry.value(tool).WidgetIndex;
    m_stackedWidget->setCurrentWidget(m_lastWidget);
    m_tabBar->setCurrentIndex(idx);
    emit activeToolChaged(tool);  // => toTool::slotWindowActivated
}

bool toWorkSpace::closeToolWidget(toToolWidget* tool)
{
    Q_ASSERT_X(tool != NULL, qPrintable(__QHERE__), "Tool widget == NULL");
    int idx = -1;
    for (int i = 0; i < m_tabBar->count(); i++)
    {
        toToolWidget *w = dynamic_cast<toToolWidget*>(m_tabBar->tabData(i).value<QWidget*>());
        if (tool == w)
        {
            idx = i;
            break;
        }
    }
    Q_ASSERT_X(idx != -1, qPrintable(__QHERE__), "Unknown Tool widget to close");

    ToolIndex i = m_toolsRegistry.value(tool);
    m_tabBar->setCurrentIndex(idx); // show tab before showing Save dialog
    QPointer<toToolWidget> alive(tool);
    if (tool->close())
    {
        if (!alive || (idx = currentTabIndex(m_tabBar, tool)) < 0)
            return true;
        // before the tab goes: removing it makes the next tab current, and
        // that one is the last widget then (as in slotTabCloseRequested)
        m_lastWidget = NULL;
        m_stackedWidget->removeWidget(tool);
        m_tabBar->removeTab(idx);

        int i = m_toolsRegistry.remove(tool);
        Q_ASSERT_X(i == 1, qPrintable(__QHERE__), "m_toolsRegistry.remove() <> 1");

        delete tool;
        retitle();
#if defined(TORA_EXPERIMENTAL)
        m_label->setText(QString("*%1").arg(idx));
#endif

        toGlobalEventSingle::Instance().toolWidgetRemoved(tool);

        return true;
    }
    return false;
}

void toWorkSpace::closeAllToolWidgets()
{
    // 1st close the current tool window
    toToolWidget *tool;
    while ((tool = currentTool()) != NULL)
    {
        if (closeToolWidget(tool))
            continue;
        break;
    }
}

// The only instance, see core/tosingleton.h
template class toSingleton<toWorkSpace, toSingletonNoDestroy>;
