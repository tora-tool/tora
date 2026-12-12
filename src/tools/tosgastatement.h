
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

#include "core/toqvalue.h"
#include "result/tomvc.h"
#include "views/tosqltextview.h"

#include <QTabWidget>

class QComboBox;
class QTabWidget;
class toResultItem;
class toResultPlanCursor;
class toResultPlanNew;
class toResultView;
class toResultTableView;
class toResultSql;
class toPlanTablesView;
class toBindVariablesView;

/** This widget displays information about a statement in the Oracle SGA. To get an
 * address use the @ref toSQLToAddress function.
 */
/** Which cursor of the shared pool a statement pane shows.
 *
 * SQL ID and child number are not a key of V$SQL (issue #41): a parent cursor
 * made obsolete stays beside the one that replaced it, with the same SQL ID
 * and with child numbers that start again. The address of the parent cursor
 * tells them apart, so the live lookups (text, plan, tables, information) add
 * it whenever the list the cursor was chosen in has one. The SQL ID stays the
 * name of the statement where the data outlives the cursor (AWR, SQL
 * monitoring) and for DBMS_XPLAN.DISPLAY_CURSOR, which takes nothing else.
 */
struct toSqlCursor
{
    QString SqlId;      // SQL_ID
    QString Child;      // CHILD_NUMBER
    QString Address;    // ADDRESS of the parent cursor as hexadecimal digits; empty: not known
    QString Instance;   // INST_ID on a cluster database; empty: the instance connected to

    toSqlCursor() {}
    toSqlCursor(const QString &sqlId, const QString &child, const QString &address = QString(), const QString &instance = QString())
        : SqlId(sqlId), Child(child), Address(address), Instance(instance) {}
};

class toSGAStatement : public QTabWidget
{
        Q_OBJECT
        /** The SQL run.
         */
        toResultSql *SQLText;

        /** Tab widget
         */
        QWidget *CurrentTab;
        /** Resources used by the statement.
         */
        toResultItem *Resources;
        /** History of exec plan changes
         */
        toResultTableView *PlanHistory;
        /** The cursor shown.
         */
        toSqlCursor Cursor;
        /** Execution plan of the statement.
         */
        toResultPlanCursor *Plan;
        toResultPlanNew    *PlanNew;

        toPlanTablesView    *SQLTables;

        toBindVariablesView *Binds;

    private slots:
        /** Change the displayed tab.
         */
        void changeTab(int);
    public:
        /** Create widget.
         * @param parent Parent widget.
         */
        toSGAStatement(QWidget *parent, const char* name = NULL);

        /** Display another statement.
         * @param address Address of the statement to display.
         */
        void changeAddress(toQueryParams const& sqlid);

        /** Display another statement, told apart from others of the same SQL ID
         * by the address of its cursor.
         */
        void changeAddress(const toSqlCursor &cursor);

        /** The cursor shown now. */
        const toSqlCursor &cursor() const { return Cursor; }

    public slots:
        /** Update the contents of this widget.
         */
        void refresh(void)
        {
            changeTab(QTabWidget::indexOf(CurrentTab));
        }
};
