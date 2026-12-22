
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

#include "views/toplantablesview.h"


static toSQL toStatementTables("toStatementTables:ListTables",
"select                                                                                          \n"
"        case when i.index_name is not null then i.owner||'.'||i.index_name else null end as idx \n"
"        , case when nvl(t.table_name, i.table_name) is not null                                 \n"
"               then nvl(t.owner, i.owner)||'.'||nvl(t.table_name, i.table_name)                 \n"
"               else null \n"
"          end as tbl     \n"
"        , t.num_rows TABLE_ROWS \n"
"        , i.num_rows INDEX_ROWS \n"
"        , case when t.table_name is not null then                                               \n"
"          'dbms_stats.gather_table_stats(''\"'||t.owner||'\"'',''\"'||t.table_name||'\"'');'    \n"
"          else null end as stat                                                                 \n"
"from v$sql_plan p        \n"
"left outer join dba_tables  t on (p.object_owner = t.owner and p.object_name = t.table_name)    \n"
"left outer join dba_indexes i on (p.object_owner = i.owner and p.object_name = i.index_name)    \n"
"where 1=1                 \n"
" and object# is not null  \n"
" and sql_id = :sql_id<char[20],in> \n"
" and child_number = :child<int,in> \n"
" and p.address = nvl(hextoraw(:addr<char[40],in>), p.address) \n"
,"List locks in a session"
,"1000"
,"Oracle"
);


toPlanTablesView::toPlanTablesView(QWidget *parent)
    : super(parent)
{
    setSQLName(QString::fromLatin1("toStatementTables:ListTables"));
}

