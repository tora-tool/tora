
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

#include "tools/tobrowserviewwidget.h"
#include "result/toresulttabledata.h"
#include "core/utils.h"
#include "toresultcode.h"
#include "toresultcols.h"
#include "toresultdepend.h"
#include "toresultgrants.h"
#include "toresulttableview.h"

#include "result/toresultsql.h"

toRegisterInFactory<toBrowserViewWidget, toBrowserWidgetFactory> regToBrowserViewWidget(toCache::VIEW);

static toSQL SQLViewSQLPgSQL("toBrowser:ViewSQL",
                             "SELECT pg_get_viewdef(c.relname)\n"
                             "  FROM pg_class c LEFT OUTER JOIN pg_namespace n ON c.relnamespace=n.oid\n"
                             " WHERE (n.nspname = :f1 OR n.oid IS NULL)\n"
                             "   AND c.relkind = 'v' AND c.relname = :f2",
                             "Display SQL of a specified view",
                             "0701",
                             "QPSQL");
// The statement that makes the view, to run as it is: by the view's oid
// (by name pg_get_viewdef finds only a view on the search path)
static toSQL SQLViewSQLPgSQL84("toBrowser:ViewSQL",
                               "SELECT 'CREATE OR REPLACE VIEW ' || quote_ident(n.nspname) || '.' || quote_ident(c.relname)\n"
                               "       || ' AS' || chr(10) || pg_get_viewdef(c.oid, true)\n"
                               "  FROM pg_class c JOIN pg_namespace n ON c.relnamespace = n.oid\n"
                               " WHERE n.nspname = :f1\n"
                               "   AND c.relkind = 'v' AND c.relname = :f2",
                               "",
                               "0804",
                               "QPSQL");
// The statement that makes the view, to run as it is
static toSQL SQLViewSQLMySQL("toBrowser:ViewSQL",
                             "SELECT CONCAT('CREATE OR REPLACE VIEW `', REPLACE(table_schema, '`', '``'), '`.`',\n"
                             "              REPLACE(table_name, '`', '``'), '` AS\n', view_definition)\n"
                             "  FROM information_schema.views\n"
                             " WHERE table_schema = :f1 AND table_name = :f2",
                             "",
                             "0500",
                             "QMYSQL");
static toSQL SQLViewSQL("toBrowser:ViewSQL",
                        "SELECT Text SQL\n"
                        "  FROM SYS.ALL_Views\n"
                        " WHERE Owner = :f1<char[101]> AND View_Name = :f2<char[101]>",
                        "");
static toSQL SQLViewSQLSapDb("toBrowser:ViewSQL",
                             "SELECT definition \"SQL\"\n"
                             " FROM viewdefs \n"
                             " WHERE  viewname = :f2<char[101]> and owner = upper(:f1<char[101]>)\n",
                             "",
                             "",
                             "SapDB");
static toSQL SQLViewTrigger("toBrowser:ViewTrigger",
                            "SELECT Trigger_Name,Triggering_Event,Column_Name,Status,Description \n"
                            "  FROM SYS.ALL_TRIGGERS\n"
                            " WHERE Table_Owner = :f1<char[101]> AND Table_Name = :f2<char[101]>",
                            "Display list of instead-of triggers for a view");


toBrowserViewWidget::toBrowserViewWidget(QWidget * parent)
    : toBrowserBaseWidget(parent)
{
    setObjectName("toBrowserViewWidget");

    columnsWidget = new toResultCols(this);
    columnsWidget->setObjectName("columnsWidget");

    resultViewSql = new toResultSql(this);
    resultViewSql->setObjectName("resultViewSql");
    resultViewSql->view()->setObjectName("resultViewSqlText"); // the tab is known by this name
    resultViewSql->setSQL(SQLViewSQL);

    triggersView = new toResultTableView(this);
    triggersView->setObjectName("triggersView");
    triggersView->setSQL(SQLViewTrigger);
    triggersView->setReadAll(true);

    resultData = new toResultTableData(this);
    resultData->setObjectName("resultData");

    grantsView = new toResultGrants(this);
    grantsView->setObjectName("grantsView");

    resultDependencies = new toResultDepend(this, "resultDependencies");
//     resultDependencies->setObjectName("resultDependencies");

    extractView = new toResultCode(this);
    extractView->setObjectName("extractView");

    changeConnection();
}

void toBrowserViewWidget::changeConnection()
{
    toBrowserBaseWidget::changeConnection();
    // changeConnection() clears type field which should be set so
    // that extractor knows what type of object TOra is handling.
    setType("VIEW");

    toConnection & c = toConnection::currentConnection(this);

    addTab(columnsWidget, "&Columns");

    if (c.providerIs("Oracle") || c.providerIs("SapDB") || c.providerIs("QPSQL") || c.providerIs("QMYSQL"))
    {
        addTab(resultViewSql->view(), "SQL");
    }
    else
    {
        resultViewSql->view()->hide();
    }

    if (c.providerIs("Oracle"))
    {
        addTab(triggersView, "&Triggers");
    }

    addTab(resultData, "&Data");

    if (c.providerIs("Oracle"))
    {
        addTab(grantsView, "&Grants");
        addTab(resultDependencies, "De&pendencies");
        addTab(extractView, "DD&L");
    }
    else
    {
        grantsView->hide();
        resultDependencies->hide();
        extractView->hide();
        triggersView->hide();
    }
}
