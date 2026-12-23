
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

#include "tools/tobrowsercodewidget.h"
#include "core/utils.h"
#include "toresultcode.h"
#include "toresultdepend.h"
#include "toresultgrants.h"

#include "result/toresultsql.h"

toRegisterInFactory<toBrowserCodeWidget, toBrowserWidgetFactory> regToBrowserCodeWidget1(toCache::FUNCTION);
toRegisterInFactory<toBrowserCodeWidget, toBrowserWidgetFactory> regToBrowserCodeWidget2(toCache::PROCEDURE);
toRegisterInFactory<toBrowserCodeWidget, toBrowserWidgetFactory> regToBrowserCodeWidget3(toCache::PACKAGE);
toRegisterInFactory<toBrowserCodeWidget, toBrowserWidgetFactory> regToBrowserCodeWidget4(toCache::PACKAGE_BODY);

// PostgreSQL does not distinguish between Head and Body for Stored SQL
// package code will be returnd for both Head and Body
static toSQL SQLSQLHeadPgSQL("toBrowser:CodeHead",
                             "SELECT p.prosrc\n"
                             "FROM pg_proc p LEFT OUTER JOIN pg_namespace n ON p.pronamespace=n.oid\n"
                             "WHERE (n.nspname = :f1 OR n.oid IS NULL)\n"
                             "  AND p.proname = :f2\n",
                             "Declaration of object",
                             "0701",
                             "QPSQL");
static toSQL SQLSQLHead("toBrowser:CodeHead",
                        "SELECT Text FROM SYS.ALL_SOURCE\n"
                        " WHERE Owner = :f1<char[101]> AND Name = :f2<char[101]>\n"
                        "   AND Type IN ('PACKAGE','TYPE')\n"
                        " ORDER BY Type, Line",
                        "");

// Use pg_get_functiondef to preserve each overload's parameters, defaults,
// language, attributes and quoting. For display and copying, put the semicolon
// directly after each definition. Compile is Oracle-only. Skip aggregates.
static toSQL SQLSQLBodyPgSQL11("toBrowser:CodeBody",
                               "SELECT string_agg ( rtrim ( pg_get_functiondef ( p.oid ), chr(13) || chr(10) ) || ';',\n"
                               "                    chr(10) || chr(10) ORDER BY p.oid )\n"
                               "  FROM pg_proc p\n"
                               "  JOIN pg_namespace n ON n.oid = p.pronamespace\n"
                               " WHERE n.nspname = :f1\n"
                               "   AND p.proname = :f2\n"
                               "   AND p.prokind IN ( 'f', 'p', 'w' )",
                               "Implementation of object",
                               "1100",
                               "QPSQL");
static toSQL SQLSQLBodyPgSQL("toBrowser:CodeBody",
                             "SELECT string_agg ( rtrim ( pg_get_functiondef ( p.oid ), chr(13) || chr(10) ) || ';',\n"
                             "                    chr(10) || chr(10) ORDER BY p.oid )\n"
                             "  FROM pg_proc p\n"
                             "  JOIN pg_namespace n ON n.oid = p.pronamespace\n"
                             " WHERE n.nspname = :f1\n"
                             "   AND p.proname = :f2\n"
                             "   AND NOT p.proisagg",
                             "Implementation of object",
                             "0900",
                             "QPSQL");
static toSQL SQLSQLBody("toBrowser:CodeBody",
                        "SELECT Text FROM SYS.ALL_SOURCE\n"
                        " WHERE Owner = :f1<char[101]> AND Name = :f2<char[101]>\n"
                        "   AND Type IN ('PROCEDURE','FUNCTION','PACKAGE BODY','TYPE BODY')\n"
                        " ORDER BY Type, Line",
                        "");

// Fetching from routine_definition table is not enough as it does not return information about
// routine arguments, return type etc.
/*static toSQL SQLSQLBodyMySQL("toBrowser:CodeBody",
                             "select routine_definition from information_schema.routines\n"
                             " where routine_schema = :f1<char[101]> and routine_name = :f2<char[101]>",
                             "",
                             "0500",
                             "QMYSQL");*/

// NOTE! MySQL query has an additional argument :f1 which should be set to 'FUNCTION' or 'PROCEDURE'!
static toSQL SQLSQLBodyMySQL("toBrowser:CodeBody",
                             "show create :f3<noquote> :f1<backquote>.:f2<backquote>;",
                             "",
                             "0500",
                             "QMYSQL");

static toSQL SQLSQLBodyTeradata("toBrowser:CodeBody",
                                "show :f3<noquote> :f1<noquote>.:f2<noquote>",
                                "",
                                "",
                                "Teradata");

toBrowserCodeWidget::toBrowserCodeWidget(QWidget * parent)
    : toBrowserBaseWidget(parent)
{
    setObjectName("toBrowserCodeWidget");

    declarationResultSQL = new toResultSql(this);
    declarationResultSQL->setObjectName("declarationResult");
    // the tabs are known by the names of their widgets: each its own
    declarationResultSQL->view()->setObjectName("declarationView");
    declarationResultSQL->setSQL(SQLSQLHead);

    bodyResultSQL = new toResultSql(this);
    bodyResultSQL->setObjectName("bodyResult");
    bodyResultSQL->view()->setObjectName("bodyView");
    bodyResultSQL->setSQL(SQLSQLBody);

    // MySQL's SHOW CREATE gives the name and modes first, the code in "Create Procedure"
    bodyResultSQL->view()->setSqlColumnHeading("Create");

    grantsView = new toResultGrants(this);
    grantsView->setObjectName("grantsView");

    dependsWidget = new toResultDepend(this, "dependsWidget");

    extractView = new toResultCode(true, this);
    extractView->setObjectName("extractView");

    changeConnection();
}

void toBrowserCodeWidget::changeConnection()
{
    toBrowserBaseWidget::changeConnection();

    toConnection & c = toConnection::currentConnection(this);
    if (c.providerIs("Oracle"))
    {
        addTab(declarationResultSQL->view(), "&Declaration");
    } else {
        declarationResultSQL->view()->hide();
    }

    bodyResultSQL->view()->setPostgreSqlHighlighting(c.providerIs("QPSQL"));
    addTab(bodyResultSQL->view(), "B&ody");

    if (c.providerIs("Oracle") || c.providerIs("SapDB"))
        addTab(grantsView, "&Grants");
    else
        grantsView->hide();

    if (c.providerIs("Oracle"))
    {
        addTab(dependsWidget, "De&pendencies");
        addTab(extractView, "DD&L");
    }
    else
    {
        dependsWidget->hide();
        extractView->hide();
    }
}
