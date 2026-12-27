// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "assistant/toassistanttools.h"
#include <functional>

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
    toAssistantContext::Grid readGrid(QWidget *tool, int maxRows, const QString &name = QString());

    /** The drop-downs, sets of tabs and lists of the tool in front that show,
     * each with an id, what may be chosen and what is. Lists give their
     * first maxRows rows. */
    /** With `window`, the parts of the window outside the tools come first
     * (toShellPart: the side column's pages, its tree, the switches). */
    QList<toAssistantContext::Control> controls(QWidget *tool, int maxRows, const QObject *window = nullptr, bool buttons = false);
    /** Choose in one of them as the user would. @param agrees for a window of
     * settings: asked before anything but its pages, its tabs and the dialog's
     * own buttons is set; false leaves the setting as it is
     * @return why not, or empty */
    QString setControl(QWidget *tool, const QString &id, const QString &value, const QObject *window = nullptr, bool buttons = false,
                       const std::function<bool(const toAssistantContext::Control &, const QString &)> &agrees = {});
    /** Write that grid to a file. @param format "csv" or "excel" @param notes what was
     * changed to fit a sheet @return why not, or empty */
    /** `partial` is told when the grid does not hold the whole result: the
     *  file then holds the rows read, and says how many. */
    QString exportGrid(QWidget *tool, const QString &format, const QString &file, QString *notes = nullptr, QString *partial = nullptr);
}
