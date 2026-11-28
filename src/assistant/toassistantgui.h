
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
 * as published by the Free Software Foundation;  only version 2 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.txt.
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

#include "assistant/toassistanttools.h"

class QAction;
class QMainWindow;
class QWidget;

/** TOra's own interface as the assistant sees it: every action of the menus,
 * the toolbars and the tool in front, by a name; and the grid of results
 * that is showing.
 *
 * An action is known by its objectName. Where the code that made it gave
 * it none, it is given one here, made from where it stands and what it
 * says ("file.new_connection", "tool.sql_editor.execute_current_statement"),
 * so that the same action has the same name in every run.
 */
namespace toAssistantGui
{
    struct Found
    {
        toAssistantContext::GuiAction described;
        QAction *action = nullptr;
    };

    /** A text as part of a name: lower case, words joined by "_" */
    QString slug(const QString &text);

    /** Every action of the window: of its menu bar with the menus under it,
     * of its toolbars, and of the tool in front if there is one. Each has
     * a unique objectName afterwards. */
    QList<Found> actions(QMainWindow *window, QWidget *tool);

    /** For the test of the names: the actions of the menus and toolbars
     * that have no name of their own in the code, and the names that
     * more than one action has. Run before any name is made up. */
    void check(QMainWindow *window, QStringList &unnamed, QStringList &duplicates, int &count);

    /** The grid of results that shows in a tool: the one that is visible
     * and largest. @param problem why there is none */
    toAssistantContext::Grid readGrid(QWidget *tool, int maxRows);

    /** Write that grid to a file. @param format "csv" or "excel" @return why not, or empty */
    QString exportGrid(QWidget *tool, const QString &format, const QString &file);
}
