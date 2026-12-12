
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

#include "core/tofilemenu.h"
#include "core/toicons.h"
#include "core/tosingletonimpl.h"
#include "core/toconnectionregistry.h"
#include "core/toconfiguration.h"
#include "core/tomainwindow.h"
#include "core/toglobalconfiguration.h"
#include "core/toglobalevent.h"
#include "core/toeditwidget.h"
#include "core/toeventquery.h"
#include "ts_log/ts_log_utils.h"


#include <QApplication>
#include <QtGui/QClipboard>
#include <QtCore/QMimeData>
#include <QtCore/QFileInfo>

toFileMenu::toFileMenu()
    : QMenu(tr("&File"), NULL)
{
    connect(this, &QMenu::aboutToShow, this, &toFileMenu::slotAboutToShow);
    // Save and Open on the toolbar, and their keys, follow the window the
    // keyboard is in (they were set only when this menu opened)
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) { if (now) focusMoved(now); });
    // Stop All Queries follows the statements that run: it was never lit
    // (and what it called was not written). Queued: a statement's start and
    // end are told from inside its own code.
    connect(&toEventQueryWatch::instance(), &toEventQueryWatch::changed, this, &toFileMenu::updateStop, Qt::QueuedConnection);
    connect(&toConnectionRegistrySing::Instance(), qOverload<int>(&toConnectionRegistry::activeConnectionChanged),
            this, &toFileMenu::updateStop, Qt::QueuedConnection);

    newConnAct = new QAction(toIcons::icon("connect"), tr("&New Connection..."), this);
    newConnAct->setShortcut(Qt::CTRL | Qt::Key_G);
    newConnAct->setToolTip(tr("Create a new connection"));

    closeConnAct = new QAction(toIcons::icon("disconnect"), tr("&Close Connection"), this);
    closeConnAct->setToolTip(tr("Disconnect"));

    localIndexAct = new QAction(tr("Local &Index..."), this);
    localIndexAct->setToolTip(tr("The local index of the connection's database: build, rebuild or delete it, choose its schemas"));

    importConnAct = new QAction(tr("I&mport Connections..."), this);
    importConnAct->setObjectName("fileImportConnections");
    importConnAct->setToolTip(tr("Add saved connections from a file written by Export Connections, or from another tool"));

    exportConnAct = new QAction(tr("E&xport Connections..."), this);
    exportConnAct->setObjectName("fileExportConnections");
    exportConnAct->setToolTip(tr("Write the saved connections to a file, with their passwords only under a primary password"));

    commitAct = new QAction(toIcons::icon("commit"), tr("&Commit Connection"), this);
    commitAct->setShortcut(Qt::CTRL | Qt::SHIFT | Qt::Key_C);
    commitAct->setIconText(tr("Commit"));
    commitAct->setToolTip(tr("Commit transaction"));
    commitAct->setDisabled(true);

    rollbackAct = new QAction(toIcons::icon("rollback"), tr("&Rollback Connection"), this);
    rollbackAct->setShortcut(Qt::CTRL | Qt::Key_Less);
    rollbackAct->setIconText(tr("Rollback"));
    rollbackAct->setToolTip(tr("Rollback transaction"));
    rollbackAct->setDisabled(true);

    currentAct = new QAction(tr("&Current Connection"), this);

    currentAct->setToolTip(tr("Go to the list of connections to choose the one that is current"));
    currentAct->setShortcut(Qt::CTRL | Qt::SHIFT | Qt::Key_U);

    stopAct = new QAction(toIcons::icon("stop"), tr("Stop All Queries"), this);

    stopAct->setToolTip(tr("Cancel every statement that is running on the current connection"));
    stopAct->setEnabled(false);
    stopAct->setShortcut(Qt::CTRL | Qt::Key_J);

    refreshAct = new QAction(toIcons::icon("refresh"), tr("Reread Object Cache"), this);

    refreshAct->setToolTip(tr("Read the names of the database\'s objects again, for completion and the browser"));

    openAct = new QAction(toIcons::icon("fileopen"), tr("&Open File..."), this);

    openAct->setToolTip(tr("Open a file in the editor that is in front"));
    openAct->setShortcut(QKeySequence::Open);

    saveAct = new QAction(toIcons::icon("filesave"), tr("&Save File..."), this);

    saveAct->setToolTip(tr("Save the text of the editor in front to its file"));
    saveAct->setShortcut(QKeySequence::Save);

    saveAsAct = new QAction(toIcons::icon("filesaveas"), tr("Save &As..."), this);

    saveAsAct->setToolTip(tr("Save the text of the editor in front under a new name (Ctrl+Shift+S)"));
    saveAsAct->setShortcut(Qt::CTRL | Qt::SHIFT | Qt::Key_S);

#ifdef TORA3_SESSION
    openSessionAct = new QAction(toIcons::icon("fileopen"), tr("Open Session..."), this);
    openSessionAct->setToolTip(tr("Open the tools and files of a saved session"));
    saveSessionAct = new QAction(toIcons::icon("filesave"), tr("Save Session..."), this);
    saveSessionAct->setToolTip(tr("Save which tools and files are open, to open them again later"));
    restoreSessionAct = new QAction(tr("Restore Last Session"), this);
    restoreSessionAct->setToolTip(tr("Open the tools and files that were open when TOra was closed last"));
    closeSessionAct = new QAction(tr("Close Session"), this);
    closeSessionAct->setToolTip(tr("Close every tool of the session"));
#endif

    quitAct = new QAction(tr("&Quit"), this);

    quitAct->setToolTip(tr("Close TOra"));

    addAction(newConnAct);
    addAction(closeConnAct);
    addAction(localIndexAct);
    addSeparator();

    addAction(importConnAct);
    addAction(exportConnAct);
    addSeparator();

    addAction(commitAct);
    addAction(rollbackAct);
    addAction(currentAct);
    addAction(stopAct);
    addAction(refreshAct);
    addSeparator();

    addAction(openAct);
    // add recentMenu after, setup later
    recentMenu = addMenu(tr("R&ecent Files"));

    addAction(saveAct);
    addAction(saveAsAct);
    addSeparator();

#ifdef TORA3_SESSION
    addAction(openSessionAct);
    addAction(saveSessionAct);
    addAction(restoreSessionAct);
    addAction(closeSessionAct);
    addSeparator();
#endif

    addAction(quitAct);

    updateRecent();

    connect(&toGlobalEventSingle::Instance(), &toGlobalEvent::s_addRecentFile, this, &toFileMenu::addRecentFile);
    connect(this,
            &QMenu::triggered,
            this,
            &toFileMenu::commandCallback);
}

toFileMenu::~toFileMenu()
{
    //should be never called due to: toSingletonNoDestroy
}

void toFileMenu::menuAboutToShow()
{
    bool hasconnection = !toConnectionRegistrySing::Instance().isEmpty();
    newConnAct->setEnabled(true);
    closeConnAct->setEnabled(hasconnection);
    localIndexAct->setEnabled(hasconnection);
    //
    // Commit and Rollback are lit by the main window while a tool of the
    // connection holds uncommitted work (toMain::setNeedCommit). Opening
    // this menu lit them whenever a connection was open, on the toolbar
    // too, until the next change.
    if (!hasconnection)
    {
        commitAct  ->setEnabled(false);
        rollbackAct->setEnabled(false);
    }
    currentAct ->setEnabled(hasconnection);
    updateStop();
    refreshAct ->setEnabled(hasconnection && toConfigurationNewSingle::Instance().option(ToConfiguration::Global::CacheDiskBool).toBool());
    //
    focusMoved(QApplication::focusWidget());
    updateRecent();
    //
#ifdef TORA3_SESSION
    openSessionAct->setDisabled(true);
    saveSessionAct->setDisabled(true);
    restoreSessionAct->setDisabled(true);
    closeSessionAct->setDisabled(true);
#endif
    //
    quitAct->setEnabled(true);
}

// What Save and Save As act on. With the keyboard in a result grid or
// another pane of a tool that has a text editor, that is the editor, as in
// Toad: Save saves the script, whatever part of the window was clicked last
// (it exported the grid; Export dataset is in the grid's own menu). A tool
// without an editor keeps saving the pane the keyboard is in.
toEditWidget *toFileMenu::saveTarget(QWidget *now)
{
    toEditWidget *edit = toEditWidget::findEdit(now);
    QWidget *at = dynamic_cast<QWidget *>(edit);
    if (!at || at->inherits("QsciScintilla"))
        return edit;
    QWidget *tool = at;
    while (tool && !tool->inherits("toToolWidget"))
        tool = tool->parentWidget();
    if (!tool)
        return edit;
    for (QWidget *child : tool->findChildren<QWidget *>())
        if (child->inherits("QsciScintilla") && child->isVisible())
            if (toEditWidget *editor = dynamic_cast<toEditWidget *>(child); editor && editor->flagSet().Save)
                return editor;
    return edit;
}

void toFileMenu::updateStop()
{
    bool runs = false;
    try
    {
        toConnectionRegistry &all = toConnectionRegistrySing::Instance();
        runs = !all.isEmpty() && !toEventQuery::running(all.currentConnection()).isEmpty();
    }
    catch (...)
    {
    }
    stopAct->setEnabled(runs);
}

void toFileMenu::focusMoved(QWidget *now)
{
    toEditWidget *open = toEditWidget::findEdit(now);
    toEditWidget *save = saveTarget(now);
    openAct->setEnabled(open && open->flagSet().Open);
    saveAct->setEnabled(save && save->flagSet().Save);
    saveAsAct->setEnabled(save && save->flagSet().Save);
}

void toFileMenu::commandCallback(QAction *action)
{
    QWidget *focus = qApp->focusWidget();

    toEditWidget::FlagSetStruct editFlags;
    toEditWidget *edit = saveTarget(focus);
    if (edit)
    {
        editFlags = edit->flagSet();
        if (action == saveAsAct && editFlags.Save)
                 edit->editSave(true);
        else if (action == saveAct && editFlags.Save)
                 edit->editSave(false);
    }
}

void toFileMenu::slotAboutToShow()
{
    menuAboutToShow();
}

void toFileMenu::updateRecent()
{
    QStringList files(toConfigurationNewSingle::Instance().option(ToConfiguration::Main::RecentFiles).toStringList());
    recentMenu->clear();

    int index = 1;
    QMutableListIterator<QString> i(files);
    i.toBack();
    QString f;
    while (i.hasPrevious())
    {
        f = i.previous();

        QFileInfo fi(f);
        if (!fi.exists())
        {
            i.remove();
            continue;
        }

        // store file name in tooltip. this is used later to
        // open the file, and is handy to know what file tora
        // is opening.
        QString caption = fi.fileName();
        if (index < 10)
            caption = "&" + QString::number(index++) + "  " + caption;

        QAction *r = new QAction(caption, this);
        r->setToolTip(f);
        recentMenu->addAction(r);
    }

    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Main::RecentFiles, QVariant(files));
}


void toFileMenu::addRecentFile(const QString &file)
{
    QStringList files(toConfigurationNewSingle::Instance().option(ToConfiguration::Main::RecentFiles).toStringList());
    int maxnum = toConfigurationNewSingle::Instance().option(ToConfiguration::Main::RecentMax).toInt();

    files.removeAll(file);
    if (files.count() >= maxnum)
        files.removeAt(0);
    files.append(file);
    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Main::RecentFiles, QVariant(files));
}

// The only instance, see core/tosingleton.h
template class toSingleton<toFileMenu, toSingletonNoDestroy>;
