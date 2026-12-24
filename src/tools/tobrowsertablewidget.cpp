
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

#include <QtCore/QCoreApplication>
#include <QtCore/QTimer>
#include <QtWidgets/QApplication>
#include "core/toeventquery.h"
#include "tools/tobrowsertablewidget.h"
#include "core/topgddl.h"
#include "tools/toresulttableindexes.h"
#include "tools/tostorage.h"
#include "widgets/toresultitem.h"
#include "core/utils.h"
//#include "core/toextract.h"
#include "core/toconnection.h"
#include "core/toconnectionsub.h"
#include "core/toconnectiontraits.h"
#include "core/toconnectionsubloan.h"

#include "result/toresulttabledata.h"
#include "result/toresultsql.h"

#include "dotgraphview.h"
#include "dotgraph.h"
#include "tobrowserbasewidget.h"
#include "toresultcode.h"
#include "toresultcols.h"
#include "toresultdrawing.h"
#include "toresultextent.h"
#include "toresultgrants.h"
#include "toresulttableview.h"


toRegisterInFactory<toBrowserTableWidget, toBrowserWidgetFactory> regToBrowserTableWidget(toCache::TABLE);

// MySQL writes the DDL of a table itself
static toSQL SQLTableCreateMySQL("toBrowserTableWidget:CreateTable",
                                 "SHOW CREATE TABLE :f1<backquote>.:f2<backquote>",
                                 "DDL of a table as the server writes it",
                                 "0500",
                                 "QMYSQL");

static toSQL SQLTableCreatePg("toBrowserTableWidget:CreateTable",
    TO_PG_TABLE_DDL(":f1<char[101]>", ":f2<char[101]>"),
    "",
    "1000",
    "QPSQL");

static toSQL SQLTableIndex("toBrowserTableWidget:TableIndex",
                           "SELECT IND.index_name AS \"Index Name\",\n"
                           "       ind.column_name AS \"Column Name\",\n"
                           "       al.uniqueness AS \"Unique\",\n"
                           "       AL.index_type AS \"Type\",\n"
                           "       EX.column_expression AS \"Column Expression\",\n"
                           "       AL.status\n"
                           "  FROM SYS.ALL_IND_COLUMNS IND,\n"
                           "       SYS.ALL_IND_EXPRESSIONS EX,\n"
                           "       sys.All_Indexes AL\n"
                           " WHERE IND.INDEX_OWNER = :own<char[101]>\n"
                           "   AND IND.TABLE_NAME = :nam<char[101]>\n"
                           "   AND EX.index_owner ( + ) = IND.index_owner\n"
                           "   AND EX.index_name ( + ) = IND.index_name\n"
                           "   AND IND.index_name = AL.index_name ( + )\n"
                           "   AND IND.index_owner = AL.owner ( + )\n"
                           "ORDER BY ind.index_name, ind.column_position",
                           "List the indexes on a table",
                           "");
static toSQL SQLTableIndexSapDB("toBrowserTableWidget:TableIndex",
                                "SELECT owner,\n"
                                "       indexname \"Index_Name\",\n"
                                "       'NORMAL',\n"
                                "       type\n"
                                " FROM indexes \n"
                                " WHERE owner = :f1<char[101]> and tablename = :f2<char[101]> \n"
                                " ORDER by indexname",
                                "",
                                "",
                                "SapDB");

// One row an index: what it is, and its definition as PostgreSQL writes it
static toSQL SQLTableIndexPG("toBrowserTableWidget:TableIndex",
                             "SELECT ic.relname AS \"Index Name\",\n"
                             "       CASE WHEN i.indisprimary THEN 'PRIMARY KEY'\n"
                             "            WHEN i.indisunique THEN 'UNIQUE' END AS \"Unique\",\n"
                             "       am.amname AS \"Type\",\n"
                             "       pg_get_indexdef(i.indexrelid) AS \"Definition\",\n"
                             "       pg_size_pretty(pg_relation_size(i.indexrelid)) AS \"Size\",\n"
                             "       CASE WHEN NOT i.indisvalid THEN 'INVALID' END AS \"Status\"\n"
                             "  FROM pg_index i\n"
                             "  JOIN pg_class c ON c.oid = i.indrelid\n"
                             "  JOIN pg_namespace n ON n.oid = c.relnamespace\n"
                             "  JOIN pg_class ic ON ic.oid = i.indexrelid\n"
                             "  JOIN pg_am am ON am.oid = ic.relam\n"
                             " WHERE n.nspname = :f1<char[101]>\n"
                             "   AND c.relname = :f2<char[101]>\n"
                             " ORDER BY i.indisprimary DESC, ic.relname",
                             "",
                             "1000",
                             "QPSQL");

static toSQL SQLTableIndexMySQL3("toBrowserTableWidget:TableIndex",
                                 "SHOW INDEX FROM :f1<backquote>.:tab<backquote>",
                                 "",
                                 "0300",
                                 "QMYSQL");
static toSQL SQLTableIndexMySQL("toBrowserTableWidget:TableIndex",
                                "SELECT * FROM INFORMATION_SCHEMA.STATISTICS\n"
                                "    WHERE table_schema = :f1<char[101]>\n"
                                "        AND table_name = :f2<char[101]>\n",
                                "",
                                "0500",
                                "QMYSQL");

static toSQL SQLTableConstraint(
    "toBrowser:TableConstraint",
//     "SELECT sub.constraint_name AS \"Constraint Name\",\n"
//     "       srch.search_condition AS \"Search Condition\",\n"
//     "       sub.condition AS \"Condition\",\n"
//     "       sub.status AS \"Status\",\n"
//     "       sub.constraint_type AS \"Type\",\n"
//     "       sub.delete_rule AS \"Delete Rule\",\n"
//     "       sub.GENERATED AS \"Generated\"\n"
//     "  FROM ( SELECT c.Constraint_Name,\n"
//     "                DECODE ( constraint_type,\n"
//     "                         'R',\n"
//     "                         'foreign key (' || a.column_name || ') references ' "
//     "|| a2.owner || '.' || a2.table_name || '(' || a2.column_name || ')',\n"
//     "                         'P',\n"
//     "                         'primary key (' || a.column_name || ')',\n"
//     "                         'U',\n"
//     "                         'unique (' || a.column_name || ')',\n"
//     "                         NULL ) AS condition,\n"
//     "                c.Status,\n"
//     "                c.Constraint_Type,\n"
//     "                c.Delete_Rule,\n"
//     "                c.GENERATED\n"
//     "           FROM sys.All_Constraints c,\n"
//     "                sys.all_cons_columns a,\n"
//     "                sys.all_cons_columns a2\n"
//     "          WHERE c.constraint_name = a.constraint_name\n"
//     "            AND c.Owner = :f1<char[101]>\n"
//     "            AND c.Table_Name = :f2<char[101]>\n"
//     "            AND c.r_constraint_name = a2.constraint_name ( + ) ) sub,\n"
//     "       sys.all_constraints srch\n"
//     " WHERE sub.constraint_name = srch.constraint_name",
    "SELECT main.constraint_name AS \"Constraint Name\",\n"
    "   main.column_name AS \"Column Name\",\n"
    "   main.search_condition AS \"Search Condition\",\n"
    "   main.status AS \"Status\",\n"
    "   main.constraint_type AS \"Type\",\n"
    "   main.delete_rule AS \"Delete Rule\",\n"
    "   main.generated AS \"Generated\",\n"
    "   DECODE ( main.constraint_type,\n"
    "            'R',\n"
    "            'FK (' || main.column_name || ') ref. ' || refs.owner || '.'\n"
    "                   || refs.table_name || '(' || refs.column_name || ')',\n"
    "            'P',\n"
    "            'PK (' || main.column_name || ')',\n"
    "            'U',\n"
    "            'unique (' || main.column_name || ')',\n"
    "            NULL ) AS \"Condition\"\n"
    "   FROM\n"
    "       (\n"
    "       SELECT\n"
    "           c.constraint_name,\n"
    "           a.column_name,\n"
    "           c.constraint_type,\n"
    "           c.r_constraint_name,\n"
    "           c.search_condition,\n"
    "           c.status,\n"
    "           c.delete_rule,\n"
    "           c.generated,\n"
    "           c.owner,\n"
    "           c.r_owner,\n"
    "           a.position\n"
    "       FROM\n"
    "           sys.All_Constraints c,\n"
    "           sys.all_cons_columns a\n"
    "       WHERE\n"
    "               c.constraint_name = a.constraint_name\n"
    "           AND c.Owner = :f1<char[101]>\n"
    "           AND c.Owner = a.Owner\n"
    "           AND c.Table_Name = :f2<char[101]>\n"
    "       ORDER BY\n"
    "           c.constraint_name, a.constraint_name, a.position\n"
    "       ) main,\n"
    "       sys.all_cons_columns refs\n"
    "   WHERE\n"
    "           main.r_constraint_name = refs.constraint_name (+)\n"
    "       AND main.r_owner = refs.owner (+)\n"
    "       AND main.position = refs.position (+)\n",
    "List the constraints on a table",
    "");

static toSQL SQLTableConstraintPG(
    "toBrowser:TableConstraint",
    "SELECT conname as \"Constraint Name\",\n"
    "       pg_catalog.pg_get_constraintdef ( r.OID,\n"
    "                                         TRUE ) AS \"Description\"\n"
    "  FROM pg_catalog.pg_constraint r,\n"
    "       pg_catalog.pg_class c,\n"
    "       pg_catalog.pg_namespace n\n"
    " WHERE n.nspname = :f1\n"
    "   AND c.relname = :f2\n"
    "   AND c.relnamespace = n.OID\n"
    "   AND c.OID = r.conrelid\n"
    " ORDER BY 1",
    "",
    "",
    "QPSQL");

static toSQL SQLTableReferences(
    "toBrowser:TableReferences",
    "SELECT a.Owner AS \"Owner\",\n"
    "       a.Table_Name AS \"Object\",\n"
    "       a.Constraint_Name AS \"Constraint\",\n"
    "       'foreign key (' || LISTAGG(c.column_name, ', ') WITHIN GROUP (ORDER BY c.position) || ') references ' || r.owner || "
    "'.' || r.table_name || '(' || LISTAGG(r.column_name, ', ') WITHIN GROUP (ORDER BY c.position) || ')' AS \"Condition\",\n"
    "       a.Status AS \"Status\",\n"
    "       a.Delete_Rule AS \"Delete Rule\"\n"
    "  FROM sys.all_constraints a,\n"
    "       sys.all_cons_columns r,\n"
    "       sys.all_cons_columns c\n"
    " WHERE a.constraint_type = 'R'\n"
    "   AND (a.r_owner, a.r_constraint_name) IN ( SELECT b.owner, b.constraint_name\n"
    "                                              FROM sys.all_constraints b\n"
    "                                             WHERE b.OWNER = :owner<char[101]>\n"
    "                                               AND b.TABLE_NAME = :tab<char[101]> )\n"
    "   AND a.r_owner = r.owner\n"
    "   AND a.r_constraint_name = r.constraint_name\n"
    "   AND a.owner = c.owner\n"
    "   AND a.constraint_name = c.constraint_name\n"
    "   AND c.position = r.position\n"
    " GROUP BY a.owner, a.table_name, a.constraint_name, r.owner, r.table_name, a.status, a.delete_rule\n"
    " UNION SELECT owner,\n"
    "       name,\n"
    "       NULL,\n"
    "       TYPE || ' ' || dependency_type,\n"
    "       'DEPENDENCY',\n"
    "       NULL\n"
    "  FROM sys.all_dependencies\n"
    " WHERE referenced_owner = :owner<char[101]>\n"
    "   AND referenced_name = :tab<char[101]>",
    "List the references on a table",
    "");

static toSQL SQLTableTriggerSapDB("toBrowser:TableTrigger",
                                  "SELECT TriggerName,'UPDATE' \"Event\",''\"Column\",'ENABLED' \"Status\",''\"Description\"\n"
                                  " FROM triggers \n"
                                  " WHERE owner = upper(:f1<char[101]>) and tablename = :f2<char[101]>\n"
                                  "  and update='YES'\n"
                                  "UNION\n"
                                  "SELECT TriggerName,'INSERT','','ENABLED',''\n"
                                  " FROM triggers \n"
                                  " WHERE owner = upper(:f1<char[101]>) and  tablename = :f2<char[101]>\n"
                                  "  and insert='YES'\n"
                                  "UNION\n"
                                  "SELECT TriggerName,'DELETE','','ENABLED',''\n"
                                  " FROM triggers \n"
                                  " WHERE owner = upper(:f1<char[101]>) and  tablename = :f2<char[101]>\n"
                                  "  and delete='YES'\n"
                                  " ORDER by 1 ",
                                  "Display the triggers operating on a table",
                                  "",
                                  "SapDB");
static toSQL SQLTableTrigger("toBrowser:TableTrigger",
                             "SELECT Trigger_Name,Triggering_Event,Status,Description \n"
                             "  FROM SYS.ALL_TRIGGERS\n"
                             " WHERE Table_Owner = :f1<char[101]> AND Table_Name = :f2<char[101]>",
                             "",
                             "0801");
static toSQL SQLTableTriggerPG("toBrowser:TableTrigger",
                               " SELECT t.tgname AS \"Trigger Name\",\n"
                               "        pg_catalog.pg_get_triggerdef ( t.OID ) AS \"Condition\"\n"
                               "   FROM pg_catalog.pg_trigger t,\n"
                               "        pg_class c,\n"
                               "        pg_tables tab\n"
                               "  WHERE lower ( tab.schemaname ) = lower ( :f1<char[101]> )\n"
                               "    AND c.relname = tab.tablename\n"
                               "    AND lower ( c.relname ) = lower ( :f2<char[101]> )\n"
                               "    AND c.OID = t.tgrelid\n"
                               "    AND ( NOT tgisconstraint OR NOT EXISTS ( SELECT 1\n"
                               "                                               FROM pg_catalog.pg_depend d\n"
                               "                                               JOIN pg_catalog.pg_constraint c\n"
                               "                                                 ON ( d.refclassid = c.tableoid AND d.refobjid = c.OID )\n"
                               "                                              WHERE d.classid = t.tableoid\n"
                               "                                                AND d.objid = t.OID\n"
                               "                                                AND d.deptype = 'i'\n"
                               "                                                AND c.contype = 'f' ) )\n"
                               "  ORDER BY 1\n",
                               "",
                               "",
                               "QPSQL");
// pg_trigger.tgisconstraint went with PostgreSQL 9.0: the statement above
// failed on every server since, and the pane stayed empty
static toSQL SQLTableTriggerPG9("toBrowser:TableTrigger",
                                " SELECT t.tgname AS \"Trigger Name\",\n"
                                "        pg_catalog.pg_get_triggerdef ( t.oid ) AS \"Condition\"\n"
                                "   FROM pg_catalog.pg_trigger t\n"
                                "   JOIN pg_catalog.pg_class c ON c.oid = t.tgrelid\n"
                                "   JOIN pg_catalog.pg_namespace n ON n.oid = c.relnamespace\n"
                                "  WHERE n.nspname = :f1<char[101]>\n"
                                "    AND c.relname = :f2<char[101]>\n"
                                "    AND NOT t.tgisinternal\n"
                                "  ORDER BY 1\n",
                                "",
                                "0900",
                                "QPSQL");
static toSQL SQLTableTriggerMysql("toBrowser:TableTrigger",
                                  "SELECT * FROM INFORMATION_SCHEMA.TRIGGERS\n"
                                  "   WHERE event_object_schema = :f1<char[101]>\n"
                                  "       AND event_object_table = :f2<char[101]>\n"
                                  "   ORDER BY trigger_name\n",
                                  "",
                                  "0500",
                                  "QMYSQL");
static toSQL SQLTableInfoMysql("toBrowser:TableInformation",
                               "show table status from :own<backquote> like :tab",
                               "Display information about a table",
                               "0300",
                               "QMYSQL");
static toSQL SQLTableInfo("toBrowser:TableInformation",
                          "SELECT *\n"
                          "  FROM SYS.ALL_TABLES\n"
                          " WHERE OWNER = :f1<char[101]> AND Table_Name = :f2<char[101]>",
                          "");
static toSQL SQLTableInfoPgSQL("toBrowser:TableInformation",
                               "SELECT c.*\n"
                               "  FROM pg_class c LEFT OUTER JOIN pg_namespace n ON c.relnamespace=n.oid\n"
                               " WHERE (n.nspname = :f1 OR n.oid IS NULL)\n"
                               "   AND c.relkind = 'r'\n"
                               "   AND c.relname = :f2",
                               "",
                               "0701",
                               "QPSQL");
// What a person asks of a table, under names of its own, in place of the
// row of pg_class as it is; a partitioned table is a table too
static toSQL SQLTableInfoPgSQL95("toBrowser:TableInformation",
                                 "SELECT pg_get_userbyid(c.relowner) AS \"Owner\",\n"
                                 "       CASE c.relkind WHEN 'p' THEN 'partitioned table' ELSE 'table' END AS \"Kind\",\n"
                                 "       CASE c.relpersistence WHEN 'u' THEN 'unlogged' WHEN 't' THEN 'temporary' ELSE 'permanent' END AS \"Persistence\",\n"
                                 "       coalesce(t.spcname, 'default of the database') AS \"Tablespace\",\n"
                                 "       CASE WHEN c.reltuples < 0 THEN NULL ELSE cast(c.reltuples AS bigint) END AS \"Rows (estimate)\",\n"
                                 "       pg_size_pretty(pg_table_size(c.oid)) AS \"Table size\",\n"
                                 "       pg_size_pretty(pg_indexes_size(c.oid)) AS \"Index size\",\n"
                                 "       pg_size_pretty(pg_total_relation_size(c.oid)) AS \"Total size\",\n"
                                 "       (SELECT count(*) FROM pg_index i WHERE i.indrelid = c.oid) AS \"Indexes\",\n"
                                 "       CASE WHEN c.relhastriggers THEN 'yes' ELSE 'no' END AS \"Triggers\",\n"
                                 "       CASE WHEN c.relrowsecurity THEN 'yes' ELSE 'no' END AS \"Row security\",\n"
                                 "       s.last_analyze AS \"Last analyze\",\n"
                                 "       s.last_autoanalyze AS \"Last autoanalyze\",\n"
                                 "       s.last_vacuum AS \"Last vacuum\",\n"
                                 "       s.last_autovacuum AS \"Last autovacuum\",\n"
                                 "       obj_description(c.oid, 'pg_class') AS \"Comment\"\n"
                                 "  FROM pg_class c JOIN pg_namespace n ON c.relnamespace = n.oid\n"
                                 "       LEFT JOIN pg_tablespace t ON t.oid = c.reltablespace\n"
                                 "       LEFT JOIN pg_stat_all_tables s ON s.relid = c.oid\n"
                                 " WHERE n.nspname = :f1\n"
                                 "   AND c.relkind IN ('r', 'p')\n"
                                 "   AND c.relname = :f2",
                                 "",
                                 "0905",
                                 "QPSQL");
static toSQL SQLTableInfoSapDB("toBrowser:TableInformation",
                               "SELECT TABLENAME,PRIVILEGES,CREATEDATE,CREATETIME,UPDSTATDATE,UPDSTATTIME,ALTERDATE,ALTERTIME,TABLEID \n"
                               " FROM tables \n"
                               " WHERE tabletype = 'TABLE' and owner = upper(:f1<char[101]>) and tablename = :f2<char[101]>",
                               "",
                               "",
                               "SapDB");

static toSQL SQLTableStatist__("toBrowser:TableStatstics",
                               "select rowcnt, avgrln ,samplesize, analyzetime, to_char(savtime) as savtime \n"
                               "from ( \n"
                               "SELECT rowcnt, avgrln ,samplesize, analyzetime, to_char(savtime) as savtime, owner, object_name as table_name \n"
                               "FROM sys.WRI$_OPTSTAT_TAB_HISTORY, dba_objects ob \n"
                               "WHERE object_type in ('TABLE') \n"
                               "and object_id=obj# \n"
                               "UNION all             \n"
                               "select NUM_ROWS, AVG_ROW_LEN ,SAMPLE_SIZE, LAST_ANALYZED, 'CURRENT' as savtime, owner, table_name from all_all_tables \n"
                               ") \n"
                               "WHERE 1=1 \n"
                               "and owner=:f1<char[101]> \n"
                               "and table_name=:f2<char[101]> \n"
                               "order by savtime asc \n",
                               "Table Statistics",
                               "1001");

// For a login that may not read the history of statistics
static toSQL SQLTableStatisticNow("toBrowser:TableStatsticsNow",
                                  "select NUM_ROWS as rowcnt, AVG_ROW_LEN as avgrln, SAMPLE_SIZE as samplesize, \n"
                                  "       LAST_ANALYZED as analyzetime, 'CURRENT' as savtime \n"
                                  "from all_all_tables \n"
                                  "where owner=:f1<char[101]> \n"
                                  "and table_name=:f2<char[101]> \n",
                                  "Table statistics as they are now, without their history",
                                  "1001");

static toSQL SQLTableStatistic("toBrowser:TableStatstics",
                               "SELECT description \"Description\", value(char_value,numeric_value) \"Value\" \n"
                               " FROM tablestatistics \n"
                               " WHERE owner = upper(:f1<char[101]>) and tablename = :f2<char[101]>",
                               "",
                               "",
                               "SapDB");
// For a login that may not read the sizes of segments
static toSQL SQLTablePartition("toBrowser:TablePartitionsPlain",
                               "select    p.partition_name \"Partition\"\n"
                               " , p.composite \"Composite\"\n"
                               " , p.num_rows \"Partition rows\"\n"
                               " , p.high_value \"High value\"\n"
                               " , p.subpartition_count \"Subpartitions\"\n"
                               " , p.partition_position \"Position\"\n"
                               " , s.subpartition_name \"Subpartition\"\n"
                               " , s.num_rows \"Subpartition rows\"\n"
                               " , s.subpartition_position \"Subpartition position\"\n"
                               "  from all_tab_partitions p,\n"
                               "       all_tab_subpartitions s\n"
                               " where p.table_owner = s.table_owner(+)\n"
                               "   and p.table_name = s.table_name(+)\n"
                               "   and p.partition_name = s.partition_name(+)\n"
                               "   and p.table_owner like upper(:table_owner<char[101]>)\n"
                               "   and p.table_name like upper(:table_name<char[101]>)\n"
                               " order by p.partition_name\n"
                               " , s.subpartition_name\n",
                               "Table partitions",
                               "0801");

// With the size of each partition, which is read from DBA_SEGMENTS
static toSQL SQLTablePartitionDBA("toBrowser:TablePartitions",
                                  "select    p.partition_name \"Partition\"\n"
                                  " , p.composite \"Composite\"\n"
                                  " , p.num_rows \"Partition rows\"\n"
                                  " , round(seg.bytes/1024/1024) \"MB\"\n"
                                  " , p.high_value \"High value\"\n"
                                  " , p.subpartition_count \"Subpartitions\"\n"
                                  " , p.partition_position \"Position\"\n"
                                  " , s.subpartition_name \"Subpartition\"\n"
                                  " , s.num_rows \"Subpartition rows\"\n"
                                  " , s.subpartition_position \"Subpartition position\"\n"
                                  "  from all_tab_partitions p,\n"
                                  "       all_tab_subpartitions s,\n"
                                  "       dba_segments seg\n"
                                  " where p.table_owner = s.table_owner(+)\n"
                                  "   and p.table_name = s.table_name(+)\n"
                                  "   and p.partition_name = s.partition_name(+)\n"
                                  "   and p.table_owner like upper(:table_owner<char[101]>)\n"
                                  "   and p.table_name like upper(:table_name<char[101]>)\n"
                                  "   and ( \n"
                                  "         (p.partition_name = seg.partition_name and seg.segment_type='TABLE PARTITION') \n"
                                  "         or \n"
                                  "         (s.subpartition_name = seg.partition_name and seg.segment_type='TABLE SUBPARTITION') \n"
                                  "       ) \n"
                                  "   and p.table_name = seg.segment_name \n"
                                  " order by p.partition_name\n"
                                  " , s.subpartition_name\n",
                                  "",
                                  "0801");


namespace
{
    /** A page whose statement reads what few logins may read, and what it
     * shows such a login in its place */
    struct Otherwise
    {
        const char *view;       // the page's grid, by its name
        const char *reads;      // what marks the statement
        const char *name;       // the statement's name
        const toSQL *plain;     // read in its place
        const char *said;
    };

    // Such a login gets what it may read, and one line saying what is left
    // out, not the statement and its error in a window each time.
    void watchRights()
    {
        static bool watching = false;
        if (watching)
            return;
        watching = true;
        toEventQuery::setErrorFilter([](toEventQuery &query, const QString &message)
        {
            static const Otherwise pages[] =
            {
                { "statisticsView", "WRI$_OPTSTAT_TAB_HISTORY", "toBrowser:TableStatstics", &SQLTableStatisticNow,
                  QT_TRANSLATE_NOOP("toBrowserTableWidget", "This login may not read the history of statistics (tables of SYS): the statistics as they are now are shown") },
                { "partitionsView", "dba_segments seg", "toBrowser:TablePartitions", &SQLTablePartition,
                  QT_TRANSLATE_NOOP("toBrowserTableWidget", "This login may not read DBA_SEGMENTS: the partitions are shown without their sizes") },
            };
            if (!(message.contains(QLatin1String("ORA-00942")) || message.contains(QLatin1String("ORA-01031"))))
                return false;
            for (const Otherwise &page : pages)
            {
                if (!query.sql().contains(QLatin1String(page.reads)))
                    continue;
                const toConnection *asked = &query.connection();
                // the view keeps the schema and table only of a read that began well
                const toQueryParams wanted = query.params();
                const Otherwise *chosen = &page;
                QTimer::singleShot(400, qApp, [asked, wanted, chosen]()
                {
                    bool told = false;
                    for (QWidget *widget : QApplication::allWidgets())
                        if (toResultTableView *view = qobject_cast<toResultTableView*>(widget))
                            if (view->objectName() == QLatin1String(chosen->view) && view->sqlName() == QLatin1String(chosen->name))
                            {
                                try
                                {
                                    if (&toConnection::currentConnection(view) != asked)
                                        continue;
                                    view->setSQL(*chosen->plain);
                                    view->refreshWithParams(wanted);
                                    told = true;
                                }
                                catch (...)
                                {
                                }
                            }
                    if (told)
                        Utils::toStatusMessage(QCoreApplication::translate("toBrowserTableWidget", chosen->said), false, false);
                });
                return true;
            }
            return false;
        });
    }
}

toBrowserTableWidget::toBrowserTableWidget(QWidget * parent)
    : toBrowserBaseWidget(parent)
{
    setObjectName("toBrowserTableWidget");

    columnsWidget = new toResultCols(this);
    columnsWidget->setObjectName("columnsWidget");

    indexesView = new toResultTableIndexes(this);
    indexesView->setObjectName("indexesView");

    indexView = new toResultTableView(this);
    indexView->setObjectName("indexView");
    indexView->setSQL(SQLTableIndex);
    indexView->setReadAll(true);

    constraintsView = new toResultTableView(this);
    constraintsView->setObjectName("constraintsView");
    constraintsView->setSQL(SQLTableConstraint);
    constraintsView->setReadAll(true);

    referencesView = new toResultTableView(this);
    referencesView->setObjectName("referencesView");
    referencesView->setSQL(SQLTableReferences);
    referencesView->setReadAll(true);

    schemaView = new toResultDrawing(this);
    schemaView->setObjectName("schemaView");
    connect(schemaView->m_dotGraphView, qOverload<QString const&>(&DotGraphView::selected), this, &toBrowserTableWidget::slotSelected, Qt::QueuedConnection);

    grantsView = new toResultGrants(this);
    grantsView->setObjectName("grantsView");

    triggersView = new toResultTableView(this);
    triggersView->setObjectName("triggersView");
    triggersView->setSQL(SQLTableTrigger);
    triggersView->setReadAll(true);

    resultData = new toResultTableData(this);
    resultData->setObjectName("resultData");

    resultInfo = new toResultItem(this);
    resultInfo->setObjectName("resultInfo");
    resultInfo->setSQL(SQLTableInfo);

    statisticsView = new toResultTableView(this);
    statisticsView->setObjectName("statisticsView");
    statisticsView->setSQL(SQLTableStatistic);
    watchRights();
    statisticsView->setReadAll(true);

    partitionsView = new toResultTableView(this);
    partitionsView->setObjectName("partitionsView");
    partitionsView->setSQL(SQLTablePartitionDBA);
    partitionsView->setReadAll(true);

    extentsView = new toResultExtent(this);
    extentsView->setObjectName("extentsView");

    extractView = new toResultCode(this);
    extractView->setObjectName("extractView");

    createView = new toResultSql(this);
    createView->setObjectName("createResult");
    createView->view()->setObjectName("createView");
    createView->view()->setSqlColumnHeading("Create");
    createView->setSQL(SQLTableCreateMySQL);

    changeConnection();
}

void toBrowserTableWidget::changeConnection()
{
    toBrowserBaseWidget::changeConnection();
    // changeConnection() clears type field which should be set so
    // that extractor knows what type of object TOra is handling.
    setType("TABLE");

    toConnection & c = toConnection::currentConnection(this);

    addTab(columnsWidget, "&Columns");
    // The DDL of the table right after its columns: it is what "schema"
    // means to most. The drawing of the table with what it refers to is
    // the last tab, under the name of what it is.
    if (c.providerIs("Oracle"))
        addTab(extractView, "DD&L");
    else
        extractView->hide();
    if (c.providerIs("QMYSQL") || c.providerIs("QPSQL"))
        addTab(createView->view(), "DD&L");
    else
        createView->view()->hide();
    // Oracle: the indexes with all that is known of the one chosen, as Toad shows them
    if (c.providerIs("Oracle"))
    {
        indexView->hide();
        addTab(indexesView, "&Indexes");
    }
    else
    {
        indexesView->hide();
        addTab(indexView, "&Indexes");
    }

    if (c.providerIs("Oracle") || c.providerIs("QPSQL"))
        addTab(constraintsView, "C&onstraints");
    else
        constraintsView->hide();

    if (c.providerIs("Oracle"))
        addTab(referencesView, "&References");
    else
        referencesView->hide();

    if (c.providerIs("Oracle"))
        addTab(grantsView, "&Grants");
    else
        grantsView->hide();

    addTab(triggersView, "Triggers");

    addTab(resultData, "&Data");

    addTab(resultInfo, "Information");

    if (c.providerIs("SapDB") || c.providerIs("Oracle"))
        addTab(statisticsView, "Statistics");
    else
        statisticsView->hide();

    if (c.providerIs("Oracle"))
    {
        addTab(partitionsView, "Partitions");
        addTab(extentsView, "Extents");
    }
    else
    {
        partitionsView->hide();
        extentsView->hide();
    }

    {
        int pos = 0;
        if (c.providerIs("Oracle"))
            pos = addTab(schemaView, "Diagra&m");
        else
            schemaView->hide();
        if (!DotGraph::hasValidPath())
        {
            schemaView->setDisabled(true);
            schemaView->blockSignals(true);
            if (pos)
                setTabEnabled(pos, false);
            if (pos)
                setTabToolTip(pos, tr("The diagram is drawn with Graphviz, which was not found.\nInstall it, or set its folder in Preferences, Global Settings, GraphViz Path."));
        }
    }
}

void toBrowserTableWidget::slotSelected(const QString& object)
{
    emit selected(object);
}

//void toBrowserTableWidget::enableConstraints(bool enable)
//{
//    QString what(enable ? "ENABLE" : "DISABLE");
//    std::list<QString> migrate;
//    toConnection &conn = toConnection::currentConnection(this);
//
//    try
//    {
//        if (currentWidget() == constraintsView)
//        {
//            for (toResultTableView::iterator it(constraintsView); (*it).isValid(); it++)
//            {
//                if (constraintsView->isRowSelected(*it))
//                {
//                    Utils::toPush(migrate,
//                                  conn.getTraits().quote(schema()) + ":" +
//                                  "TABLE:" +
//                                  conn.getTraits().quote(object()) + ":" +
//                                  "CONSTRAINT:" +
//                                  conn.getTraits().quote((*it).data(Qt::EditRole).toString()) + ":" +
//                                  "DEFINITION:" +
//                                  what);
//                }
//            }
//        }
//        else if (currentWidget() == referencesView)
//        {
//            toResultModel *model = referencesView->model();
//            for (toResultTableView::iterator it(referencesView); (*it).isValid(); it++)
//            {
//                if (referencesView->isRowSelected(*it))
//                {
//                    Utils::toPush(migrate,
//                                  conn.getTraits().quote(model->data((*it).row(), 0).toString()) + ":" +
//                                  "TABLE:" +
//                                  conn.getTraits().quote(model->data((*it).row(), 1).toString()) + ":" +
//                                  "CONSTRAINT:" +
//                                  conn.getTraits().quote(model->data((*it).row(), 2).toString()) + ":" +
//                                  "DEFINITION:" +
//                                  what);
//                }
//            }
//        }
//        else
//        {
//            qDebug("toBrowserTableWidget::enableConstraints - unimplemented");
//            //             toResultView *lst = dynamic_cast<toResultView *>(SecondTab);
//            //             if (lst && lst->sqlName() == "toBrowser:TableTrigger") {
//            // Need work
//            //             }
//        }
//
//        if (migrate.begin() != migrate.end())
//        {
//            //obsolete std::list<QString> drop;
//            // toConnectionSubLoan connSub(conn);
//            // toExtract extract(conn, this);
//            // extract.setPrompt(false);
//            // extract.setHeading(false);
//            // QString sql = extract.migrate(drop, migrate);
//            // connSub->execute("BEGIN\n" + sql + "\nEND;");
//	    throw tr("toBrowserTableWidget::enableConstraints(bool enable) -> toExtract not implemented yet");
//        }
//    }
//    TOCATCH;
//}
