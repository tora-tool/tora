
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

//
// C++ Implementation: toTool, toToolWidget, toConnectionWidget
//

#include "core/totool.h"

#include <QToolButton>
#include <QtCore/QCoreApplication>
#include "core/toicons.h"
#include "core/tosingletonimpl.h"
#include "core/utils.h"
#include "core/tologger.h"

#include "core/toconnection.h"
#include "core/toconnectionregistry.h"
#include "widgets/toworkspace.h"
#include "core/tomainwindow.h"
#include "core/toconfiguration.h"
#include "core/toglobalevent.h"
#include "core/toglobalconfiguration.h"

#include <QToolBar>
#include <QMenu>
#include <QBoxLayout>
#include <QAction>
#include <QComboBox>
#include <QtCore/QtDebug>
#include <QSpinBox>
#include <QLineEdit>
#include <QCheckBox>

// A little magic to get lrefresh to work and get a check on qApp
#undef QT_TRANSLATE_NOOP
#define QT_TRANSLATE_NOOP(x,y) QTRANS(x,y)

QString const& toTool::name() const
{
    return Name;
}

QString const& toTool::key() const
{
    return Key;
}

const int toTool::priority() const
{
    return Priority;
}

const char *toTool::iconName(void)
{
    return NULL;
}

toTool::toTool(int priority, const char *name)
    : Name(name),
      Priority(priority),
      toolAction(0)
{
    Key = QString::asprintf("%05d%s", priority, name);
    ToolsRegistrySing::Instance().insert(Key, this);
}

toTool::~toTool()
{
    ToolsRegistrySing::Instance().erase(ToolsRegistrySing::Instance().find(Key));
}

QIcon toTool::toolIcon()
{
    const char *name = iconName();
    return name ? toIcons::icon(QString::fromLatin1(name)) : QIcon();
}

toToolWidget* toTool::createWindow()
{
    toToolWidget *newWin = NULL;
    try
    {
        toConnection &conn = toConnectionRegistrySing::Instance().currentConnection();

        if (!canHandle(conn))
            throw QString("The tool %1 doesn't support the current database").arg(QString(name()));

        newWin = toolWindow(NULL, conn);
        // Some tools like toOutput return NULL if there is one window for session opened
        if (newWin)
            toWorkSpaceSingle::Instance().addToolWidget(newWin);
    }
    TOCATCH;

    return newWin;
}


bool toTool::canHandle(const toConnection &conn)
{
#ifdef TORA3_CONNECTION
    return (conn.providerIs("Oracle"));
#endif
    return true;
}

bool toTool::offered() const
{
    return !switchedOff()
           && (!needsDiagnosticsPack()
               || toConfigurationNewSingle::Instance().option(ToConfiguration::Global::DiagnosticsPackBool).toBool());
}

QAction* toTool::getAction(void)
{
    if (toolAction)
        return toolAction;

    toolAction = new QAction(toMainWindow::lookup());
    toolAction->setIcon(toolIcon());
    if (menuItem())
        toolAction->setText(menuItem());
    if (toolbarTip())
        toolAction->setToolTip(needsDiagnosticsPack()
                               ? qApp->translate("toTool", "%1\nNeeds a license for the Oracle Diagnostics Pack.").arg(QString::fromLatin1(toolbarTip()))
                               : QString::fromLatin1(toolbarTip()));

    connect(toolAction, &QAction::triggered, this, &toTool::createWindow);

    return toolAction;
}

void toTool::enableAction(bool en)
{
    getAction()->setEnabled(en);
}

void toTool::enableAction(toConnection const& conn)
{
    enableAction(canHandle(conn));
}

void toTool::setActionVisible(toConnection &conn)
{
    getAction()->setVisible(canHandle(conn));
}

void toTool::setActionVisible(bool en)
{
    getAction()->setVisible(en);
}

QToolBar* toToolsRegistry::toolsToolbar(QToolBar *toolbar, bool compact) const
{
    if (!toolbar)
        return toolbar;

    try
    {
        int lastPriorityPix = 0;
        QMap<QString, QVariant> cfgTools = toConfigurationNewSingle::Instance().option(ToConfiguration::Main::ToolsMap).toMap();

        if (compact)
        {
            // The tools used most, then one button with all of them, in the
            // groups of the Database menu. A tool switched off in the
            // preferences, or not offered (the debugger until it is
            // enabled), has no button here either.
            static const char *const most[] = { "SQL Editor", "Schema Browser", "PL/SQL Editor", "Sessions", "Import Table Data", "PL/SQL Debugger" };
            for (const char *name : most)
                for (super::const_iterator i = super::begin(); i != super::end(); ++i)
                    if (i.value()->name() == QLatin1String(name) && i.value()->iconName() && i.value()->offered()
                            && cfgTools.value(i.key(), true).toBool())
                        toolbar->addAction(i.value()->getAction());
            toolbar->addSeparator();
            QToolButton *all = new QToolButton(toolbar);
            all->setObjectName("allToolsButton");
            all->setText(QCoreApplication::translate("toToolsRegistry", "Tools") + QString::fromUtf8(" \u25be"));
            all->setStyleSheet("QToolButton::menu-indicator { image: none; width: 0px; }");
            all->setToolTip(QCoreApplication::translate("toToolsRegistry", "All tools"));
            all->setToolButtonStyle(Qt::ToolButtonTextOnly);
            all->setPopupMode(QToolButton::InstantPopup);
            all->setAutoRaise(true);
            QMenu *menu = new QMenu(all);
            QMenu *utilities = new QMenu(QCoreApplication::translate("toToolsRegistry", "&Utilities"), menu);
            toolsMenu(menu, utilities);
            if (!utilities->isEmpty())
            {
                menu->addSeparator();
                menu->addMenu(utilities);
            }
            menu->setToolTipsVisible(true);
            all->setMenu(menu);
            toolbar->addWidget(all);
            return toolbar;
        }

        for (super::const_iterator i = super::begin(); i != super::end(); ++i)
        {
            toTool *pTool = i.value();
            QAction *toolAct = pTool->getAction();
            const bool pixmap = pTool->iconName() != NULL;

            // set the tools for the first run
            if (!cfgTools.contains(i.key()))
                cfgTools[i.key()] = QVariant((bool)true);
            // only enabled tools are set
            if (cfgTools[i.key()].toBool() == false)
                continue;
            if (!pTool->offered())
                continue;

            int priority = pTool->priority();
            if (priority / 100 != lastPriorityPix / 100 && pixmap)
            {
                toolbar->addSeparator();
                lastPriorityPix = priority;
            }

            if (pixmap)
                toolbar->addAction(toolAct);

        } // for tools
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Main::ToolsMap, QVariant(cfgTools));
    }
    TOCATCH;
    return toolbar;
}

namespace
{
    // Where each tool sits in the menus, after Toad's Database and Utilities
    // menus. A tool that is not listed goes to the end of the Database menu.
    // The group names are translated where the menus are made.
    struct ToolPlace
    {
        const char *tool;    // the name the tool registers with
        const char *group;   // "" for the top of the Database menu, "Utilities" for that menu
    };

    const ToolPlace Places[] =
    {
        { "Schema Browser", "" },
        { "SQL Editor", "" },
        { "PL/SQL Editor", "" },
        { "PL/SQL Debugger", "" },
        { "Security Manager", "&Administer" },
        { "Storage Manager", "&Administer" },
        { "Rollback Segments", "&Administer" },
        { "Backup Manager", "&Administer" },
        { "DB Extraction/Compare/Search", "&Compare" },
        { "Import Table Data", "&Import" },
        { "Invalid Objects", "&Diagnose" },
        { "Temporary Objects", "&Diagnose" },
        { "Sessions", "&Monitor" },
        { "Current Session", "&Monitor" },
        { "Server Tuning", "&Monitor" },
        { "SGA Trace", "&Monitor" },
        { "AWR", "&Monitor" },
        { "Statistics Manager", "&Optimize" },
        { "PL/SQL Profiler", "&Optimize" },
        { "ER Schema", "&Report" },
        { "Project Manager", "Utilities" },
        { "SQL Dictionary Editor", "Utilities" },
        { "PL/SQL Unit Tester", "Utilities" },
    };
}

void toToolsRegistry::toolsMenu(QMenu *database, QMenu *utilities) const
{
    if (!database || !utilities)
        return;

    try
    {
        QMap<QString, QVariant> cfgTools = toConfigurationNewSingle::Instance().option(ToConfiguration::Main::ToolsMap).toMap();

        // The tools that are switched on and have a menu entry, by name.
        QMap<QString, toTool*> shown;
        for (super::const_iterator i = super::begin(); i != super::end(); ++i)
        {
            // set the tools for the first run
            if (!cfgTools.contains(i.key()))
                cfgTools[i.key()] = QVariant((bool)true);
            // only enabled tools are set
            if (cfgTools[i.key()].toBool() && i.value()->menuItem() && i.value()->offered())
                shown.insert(i.value()->name(), i.value());
        }
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Main::ToolsMap, QVariant(cfgTools));

        QMenu *group = nullptr;
        const char *groupName = "";
        bool top = false;
        for (const ToolPlace &place : Places)
        {
            toTool *tool = shown.take(QString::fromLatin1(place.tool));
            if (!tool)
                continue;
            if (!qstrcmp(place.group, "Utilities"))
            {
                utilities->addAction(tool->getAction());
                continue;
            }
            if (!*place.group)
            {
                database->addAction(tool->getAction());
                top = true;
                continue;
            }
            if (!group || qstrcmp(place.group, groupName))
            {
                if (top)
                    database->addSeparator();
                top = false;
                group = database->addMenu(QCoreApplication::translate("toToolsRegistry", place.group));
                groupName = place.group;
            }
            group->addAction(tool->getAction());
        }

        // Tools this table does not know, in their own order.
        if (!shown.isEmpty())
            database->addSeparator();
        for (super::const_iterator i = super::begin(); i != super::end(); ++i)
            if (shown.value(i.value()->name()) == i.value())
                database->addAction(i.value()->getAction());
    }
    TOCATCH;
}

// The only instance, see core/tosingleton.h
template class toSingleton<toToolsRegistry>;
