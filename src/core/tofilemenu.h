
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

#pragma once

#include "core/tosingleton.h"

#include <QMenu>

class QAction;

/** This singleton represents File menu in the main window widget
 * as this must be accessed from various pieces it was moved into singleton
 *
 */
class toEditWidget;

class toFileMenu : public QMenu
{
    Q_OBJECT;
public:
    toFileMenu();
    virtual ~toFileMenu();

    void menuAboutToShow();
    /** Open, Save and Save As as the window the keyboard is in takes them. */
    void focusMoved(QWidget *now);
    /** Stop All Queries is lit while a statement of the current connection
     * runs in the background. */
    void updateStop();
    /** The window Save and Save As act on while the keyboard is in @p now: the
     * text editor of its tool when there is one, else the pane itself. */
    static toEditWidget *saveTarget(QWidget *now);

    QAction *newConnAct, *closeConnAct, *localIndexAct;
    QAction *importConnAct, *exportConnAct;
    QAction *commitAct, *rollbackAct, *currentAct, *stopAct, *refreshAct;
    QAction *openAct, *saveAct;
    QMenu   *recentMenu;
    QAction *saveAsAct;
#ifdef TORA3_SESSION
    QAction *openSessionAct, *saveSessionAct;
    QAction *restoreSessionAct , *closeSessionAct
#endif
    QAction *quitAct;

private slots:
    void commandCallback(QAction *action);

private:
    void updateRecent(void);

private slots:
    void slotAboutToShow();

    /** Add recent file */
    void addRecentFile(const QString &filename);
};

typedef toSingleton<toFileMenu, toSingletonNoDestroy> toFileMenuSingle;
