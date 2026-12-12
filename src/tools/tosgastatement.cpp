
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

#include "tools/tosgastatement.h"

#include "connection/tooracleconfiguration.h"
#include "widgets/toresultitem.h"
#include "widgets/toresultresources.h"
#include "core/tosql.h"
#include "core/toconfiguration.h"
#include "core/toglobalconfiguration.h"
#include "core/utils.h"
#include "widgets/toscintilla.h"
#include "tools/toresultplan.h"
#include "tools/toresulttableview.h"

#include "result/toresultplan.h"
#include "result/toresultsql.h"

#include "views/toplantablesview.h"
#include "views/tobindsview.h"
#include "tools/tooraclecluster.h"

static toSQL SQLParsingSchema(
    "toSGAStatement:ParsingSchema",
    "SELECT username\n"
    "  FROM v$sql a,\n"
    "       all_users b\n"
    " WHERE b.user_id = a.parsing_schema_id\n"
    "   AND a.sql_id = :f1<char[101]> AND a.child_number = :f2<char[101]>",
    "Get the schema that parsed a statement");

static toSQL SQLcheckVSQL(
    "toSGAStatement:checkVSQL",
    "SELECT count(*) FROM V$SQL_PLAN WHERE SQL_ID = '%1'",
    "Check whether plan for the statement with specified addres exists in V$SQL_PLAN",
    "0900");

// The text by SQL ID and, when it is known, by the address of the cursor: two
// parent cursors of one SQL ID (one of them obsolete) gave every piece twice
static toSQL SQLCursorText(
    "toSGAStatement:SQLText",
    "SELECT SQL_Text\n"
    "  FROM V$SQLText_With_Newlines /*g*/\n"
    " WHERE SQL_ID = :f1<char[100],in>\n"
    "   AND Address = NVL(HEXTORAW(:f2<char[40],in>), Address)\n"
    "--rac AND Inst_Id = :f3<char[10],in>\n"
    " ORDER BY Piece",
    "Get the text of a statement by its SQL ID and the address of its cursor");

static toSQL SQLBackendSql(
    "toSGAStatement:BackendSql",
    "SELECT pg_stat_get_backend_activity ( :backend<int> )",
    "Get the backend's SQL statement.",
    "",
    "QPSQL");

static toSQL SQLPlanHistory("toSGATrace:PlanHistory",
		"select ss.snap_id, ss.instance_number node, begin_interval_time, sql_id, plan_hash_value,     \n"
		" nvl(executions_delta,0) execs,                                                               \n"
		" round((elapsed_time_delta/decode(nvl(executions_delta,0),0,1,executions_delta))/1000000, 2) avg_etime, \n"
		" round((buffer_gets_delta/decode(nvl(buffer_gets_delta,0),0,1,executions_delta)), 2) avg_lio  \n"
		" from DBA_HIST_SQLSTAT S, DBA_HIST_SNAPSHOT SS                                                \n"
		" where sql_id = :sql_id<char[100],in>                                                         \n"
		" and ss.snap_id = S.snap_id                                                                   \n"
		" and ss.instance_number = S.instance_number                                                   \n"
		" and executions_delta > 0                                                                     \n"
		" order by 1, 2, 3                                                                             ",
		"Display sql plan history");

toSGAStatement::toSGAStatement(QWidget *parent, const char* name)
    : QTabWidget(parent)
{
    PlanHistory = nullptr;
    if (name)
        setObjectName(name);

    SQLText = new toResultSql(this);
    if (toConnection::currentConnection(this).providerIs("Oracle"))
        SQLText->setSQL(toOracleCluster::sql(toSQL::string(SQLCursorText, toConnection::currentConnection(this)), false));
    else
        SQLText->setSQLName("Global:SQLTextSQLID");
    addTab(SQLText->view(), tr("SQL"));

    if (toConnection::currentConnection(this).providerIs("Oracle"))
    {
    	Plan = new toResultPlanCursor(this);
        addTab(Plan, tr("Execution plan"));

        PlanNew = new toResultPlanNew(this, name);
        addTab(PlanNew, tr("Execution plan Text"));

        Resources = new toResultResources(this);
        addTab(Resources, tr("Information"));

        // The history is AWR data (DBA_HIST): only with a license for the Diagnostics Pack
        if (toConfigurationNewSingle::Instance().option(ToConfiguration::Global::DiagnosticsPackBool).toBool())
        {
            PlanHistory  = new toResultTableView(this);
            PlanHistory->setObjectName("columnView");
            //PlanHistory->setSQLName("toSGATrace:PlanHistory");
            PlanHistory->setSQL(SQLPlanHistory);
            PlanHistory->setReadAll(true);
            addTab(PlanHistory, tr("Plan History"));
            setTabToolTip(indexOf(PlanHistory), tr("From AWR: needs a license for the Oracle Diagnostics Pack"));
        }

        SQLTables = new toPlanTablesView(this);
        SQLTables->setObjectName("toSQLTablesView");
        addTab(SQLTables->view(), tr("Tables"));

        Binds = new toBindVariablesView(this);
        Binds->setObjectName("toBindVariablesView");
        addTab(Binds->view(), tr("Binds"));

    }
    else
        QTabWidget::tabBar()->hide();

    connect(this, &QTabWidget::currentChanged,
            this, &toSGAStatement::changeTab);
    CurrentTab = SQLText->view();
}

void toSGAStatement::changeTab(int index)
{
    if (Cursor.SqlId.isEmpty() || Cursor.SqlId == QString::fromLatin1("00:0"))
        return;

    CurrentTab = QTabWidget::widget(index);
    try
    {
        toConnection &conn = toConnection::currentConnection(this);
        if (!conn.providerIs("Oracle"))
        {
            if (CurrentTab == SQLText->view())
                SQLText->refreshWithParams(toQueryParams() << Cursor.SqlId);
            return;
        }
        // On a cluster the cursor is one of an instance: GV$ with that
        // instance, as the last value of each lookup (tooraclecluster.h)
        const bool cluster = !Cursor.Instance.isEmpty();
        const auto with = [&](toQueryParams params)
        {
            if (cluster)
                params << Cursor.Instance;
            return params;
        };
        // a statement kept elsewhere, with its view read as GV$; nothing is
        // shown when that cannot be done (never the instance connected to)
        const auto foreign = [&](const QString &name, const QString &view, const QString &condition)
        {
            const QString written = toSQL::string(name, conn);
            return cluster ? toOracleCluster::withInstance(written, view, condition) : written;
        };

        // Every live lookup takes the address after its other values; an
        // empty one means "any cursor of that SQL ID", as before
        if (CurrentTab == SQLText->view())
        {
            SQLText->setSQL(toOracleCluster::sql(toSQL::string(SQLCursorText, conn), cluster));
            SQLText->refreshWithParams(with(toQueryParams() << Cursor.SqlId << Cursor.Address));
        }
        else if (CurrentTab == Plan)
            Plan->queryCursorPlan(toQueryParams() << Cursor.SqlId << Cursor.Child << Cursor.Address << Cursor.Instance);
        else if (CurrentTab == PlanNew)
        {
            // DBMS_XPLAN.DISPLAY_CURSOR takes the SQL ID and the child number
            // only, and reads the instance connected to. A cursor of another
            // instance: DBMS_XPLAN.DISPLAY over GV$SQL_PLAN_STATISTICS_ALL.
            const QString filter = cluster && Cursor.Instance != toOracleCluster::own(conn)
                                   ? toOracleCluster::planFilter(Cursor.Instance, Cursor.SqlId, Cursor.Child) : QString();
            if (!filter.isEmpty())
            {
                PlanNew->setStatement(QString::fromLatin1(
                    "SELECT * FROM /* gv$sql_plan_statistics_all /*g*/ TABLE(DBMS_XPLAN.DISPLAY(table_name => 'gv$sql_plan_statistics_all', statement_id => NULL,"
                    " filter_preds => :filter<char[200],in>, format => :format<char[20],in>))"));
                PlanNew->refreshWithParams(toQueryParams() << filter);
            }
            else if (!cluster || Cursor.Instance == toOracleCluster::own(conn))
            {
                PlanNew->setStatement(QString());
                PlanNew->refreshWithParams(toQueryParams() << Cursor.SqlId << Cursor.Child);
            }
        }
        else if (CurrentTab == Resources)
        {
            const QString sql = foreign("toResultResources:Information", "v$sqlarea", "   AND a.Inst_Id = :inst<char[10],in>");
            if (!sql.isEmpty())
            {
                Resources->setSQL(sql);
                Resources->refreshWithParams(with(toQueryParams() << Cursor.SqlId << Cursor.Address));
            }
        }
        else if (PlanHistory && CurrentTab == PlanHistory)
            // AWR: the SQL ID is what outlives the cursor (the list names the instance of each row)
            PlanHistory->refreshWithParams(toQueryParams() << Cursor.SqlId);
        else if (CurrentTab == SQLTables->view())
        {
            const QString sql = foreign("toStatementTables:ListTables", "v$sql_plan", " and p.inst_id = :inst<char[10],in>");
            if (!sql.isEmpty())
            {
                SQLTables->PlanTables::MVC::setSQL(sql);
                SQLTables->refreshWithParams(with(toQueryParams() << Cursor.SqlId << Cursor.Child << Cursor.Address));
            }
        }
        else if (CurrentTab == Binds->view())
        {
            const QString sql = foreign("toBindVariablesView:ListMonitoredSQLs", "v$sql_monitor", " and inst_id = :inst<char[10],in>");
            if (!sql.isEmpty())
            {
                Binds->BindVariables::MVC::setSQL(sql);
                Binds->refreshWithParams(with(toQueryParams() << Cursor.SqlId));
            }
        }
    }
    TOCATCH;
}

void toSGAStatement::changeAddress(toQueryParams const& sqlid)
{
    Q_ASSERT_X( sqlid.size() == 2, qPrintable(__QHERE__), "Expecting sql_id + child_id");
    changeAddress(toSqlCursor(sqlid[0], sqlid[1]));
}

void toSGAStatement::changeAddress(const toSqlCursor &cursor)
{
    Cursor = cursor;
    changeTab(QTabWidget::indexOf(CurrentTab));
}
