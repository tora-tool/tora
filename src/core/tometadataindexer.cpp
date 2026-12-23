// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tometadataindexer.h"

#include "core/toconnection.h"
#include "core/toeventquery.h"
#include "core/tosql.h"

#include <QtCore/QFileInfo>
#include <QtCore/QLocale>
#include <QtCore/QSettings>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtWidgets/QApplication>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>

#include <string>

// The statements. Each reads a whole schema; those that can be asked about a
// single object have a second form for that, the same statement with one
// more condition, which a refresh uses. All are on ALL_ views: what the
// user may not see is not in the index.

#define TO_INDEX_OWN ":own<char[128],in>"
#define TO_INDEX_NAM ":nam<char[128],in>"

static toSQL SQLIdentity(
    "toMetadataIndexer:Identity",
    "select sys_context('USERENV', 'CON_DBID'), sys_context('USERENV', 'SERVICE_NAME'), sys_context('USERENV', 'DB_NAME') from dual",
    "Which database this is: the DBID of the database or container, the service, the name",
    "1201",
    "Oracle"
);

static toSQL SQLIdentityOld(
    "toMetadataIndexer:IdentityOld",
    "select 'name-' || sys_context('USERENV', 'DB_NAME'), sys_context('USERENV', 'SERVICE_NAME'), sys_context('USERENV', 'DB_NAME') from dual",
    "Which database this is, where the DBID cannot be asked for without a privilege: by its name",
    "1101",
    "Oracle"
);

static toSQL SQLObjects(
    "toMetadataIndexer:Objects",
    "select object_name, object_type, to_char(last_ddl_time, 'YYYYMMDDHH24MISS'), status\n"
    "  from sys.all_objects\n"
    " where owner = " TO_INDEX_OWN " and subobject_name is null and object_name not like 'BIN$%'\n"
    "   and object_type in ('TABLE', 'VIEW', 'MATERIALIZED VIEW', 'SEQUENCE', 'SYNONYM', 'PACKAGE', 'PACKAGE BODY',\n"
    "                       'PROCEDURE', 'FUNCTION', 'TYPE', 'TYPE BODY', 'TRIGGER', 'INDEX')\n"
    " order by object_name, object_type",
    "The objects of a schema with the time each was last changed",
    "1101",
    "Oracle"
);

#define TO_INDEX_NUMROWS \
    "select table_name, num_rows from sys.all_tables where owner = " TO_INDEX_OWN
static toSQL SQLNumRows("toMetadataIndexer:NumRows", TO_INDEX_NUMROWS,
                        "The number of rows of each table, as its statistics have it", "1101", "Oracle");
static toSQL SQLNumRowsOf("toMetadataIndexer:NumRowsOf", TO_INDEX_NUMROWS " and table_name = " TO_INDEX_NAM,
                          "The number of rows of a table, as its statistics have it", "1101", "Oracle");

#define TO_INDEX_TABCOMMENTS \
    "select table_name, comments from sys.all_tab_comments where owner = " TO_INDEX_OWN " and comments is not null"
static toSQL SQLTabComments("toMetadataIndexer:TabComments", TO_INDEX_TABCOMMENTS,
                            "The comments on the tables and views of a schema", "1101", "Oracle");
static toSQL SQLTabCommentsOf("toMetadataIndexer:TabCommentsOf", TO_INDEX_TABCOMMENTS " and table_name = " TO_INDEX_NAM,
                              "The comment on a table or view", "1101", "Oracle");

#define TO_INDEX_COLUMNS_1 \
    "select table_name, column_name,\n" \
    "       data_type || case\n" \
    "         when data_type in ('VARCHAR2', 'NVARCHAR2', 'CHAR', 'NCHAR')\n" \
    "           then '(' || char_length || case char_used when 'C' then ' CHAR' end || ')'\n" \
    "         when data_type = 'RAW' then '(' || data_length || ')'\n" \
    "         when data_type = 'NUMBER' and data_precision is not null\n" \
    "           then '(' || data_precision || case when data_scale > 0 then ',' || data_scale end || ')'\n" \
    "       end,\n" \
    "       nullable\n" \
    "  from sys.all_tab_columns\n" \
    " where owner = " TO_INDEX_OWN
#define TO_INDEX_COLUMNS_2 "\n order by table_name, column_id"
static toSQL SQLColumns("toMetadataIndexer:Columns", TO_INDEX_COLUMNS_1 TO_INDEX_COLUMNS_2,
                        "The columns of the tables and views of a schema, with their types as declared", "1101", "Oracle");
static toSQL SQLColumnsOf("toMetadataIndexer:ColumnsOf", TO_INDEX_COLUMNS_1 " and table_name = " TO_INDEX_NAM TO_INDEX_COLUMNS_2,
                          "The columns of a table or view, with their types as declared", "1101", "Oracle");

#define TO_INDEX_COLCOMMENTS \
    "select table_name, column_name, comments from sys.all_col_comments where owner = " TO_INDEX_OWN " and comments is not null"
static toSQL SQLColComments("toMetadataIndexer:ColComments", TO_INDEX_COLCOMMENTS,
                            "The comments on the columns of a schema", "1101", "Oracle");
static toSQL SQLColCommentsOf("toMetadataIndexer:ColCommentsOf", TO_INDEX_COLCOMMENTS " and table_name = " TO_INDEX_NAM,
                              "The comments on the columns of a table or view", "1101", "Oracle");

#define TO_INDEX_KEYS_1 \
    "select c.table_name, c.constraint_name, c.constraint_type, cc.column_name\n" \
    "  from sys.all_constraints c\n" \
    "  join sys.all_cons_columns cc on cc.owner = c.owner and cc.constraint_name = c.constraint_name\n" \
    " where c.owner = " TO_INDEX_OWN " and c.constraint_type in ('P', 'U', 'R') and c.table_name not like 'BIN$%'"
#define TO_INDEX_KEYS_2 "\n order by c.table_name, c.constraint_name, cc.position"
static toSQL SQLKeys("toMetadataIndexer:Keys", TO_INDEX_KEYS_1 TO_INDEX_KEYS_2,
                     "The primary, unique and foreign keys of a schema with their columns", "1101", "Oracle");
static toSQL SQLKeysOf("toMetadataIndexer:KeysOf", TO_INDEX_KEYS_1 " and c.table_name = " TO_INDEX_NAM TO_INDEX_KEYS_2,
                       "The primary, unique and foreign keys of a table with their columns", "1101", "Oracle");

#define TO_INDEX_KEYREFS_1 \
    "select c.table_name, c.constraint_name, r.owner, r.table_name, rc.column_name\n" \
    "  from sys.all_constraints c\n" \
    "  join sys.all_constraints r on r.owner = c.r_owner and r.constraint_name = c.r_constraint_name\n" \
    "  join sys.all_cons_columns rc on rc.owner = r.owner and rc.constraint_name = r.constraint_name\n" \
    " where c.owner = " TO_INDEX_OWN " and c.constraint_type = 'R' and c.table_name not like 'BIN$%'"
#define TO_INDEX_KEYREFS_2 "\n order by c.table_name, c.constraint_name, rc.position"
static toSQL SQLKeyRefs("toMetadataIndexer:KeyRefs", TO_INDEX_KEYREFS_1 TO_INDEX_KEYREFS_2,
                        "What the foreign keys of a schema point to", "1101", "Oracle");
static toSQL SQLKeyRefsOf("toMetadataIndexer:KeyRefsOf", TO_INDEX_KEYREFS_1 " and c.table_name = " TO_INDEX_NAM TO_INDEX_KEYREFS_2,
                          "What the foreign keys of a table point to", "1101", "Oracle");

#define TO_INDEX_INDEXES_1 \
    "select i.table_name, i.index_name, i.uniqueness, ic.column_name\n" \
    "  from sys.all_indexes i\n" \
    "  join sys.all_ind_columns ic on ic.index_owner = i.owner and ic.index_name = i.index_name\n" \
    " where i.table_owner = " TO_INDEX_OWN " and i.table_name not like 'BIN$%'"
#define TO_INDEX_INDEXES_2 "\n order by i.table_name, i.index_name, ic.column_position"
static toSQL SQLIndexes("toMetadataIndexer:Indexes", TO_INDEX_INDEXES_1 TO_INDEX_INDEXES_2,
                        "The indexes on the tables of a schema with their columns", "1101", "Oracle");
static toSQL SQLIndexesOf("toMetadataIndexer:IndexesOf", TO_INDEX_INDEXES_1 " and i.table_name = " TO_INDEX_NAM TO_INDEX_INDEXES_2,
                          "The indexes on a table with their columns", "1101", "Oracle");

// A row for each argument; a procedure without arguments has a row of nulls.
// Position 0 is what a function returns.
#define TO_INDEX_ROUTINES_1 \
    "select p.object_name, p.procedure_name, p.subprogram_id, a.position, a.argument_name, a.in_out, a.data_type, a.defaulted\n" \
    "  from sys.all_procedures p\n" \
    "  left join sys.all_arguments a\n" \
    "    on a.owner = p.owner and a.object_id = p.object_id and a.subprogram_id = p.subprogram_id and a.data_level = 0\n" \
    " where p.owner = " TO_INDEX_OWN "\n" \
    "   and ((p.object_type in ('PACKAGE', 'TYPE') and p.procedure_name is not null)\n" \
    "     or (p.object_type in ('PROCEDURE', 'FUNCTION') and p.procedure_name is null))"
#define TO_INDEX_ROUTINES_2 "\n order by p.object_name, p.subprogram_id, a.position"
static toSQL SQLRoutines("toMetadataIndexer:Routines", TO_INDEX_ROUTINES_1 TO_INDEX_ROUTINES_2,
                         "The procedures and functions of a schema, in packages or not, with their arguments", "1101", "Oracle");
static toSQL SQLRoutinesOf("toMetadataIndexer:RoutinesOf", TO_INDEX_ROUTINES_1 " and p.object_name = " TO_INDEX_NAM TO_INDEX_ROUTINES_2,
                           "The procedures and functions of a package, or one that stands for itself, with their arguments", "1101", "Oracle");

#define TO_INDEX_SYNONYMS \
    "select synonym_name, table_owner, table_name, db_link from sys.all_synonyms where owner = " TO_INDEX_OWN
static toSQL SQLSynonyms("toMetadataIndexer:Synonyms", TO_INDEX_SYNONYMS,
                         "The synonyms of a schema and what they stand for", "1101", "Oracle");
static toSQL SQLSynonymsOf("toMetadataIndexer:SynonymsOf", TO_INDEX_SYNONYMS " and synonym_name = " TO_INDEX_NAM,
                           "What a synonym stands for", "1101", "Oracle");

// MySQL: the same steps from information_schema, the same columns. A
// schema is a database. MySQL keeps no time of the last ALTER TABLE: the
// mark of a table's last change is made of its creation time and of what
// its columns, indexes, keys and comment are, so that any change to them
// changes it. A statement takes its binds in the order they stand, written
// as MySQL's lexer reads them (one option, no ",in").
#define TO_INDEX_MYSQL_OWN ":own<char[128]>"
#define TO_INDEX_MYSQL_NAM ":nam<char[128]>"
#define TO_INDEX_MYSQL_TABLE_MARK \
    "concat(coalesce(date_format(t.create_time, '%Y%m%d%H%i%s'), ''), '/',\n" \
    "       (select coalesce(sum(crc32(concat_ws('|', c.column_name, c.ordinal_position, c.column_type, c.is_nullable,\n" \
    "                                            c.column_comment))), 0)\n" \
    "          from information_schema.columns c where c.table_schema = t.table_schema and c.table_name = t.table_name), '/',\n" \
    "       (select coalesce(sum(crc32(concat_ws('|', s.index_name, s.seq_in_index, s.column_name, s.non_unique))), 0)\n" \
    "          from information_schema.statistics s where s.table_schema = t.table_schema and s.table_name = t.table_name), '/',\n" \
    "       (select coalesce(sum(crc32(concat_ws('|', k.constraint_name, k.column_name, k.ordinal_position,\n" \
    "                                            k.referenced_table_schema, k.referenced_table_name, k.referenced_column_name))), 0)\n" \
    "          from information_schema.key_column_usage k where k.table_schema = t.table_schema and k.table_name = t.table_name), '/',\n" \
    "       crc32(t.table_comment))"

static toSQL SQLIdentityMySQL(
    "toMetadataIndexer:Identity",
    "select @@server_uuid, concat(@@hostname, ':', @@port), @@hostname",
    "", "0800", "QMYSQL");

static toSQL SQLIdentityOldMySQL(
    "toMetadataIndexer:IdentityOld",
    "select concat('name-', @@hostname, ':', @@port), concat(@@hostname, ':', @@port), @@hostname",
    "", "0800", "QMYSQL");

static toSQL SQLObjectsMySQL(
    "toMetadataIndexer:Objects",
    "with w as (select " TO_INDEX_MYSQL_OWN " as s)\n"
    "select t.table_name, case t.table_type when 'VIEW' then 'VIEW' else 'TABLE' end, " TO_INDEX_MYSQL_TABLE_MARK ", 'VALID'\n"
    "  from information_schema.tables t join w on t.table_schema = w.s\n"
    "union all\n"
    "select r.routine_name, r.routine_type, date_format(r.last_altered, '%Y%m%d%H%i%s'), 'VALID'\n"
    "  from information_schema.routines r join w on r.routine_schema = w.s\n"
    "union all\n"
    "select g.trigger_name, 'TRIGGER', date_format(g.created, '%Y%m%d%H%i%s'), 'VALID'\n"
    "  from information_schema.triggers g join w on g.trigger_schema = w.s\n"
    " order by 1, 2",
    "", "0800", "QMYSQL");

#define TO_INDEX_MYSQL_NUMROWS \
    "select table_name, table_rows from information_schema.tables\n" \
    " where table_schema = " TO_INDEX_MYSQL_OWN " and table_type = 'BASE TABLE'"
static toSQL SQLNumRowsMySQL("toMetadataIndexer:NumRows", TO_INDEX_MYSQL_NUMROWS, "", "0800", "QMYSQL");
static toSQL SQLNumRowsOfMySQL("toMetadataIndexer:NumRowsOf", TO_INDEX_MYSQL_NUMROWS " and table_name = " TO_INDEX_MYSQL_NAM,
                               "", "0800", "QMYSQL");

#define TO_INDEX_MYSQL_TABCOMMENTS \
    "select table_name, table_comment from information_schema.tables\n" \
    " where table_schema = " TO_INDEX_MYSQL_OWN " and table_type = 'BASE TABLE' and table_comment <> ''"
static toSQL SQLTabCommentsMySQL("toMetadataIndexer:TabComments", TO_INDEX_MYSQL_TABCOMMENTS, "", "0800", "QMYSQL");
static toSQL SQLTabCommentsOfMySQL("toMetadataIndexer:TabCommentsOf", TO_INDEX_MYSQL_TABCOMMENTS " and table_name = " TO_INDEX_MYSQL_NAM,
                                   "", "0800", "QMYSQL");

#define TO_INDEX_MYSQL_COLUMNS_1 \
    "select table_name, column_name, column_type, case is_nullable when 'YES' then 'Y' else 'N' end\n" \
    "  from information_schema.columns\n" \
    " where table_schema = " TO_INDEX_MYSQL_OWN
#define TO_INDEX_MYSQL_COLUMNS_2 "\n order by table_name, ordinal_position"
static toSQL SQLColumnsMySQL("toMetadataIndexer:Columns", TO_INDEX_MYSQL_COLUMNS_1 TO_INDEX_MYSQL_COLUMNS_2, "", "0800", "QMYSQL");
static toSQL SQLColumnsOfMySQL("toMetadataIndexer:ColumnsOf",
                               TO_INDEX_MYSQL_COLUMNS_1 " and table_name = " TO_INDEX_MYSQL_NAM TO_INDEX_MYSQL_COLUMNS_2,
                               "", "0800", "QMYSQL");

#define TO_INDEX_MYSQL_COLCOMMENTS \
    "select table_name, column_name, column_comment from information_schema.columns\n" \
    " where table_schema = " TO_INDEX_MYSQL_OWN " and column_comment <> ''"
static toSQL SQLColCommentsMySQL("toMetadataIndexer:ColComments", TO_INDEX_MYSQL_COLCOMMENTS, "", "0800", "QMYSQL");
static toSQL SQLColCommentsOfMySQL("toMetadataIndexer:ColCommentsOf", TO_INDEX_MYSQL_COLCOMMENTS " and table_name = " TO_INDEX_MYSQL_NAM,
                                   "", "0800", "QMYSQL");

#define TO_INDEX_MYSQL_KEYS_1 \
    "select k.table_name, k.constraint_name,\n" \
    "       case c.constraint_type when 'PRIMARY KEY' then 'P' when 'UNIQUE' then 'U' else 'R' end, k.column_name\n" \
    "  from information_schema.table_constraints c\n" \
    "  join information_schema.key_column_usage k\n" \
    "    on k.constraint_schema = c.constraint_schema and k.constraint_name = c.constraint_name and k.table_name = c.table_name\n" \
    " where c.table_schema = " TO_INDEX_MYSQL_OWN " and c.constraint_type in ('PRIMARY KEY', 'UNIQUE', 'FOREIGN KEY')"
#define TO_INDEX_MYSQL_KEYS_2 "\n order by k.table_name, k.constraint_name, k.ordinal_position"
static toSQL SQLKeysMySQL("toMetadataIndexer:Keys", TO_INDEX_MYSQL_KEYS_1 TO_INDEX_MYSQL_KEYS_2, "", "0800", "QMYSQL");
static toSQL SQLKeysOfMySQL("toMetadataIndexer:KeysOf", TO_INDEX_MYSQL_KEYS_1 " and c.table_name = " TO_INDEX_MYSQL_NAM TO_INDEX_MYSQL_KEYS_2,
                            "", "0800", "QMYSQL");

#define TO_INDEX_MYSQL_KEYREFS_1 \
    "select table_name, constraint_name, referenced_table_schema, referenced_table_name, referenced_column_name\n" \
    "  from information_schema.key_column_usage\n" \
    " where table_schema = " TO_INDEX_MYSQL_OWN " and referenced_table_name is not null"
#define TO_INDEX_MYSQL_KEYREFS_2 "\n order by table_name, constraint_name, ordinal_position"
static toSQL SQLKeyRefsMySQL("toMetadataIndexer:KeyRefs", TO_INDEX_MYSQL_KEYREFS_1 TO_INDEX_MYSQL_KEYREFS_2, "", "0800", "QMYSQL");
static toSQL SQLKeyRefsOfMySQL("toMetadataIndexer:KeyRefsOf",
                               TO_INDEX_MYSQL_KEYREFS_1 " and table_name = " TO_INDEX_MYSQL_NAM TO_INDEX_MYSQL_KEYREFS_2,
                               "", "0800", "QMYSQL");

// an index on an expression (8.0.13) has no column: the expression stands for it
#define TO_INDEX_MYSQL_INDEXES_1 \
    "select table_name, index_name, case non_unique when 0 then 'UNIQUE' else 'NONUNIQUE' end, coalesce(column_name, expression)\n" \
    "  from information_schema.statistics\n" \
    " where table_schema = " TO_INDEX_MYSQL_OWN
#define TO_INDEX_MYSQL_INDEXES_2 "\n order by table_name, index_name, seq_in_index"
static toSQL SQLIndexesMySQL("toMetadataIndexer:Indexes", TO_INDEX_MYSQL_INDEXES_1 TO_INDEX_MYSQL_INDEXES_2, "", "0800", "QMYSQL");
static toSQL SQLIndexesOfMySQL("toMetadataIndexer:IndexesOf",
                               TO_INDEX_MYSQL_INDEXES_1 " and table_name = " TO_INDEX_MYSQL_NAM TO_INDEX_MYSQL_INDEXES_2,
                               "", "0800", "QMYSQL");

// MariaDB has no index on an expression (a generated column takes its
// place), and no column for it
#define TO_INDEX_MARIADB_INDEXES_1 \
    "select table_name, index_name, case non_unique when 0 then 'UNIQUE' else 'NONUNIQUE' end, column_name\n" \
    "  from information_schema.statistics\n" \
    " where table_schema = " TO_INDEX_MYSQL_OWN
static toSQL SQLIndexesMariaDb("toMetadataIndexer:Indexes", TO_INDEX_MARIADB_INDEXES_1 TO_INDEX_MYSQL_INDEXES_2, "", "0000", "QMARIADB");
static toSQL SQLIndexesOfMariaDb("toMetadataIndexer:IndexesOf",
                                 TO_INDEX_MARIADB_INDEXES_1 " and table_name = " TO_INDEX_MYSQL_NAM TO_INDEX_MYSQL_INDEXES_2,
                                 "", "0000", "QMARIADB");

// No packages: every routine stands for itself. A procedure and a function
// may have one name; they are told apart as subprograms 1 and 2.
#define TO_INDEX_MYSQL_ROUTINES_1 \
    "select r.routine_name, '', case r.routine_type when 'PROCEDURE' then 1 else 2 end, p.ordinal_position, p.parameter_name,\n" \
    "       case when p.ordinal_position = 0 then 'OUT' when p.parameter_mode = 'INOUT' then 'IN/OUT' else p.parameter_mode end,\n" \
    "       upper(p.dtd_identifier), 'N'\n" \
    "  from information_schema.routines r\n" \
    "  left join information_schema.parameters p\n" \
    "    on p.specific_schema = r.routine_schema and p.specific_name = r.specific_name\n" \
    " where r.routine_schema = " TO_INDEX_MYSQL_OWN
#define TO_INDEX_MYSQL_ROUTINES_2 "\n order by r.routine_name, 3, p.ordinal_position"
static toSQL SQLRoutinesMySQL("toMetadataIndexer:Routines", TO_INDEX_MYSQL_ROUTINES_1 TO_INDEX_MYSQL_ROUTINES_2, "", "0800", "QMYSQL");
static toSQL SQLRoutinesOfMySQL("toMetadataIndexer:RoutinesOf",
                                TO_INDEX_MYSQL_ROUTINES_1 " and r.routine_name = " TO_INDEX_MYSQL_NAM TO_INDEX_MYSQL_ROUTINES_2,
                                "", "0800", "QMYSQL");

// No synonyms: no rows
#define TO_INDEX_MYSQL_SYNONYMS \
    "select table_name, table_schema, table_name, null from information_schema.tables\n" \
    " where 1 = 0 and table_schema = " TO_INDEX_MYSQL_OWN
static toSQL SQLSynonymsMySQL("toMetadataIndexer:Synonyms", TO_INDEX_MYSQL_SYNONYMS, "", "0800", "QMYSQL");
static toSQL SQLSynonymsOfMySQL("toMetadataIndexer:SynonymsOf", TO_INDEX_MYSQL_SYNONYMS " and table_name = " TO_INDEX_MYSQL_NAM,
                                "", "0800", "QMYSQL");

// PostgreSQL: the same steps from pg_catalog, the same columns. The
// schema is one of the database's (current_schema() for the user's own).
// PostgreSQL keeps no time of the last change of a table: its mark is made
// of what its columns, indexes, constraints, comments and (for a view) its
// query are. A routine may be overloaded: its overloads are subprograms 1,
// 2, ... in the order they were made. Only what the login may use is
// listed. The binds go through the MySQL lexer (no "::" casts) and are
// bound by name (no name twice).
#define TO_INDEX_PG_OWN ":own<char[128]>"
#define TO_INDEX_PG_NAM ":nam<char[128]>"
#define TO_INDEX_PG_TABLE_KINDS "('r', 'p', 'v', 'm', 'f')"
#define TO_INDEX_PG_MAY_USE "has_table_privilege(c.oid, 'SELECT, INSERT, UPDATE, DELETE, TRUNCATE, REFERENCES, TRIGGER')"
#define TO_INDEX_PG_FROM_TABLES \
    "  from pg_class c join pg_namespace n on n.oid = c.relnamespace\n" \
    " where n.nspname = " TO_INDEX_PG_OWN " and c.relkind in " TO_INDEX_PG_TABLE_KINDS " and " TO_INDEX_PG_MAY_USE

static toSQL SQLIdentityPg(
    "toMetadataIndexer:Identity",
    "select system_identifier || '-' || current_database(),\n"
    "       coalesce(host(inet_server_addr()), 'local') || ':' || current_setting('port') || '/' || current_database(),\n"
    "       current_database()\n"
    "  from pg_control_system()",
    "", "1100", "QPSQL");

static toSQL SQLIdentityOldPg(
    "toMetadataIndexer:IdentityOld",
    "select 'name-' || coalesce(host(inet_server_addr()), 'local') || ':' || current_setting('port') || '/' || current_database(),\n"
    "       coalesce(host(inet_server_addr()), 'local') || ':' || current_setting('port') || '/' || current_database(),\n"
    "       current_database()",
    "", "1100", "QPSQL");

static toSQL SQLObjectsPg(
    "toMetadataIndexer:Objects",
    "with s as (select oid from pg_namespace where nspname = " TO_INDEX_PG_OWN ")\n"
    "select c.relname,\n"
    "       case c.relkind when 'v' then 'VIEW' when 'm' then 'MATERIALIZED VIEW' when 'S' then 'SEQUENCE' else 'TABLE' end,\n"
    "       md5(concat_ws('/',\n"
    "           (select string_agg(a.attname || ' ' || format_type(a.atttypid, a.atttypmod) || ' ' || a.attnotnull\n"
    "                              || ' ' || coalesce(col_description(c.oid, a.attnum), ''), ',' order by a.attnum)\n"
    "              from pg_attribute a where a.attrelid = c.oid and a.attnum > 0 and not a.attisdropped),\n"
    "           (select string_agg(pg_get_indexdef(i.indexrelid), ',' order by i.indexrelid) from pg_index i where i.indrelid = c.oid),\n"
    "           (select string_agg(k.conname || ' ' || pg_get_constraintdef(k.oid), ',' order by k.conname)\n"
    "              from pg_constraint k where k.conrelid = c.oid),\n"
    "           obj_description(c.oid, 'pg_class'),\n"
    "           case when c.relkind in ('v', 'm') then pg_get_viewdef(c.oid) end)),\n"
    "       'VALID'\n"
    "  from pg_class c join s on c.relnamespace = s.oid\n"
    " where c.relkind in ('r', 'p', 'v', 'm', 'f', 'S') and " TO_INDEX_PG_MAY_USE "\n"
    "union all\n"
    "select p.proname, case p.prokind when 'p' then 'PROCEDURE' else 'FUNCTION' end,\n"
    "       md5(string_agg(pg_get_function_identity_arguments(p.oid) || ' ' || coalesce(pg_get_function_result(p.oid), '')\n"
    "                      || ' ' || p.prosrc, ',' order by p.oid)),\n"
    "       'VALID'\n"
    "  from pg_proc p join s on p.pronamespace = s.oid\n"
    " where p.prokind in ('f', 'p') and has_function_privilege(p.oid, 'EXECUTE')\n"
    " group by p.proname, p.prokind\n"
    " order by 1, 2",
    "", "1100", "QPSQL");

// reltuples is -1 for a table never analyzed (14 and later): not known
#define TO_INDEX_PG_NUMROWS \
    "select c.relname, case when c.reltuples >= 0 then cast(c.reltuples as bigint) end\n" \
    TO_INDEX_PG_FROM_TABLES " and c.relkind in ('r', 'p', 'm', 'f')"
static toSQL SQLNumRowsPg("toMetadataIndexer:NumRows", TO_INDEX_PG_NUMROWS, "", "1100", "QPSQL");
static toSQL SQLNumRowsOfPg("toMetadataIndexer:NumRowsOf", TO_INDEX_PG_NUMROWS " and c.relname = " TO_INDEX_PG_NAM,
                            "", "1100", "QPSQL");

#define TO_INDEX_PG_TABCOMMENTS \
    "select c.relname, obj_description(c.oid, 'pg_class')\n" \
    TO_INDEX_PG_FROM_TABLES " and obj_description(c.oid, 'pg_class') is not null"
static toSQL SQLTabCommentsPg("toMetadataIndexer:TabComments", TO_INDEX_PG_TABCOMMENTS, "", "1100", "QPSQL");
static toSQL SQLTabCommentsOfPg("toMetadataIndexer:TabCommentsOf", TO_INDEX_PG_TABCOMMENTS " and c.relname = " TO_INDEX_PG_NAM,
                                "", "1100", "QPSQL");

#define TO_INDEX_PG_COLUMNS_1 \
    "select c.relname, a.attname, format_type(a.atttypid, a.atttypmod), case when a.attnotnull then 'N' else 'Y' end\n" \
    "  from pg_class c join pg_namespace n on n.oid = c.relnamespace\n" \
    "  join pg_attribute a on a.attrelid = c.oid and a.attnum > 0 and not a.attisdropped\n" \
    " where n.nspname = " TO_INDEX_PG_OWN " and c.relkind in " TO_INDEX_PG_TABLE_KINDS " and " TO_INDEX_PG_MAY_USE
#define TO_INDEX_PG_COLUMNS_2 "\n order by c.relname, a.attnum"
static toSQL SQLColumnsPg("toMetadataIndexer:Columns", TO_INDEX_PG_COLUMNS_1 TO_INDEX_PG_COLUMNS_2, "", "1100", "QPSQL");
static toSQL SQLColumnsOfPg("toMetadataIndexer:ColumnsOf", TO_INDEX_PG_COLUMNS_1 " and c.relname = " TO_INDEX_PG_NAM TO_INDEX_PG_COLUMNS_2,
                            "", "1100", "QPSQL");

#define TO_INDEX_PG_COLCOMMENTS \
    "select c.relname, a.attname, col_description(c.oid, a.attnum)\n" \
    "  from pg_class c join pg_namespace n on n.oid = c.relnamespace\n" \
    "  join pg_attribute a on a.attrelid = c.oid and a.attnum > 0 and not a.attisdropped\n" \
    " where n.nspname = " TO_INDEX_PG_OWN " and c.relkind in " TO_INDEX_PG_TABLE_KINDS " and " TO_INDEX_PG_MAY_USE "\n" \
    "   and col_description(c.oid, a.attnum) is not null"
static toSQL SQLColCommentsPg("toMetadataIndexer:ColComments", TO_INDEX_PG_COLCOMMENTS, "", "1100", "QPSQL");
static toSQL SQLColCommentsOfPg("toMetadataIndexer:ColCommentsOf", TO_INDEX_PG_COLCOMMENTS " and c.relname = " TO_INDEX_PG_NAM,
                                "", "1100", "QPSQL");

#define TO_INDEX_PG_KEYS_1 \
    "select c.relname, k.conname, case k.contype when 'p' then 'P' when 'u' then 'U' else 'R' end, a.attname\n" \
    "  from pg_constraint k join pg_class c on c.oid = k.conrelid join pg_namespace n on n.oid = c.relnamespace\n" \
    "  cross join lateral unnest(k.conkey) with ordinality as u(attnum, position)\n" \
    "  join pg_attribute a on a.attrelid = c.oid and a.attnum = u.attnum\n" \
    " where n.nspname = " TO_INDEX_PG_OWN " and k.contype in ('p', 'u', 'f') and " TO_INDEX_PG_MAY_USE
#define TO_INDEX_PG_KEYS_2 "\n order by c.relname, k.conname, u.position"
static toSQL SQLKeysPg("toMetadataIndexer:Keys", TO_INDEX_PG_KEYS_1 TO_INDEX_PG_KEYS_2, "", "1100", "QPSQL");
static toSQL SQLKeysOfPg("toMetadataIndexer:KeysOf", TO_INDEX_PG_KEYS_1 " and c.relname = " TO_INDEX_PG_NAM TO_INDEX_PG_KEYS_2,
                         "", "1100", "QPSQL");

#define TO_INDEX_PG_KEYREFS_1 \
    "select c.relname, k.conname, rn.nspname, r.relname, a.attname\n" \
    "  from pg_constraint k join pg_class c on c.oid = k.conrelid join pg_namespace n on n.oid = c.relnamespace\n" \
    "  join pg_class r on r.oid = k.confrelid join pg_namespace rn on rn.oid = r.relnamespace\n" \
    "  cross join lateral unnest(k.confkey) with ordinality as u(attnum, position)\n" \
    "  join pg_attribute a on a.attrelid = r.oid and a.attnum = u.attnum\n" \
    " where n.nspname = " TO_INDEX_PG_OWN " and k.contype = 'f' and " TO_INDEX_PG_MAY_USE
#define TO_INDEX_PG_KEYREFS_2 "\n order by c.relname, k.conname, u.position"
static toSQL SQLKeyRefsPg("toMetadataIndexer:KeyRefs", TO_INDEX_PG_KEYREFS_1 TO_INDEX_PG_KEYREFS_2, "", "1100", "QPSQL");
static toSQL SQLKeyRefsOfPg("toMetadataIndexer:KeyRefsOf", TO_INDEX_PG_KEYREFS_1 " and c.relname = " TO_INDEX_PG_NAM TO_INDEX_PG_KEYREFS_2,
                            "", "1100", "QPSQL");

// the key columns of an index, not those it INCLUDEs; an expression stands
// for a column
#define TO_INDEX_PG_INDEXES_1 \
    "select c.relname, x.relname, case when i.indisunique then 'UNIQUE' else 'NONUNIQUE' end,\n" \
    "       case when u.attnum = 0 then pg_get_indexdef(i.indexrelid, cast(u.position as integer), true) else a.attname end\n" \
    "  from pg_index i join pg_class c on c.oid = i.indrelid join pg_namespace n on n.oid = c.relnamespace\n" \
    "  join pg_class x on x.oid = i.indexrelid\n" \
    "  cross join lateral unnest(i.indkey) with ordinality as u(attnum, position)\n" \
    "  left join pg_attribute a on a.attrelid = c.oid and a.attnum = u.attnum\n" \
    " where n.nspname = " TO_INDEX_PG_OWN " and u.position <= i.indnkeyatts and " TO_INDEX_PG_MAY_USE
#define TO_INDEX_PG_INDEXES_2 "\n order by c.relname, x.relname, u.position"
static toSQL SQLIndexesPg("toMetadataIndexer:Indexes", TO_INDEX_PG_INDEXES_1 TO_INDEX_PG_INDEXES_2, "", "1100", "QPSQL");
static toSQL SQLIndexesOfPg("toMetadataIndexer:IndexesOf", TO_INDEX_PG_INDEXES_1 " and c.relname = " TO_INDEX_PG_NAM TO_INDEX_PG_INDEXES_2,
                            "", "1100", "QPSQL");

// No packages. An argument of a function that returns a table (mode t) is
// a column of its result, which position 0 names.
#define TO_INDEX_PG_ROUTINES_1 \
    "with p as (select p.*, dense_rank() over (partition by p.proname order by p.oid) as sub\n" \
    "             from pg_proc p join pg_namespace n on n.oid = p.pronamespace\n" \
    "            where n.nspname = " TO_INDEX_PG_OWN " and p.prokind in ('f', 'p') and has_function_privilege(p.oid, 'EXECUTE')"
#define TO_INDEX_PG_ROUTINES_2 "),\n" \
    "     a as (select p.oid, a.t, a.m, a.nm, a.n,\n" \
    "                  sum(case when coalesce(a.m, 'i') in ('i', 'b', 'v') then 1 else 0 end) over (partition by p.oid order by a.n) as k\n" \
    "             from p left join lateral unnest(coalesce(p.proallargtypes, cast(p.proargtypes as oid[])), p.proargmodes, p.proargnames)\n" \
    "                  with ordinality as a(t, m, nm, n) on true)\n" \
    "select p.proname, '', p.sub, a.n, coalesce(nullif(a.nm, ''), '$' || a.n),\n" \
    "       case coalesce(a.m, 'i') when 'o' then 'OUT' when 'b' then 'IN/OUT' else 'IN' end,\n" \
    "       format_type(a.t, null),\n" \
    "       case when coalesce(a.m, 'i') in ('i', 'b', 'v') and a.k > p.pronargs - p.pronargdefaults then 'Y' else 'N' end\n" \
    "  from p join a on a.oid = p.oid\n" \
    " where coalesce(a.m, 'i') <> 't'\n" \
    "union all\n" \
    "select p.proname, '', p.sub, 0, null, 'OUT', pg_get_function_result(p.oid), 'N'\n" \
    "  from p where p.prokind = 'f'\n" \
    " order by 1, 3, 4"
static toSQL SQLRoutinesPg("toMetadataIndexer:Routines", TO_INDEX_PG_ROUTINES_1 TO_INDEX_PG_ROUTINES_2, "", "1100", "QPSQL");
static toSQL SQLRoutinesOfPg("toMetadataIndexer:RoutinesOf",
                             TO_INDEX_PG_ROUTINES_1 " and p.proname = " TO_INDEX_PG_NAM TO_INDEX_PG_ROUTINES_2,
                             "", "1100", "QPSQL");

// No synonyms: no rows
#define TO_INDEX_PG_SYNONYMS \
    "select c.relname, n.nspname, c.relname, null from pg_class c join pg_namespace n on n.oid = c.relnamespace\n" \
    " where 1 = 0 and n.nspname = " TO_INDEX_PG_OWN
static toSQL SQLSynonymsPg("toMetadataIndexer:Synonyms", TO_INDEX_PG_SYNONYMS, "", "1100", "QPSQL");
static toSQL SQLSynonymsOfPg("toMetadataIndexer:SynonymsOf", TO_INDEX_PG_SYNONYMS " and c.relname = " TO_INDEX_PG_NAM,
                             "", "1100", "QPSQL");

namespace
{
    using namespace toMetadataIndexRows;

    struct Statement
    {
        const toSQL *schema; // for a whole schema
        const toSQL *object; // for one object of it; null if there is no such form
        int width;
    };
    // in the order of toMetadataIndexRows::Step
    const Statement Statements[StepCount] =
    {
        { &SQLObjects, nullptr, 4 },
        { &SQLNumRows, &SQLNumRowsOf, 2 },
        { &SQLTabComments, &SQLTabCommentsOf, 2 },
        { &SQLColumns, &SQLColumnsOf, 4 },
        { &SQLColComments, &SQLColCommentsOf, 3 },
        { &SQLKeys, &SQLKeysOf, 4 },
        { &SQLKeyRefs, &SQLKeyRefsOf, 5 },
        { &SQLIndexes, &SQLIndexesOf, 4 },
        { &SQLRoutines, &SQLRoutinesOf, 8 },
        { &SQLSynonyms, &SQLSynonymsOf, 4 },
    };

    // With more changed objects than this a schema is read anew in one go
    const int RefreshLimit = 40;
}

// Lives in the indexer's thread and owns the connection to the file that is
// written through.
class toMetadataIndexer::Writer : public QObject
{
    public:
        explicit Writer(const QString &file) : m_file(file) {}
        void run(const std::function<void(toMetadataIndex &)> &job)
        {
            if (!m_index)
                m_index.reset(new toMetadataIndex(m_file));
            job(*m_index);
        }
    private:
        QString m_file;
        std::unique_ptr<toMetadataIndex> m_index;
};

toMetadataIndexer &toMetadataIndexer::of(toConnection &connection)
{
    toMetadataIndexer *found = connection.findChild<toMetadataIndexer*>(QString(), Qt::FindDirectChildrenOnly);
    return found ? *found : *new toMetadataIndexer(connection);
}

toMetadataIndexer::toMetadataIndexer(toConnection &connection)
    : QObject(&connection)
    , m_connection(connection)
{
}

toMetadataIndexer::~toMetadataIndexer()
{
    ++m_generation;
    if (m_thread)
    {
        // what is being written is finished or, without its commit, given up with the file's connection
        m_writer->deleteLater();
        m_thread->quit();
        m_thread->wait();
    }
}

toMetadataIndex *toMetadataIndexer::index() const
{
    return m_index.get();
}

bool toMetadataIndexer::identified() const
{
    return !m_file.isEmpty();
}

bool toMetadataIndexer::busy() const
{
    return m_busy;
}

QString toMetadataIndexer::file() const
{
    return m_file;
}

QString toMetadataIndexer::database() const
{
    return m_database;
}

QString toMetadataIndexer::ownSchema() const
{
    // MySQL: the database of the connection, its name as it is
    if (m_connection.providerIs("QMYSQL"))
        return m_connection.database();
    // PostgreSQL: the schema the login works in, current_schema()
    if (m_connection.providerIs("QPSQL"))
        return m_connection.ownSchema();
    return m_connection.user().toUpper();
}

QString toMetadataIndexer::lastResult() const
{
    return m_lastResult;
}

QString toMetadataIndexer::settingsKey(const QString &name) const
{
    return "MetadataIndex/" + QFileInfo(m_file).completeBaseName() + "/" + name;
}

QStringList toMetadataIndexer::extraSchemas() const
{
    return identified() ? QSettings().value(settingsKey("schemas")).toStringList() : QStringList();
}

void toMetadataIndexer::setExtraSchemas(const QStringList &schemas)
{
    if (!identified())
        return;
    QStringList cleaned;
    for (const QString &schema : schemas)
        if (!schema.trimmed().isEmpty() && schema.trimmed() != ownSchema() && !cleaned.contains(schema.trimmed()))
            cleaned << schema.trimmed();
    QSettings().setValue(settingsKey("schemas"), cleaned);
}

bool toMetadataIndexer::neverAsk() const
{
    return identified() && QSettings().value(settingsKey("never")).toBool();
}

void toMetadataIndexer::setNeverAsk(bool never)
{
    if (identified())
        QSettings().setValue(settingsKey("never"), never);
}

void toMetadataIndexer::fetch(const toSQL &sql, const QStringList &binds, int width, std::function<void(bool, const Rows &)> done)
{
    const int generation = m_generation;
    try
    {
        toQueryParams params;
        for (const QString &bind : binds)
            params << bind;
        toEventQuery *query = new toEventQuery(this, m_connection, toSQL::sql(sql, m_connection), params, toEventQuery::READ_ALL);
        auto rows = std::make_shared<Rows>();
        auto row = std::make_shared<QStringList>();
        const auto read = [rows, row, width](toEventQuery *q)
        {
            while (q->hasMore())
            {
                const toQValue value = q->readValue();
                *row << (value.isNull() ? QString() : (QString) value);
                if (row->size() == width)
                {
                    *rows << *row;
                    row->clear();
                }
            }
        };
        const auto finish = [this, query, rows, done, generation](bool ok)
        {
            disconnect(query, nullptr, this, nullptr);
            query->deleteLater();
            if (generation == m_generation)
                done(ok, *rows);
        };
        connect(query, &toEventQuery::dataAvailable, this, read);
        connect(query, &toEventQuery::error, this, [finish](toEventQuery*, const toConnection::exception &)
        {
            finish(false);
        });
        connect(query, &toEventQuery::done, this, [read, finish](toEventQuery *q, unsigned long)
        {
            read(q);
            finish(true);
        });
        query->start();
    }
    catch (...)
    {
        done(false, Rows());
    }
}

void toMetadataIndexer::write(std::function<void(toMetadataIndex &)> job)
{
    if (!m_thread)
    {
        m_thread = new QThread(this);
        m_writer = new Writer(m_file);
        m_writer->moveToThread(m_thread);
        m_thread->start();
    }
    Writer *writer = m_writer;
    QMetaObject::invokeMethod(writer, [writer, job]()
    {
        writer->run(job);
    }, Qt::QueuedConnection);
}

void toMetadataIndexer::identify(std::function<void()> then)
{
    // MySQL: an index only with a database to be the user's own schema;
    // PostgreSQL: only with a schema to work in
    const bool supported = m_connection.providerIs("Oracle")
                           || ((m_connection.providerIs("QMYSQL") || m_connection.providerIs("QPSQL")) && !ownSchema().isEmpty());
    if (identified() || !supported)
    {
        if (identified())
            then();
        return;
    }
    const auto found = [this, then](const Rows &rows)
    {
        const QStringList row = rows.value(0);
        if (row.value(0).isEmpty())
            return; // not even its name: there will be no index for it
        m_database = row.value(0);
        const QString service = row.value(1).isEmpty() ? row.value(2) : row.value(1);
        const QString shared = toMetadataIndex::fileName(row.value(0), service, ownSchema());
        if (m_connection.providerIs("Oracle"))
            m_file = shared;    // the schema indexed is the login
        else
        {
            m_file = toMetadataIndex::fileName(row.value(0), service, ownSchema(), m_connection.user());
            // earlier versions kept one file for every login of the database
            for (const char *suffix : { "", "-wal", "-shm" })
                QFile::remove(shared + suffix);
        }
        m_identity = QStringList({ m_connection.provider(), row.value(0), service, ownSchema(), m_connection.user() }).join(QChar(0x1f));
        then();
    };
    fetch(SQLIdentity, QStringList(), 3, [this, found](bool ok, const Rows &rows)
    {
        if (ok && !rows.value(0).value(0).isEmpty())
            found(rows);
        else
            fetch(SQLIdentityOld, QStringList(), 3, [found](bool, const Rows &old)
            {
                found(old);
            });
    });
}

void toMetadataIndexer::start()
{
    identify([this]()
    {
        if (QFileInfo::exists(m_file))
        {
            m_index.reset(new toMetadataIndex(m_file));
            if (!m_index->belongsTo(m_identity))
            {
                // another identity's index under this name is not shown
                m_index->deleteFile();
                m_index.reset();
            }
        }
        if (m_index)
        {
            emit changed();
            refresh();
        }
        else if (!neverAsk())
            // not from within the answer of the query that led here
            QTimer::singleShot(0, this, &toMetadataIndexer::ask);
    });
}

void toMetadataIndexer::ask()
{
    QMessageBox box(QMessageBox::Question, tr("Local index"),
                    tr("Build a local index of this schema's structure (no data) to speed up completion and the assistant?"),
                    QMessageBox::NoButton, QApplication::activeWindow());
    box.setInformativeText(tr("It is read in the background from the data dictionary of %1 for the schema %2 and kept in a file on this computer. "
                              "You can rebuild or delete it under File, Local Index.").arg(m_connection.description(false), ownSchema()));
    QPushButton *yes = box.addButton(tr("Yes"), QMessageBox::AcceptRole);
    box.addButton(tr("Not now"), QMessageBox::RejectRole);
    QPushButton *never = box.addButton(tr("Never for this connection"), QMessageBox::DestructiveRole);
    box.setDefaultButton(yes);
    box.exec();
    if (box.clickedButton() == yes)
        build();
    else if (box.clickedButton() == never)
        setNeverAsk(true);
}

void toMetadataIndexer::build()
{
    run(true);
}

void toMetadataIndexer::refresh()
{
    run(false);
}

void toMetadataIndexer::run(bool full)
{
    if (m_busy)
    {
        m_again = true;
        return;
    }
    m_again = false;
    identify([this, full]()
    {
        if (m_busy)
        {
            m_again = true;
            return;
        }
        if (!m_index)
            m_index.reset(new toMetadataIndex(m_file));
        if (m_index->isOpen() && !m_index->belongsTo(m_identity))
        {
            // another identity's, or one that takes no name: replaced by a
            // new file, or not used at all
            const bool gone = m_index->deleteFile();
            m_index.reset(gone ? new toMetadataIndex(m_file) : nullptr);
            if (!m_index || !m_index->isOpen() || !m_index->belongsTo(m_identity))
            {
                m_index.reset();
                m_lastResult = tr("The index file %1 is not this login's and could not be replaced.").arg(m_file);
                emit finished(m_lastResult, false);
                return;
            }
        }
        if (!m_index->isOpen())
        {
            m_lastResult = tr("The index file %1 could not be opened.").arg(m_file);
            emit finished(m_lastResult, false);
            return;
        }
        m_busy = true;
        m_full = full;
        m_done = 0;
        m_total = 0;
        m_queue.clear();
        m_timer.start();

        const QStringList wanted = QStringList(ownSchema()) + extraSchemas();
        for (const QString &schema : m_index->schemas())
            if (!wanted.contains(schema))
            {
                ++m_total;
                m_queue << [this, schema]()
                {
                    const int generation = m_generation;
                    write([this, schema, generation](toMetadataIndex &index)
                    {
                        index.begin();
                        index.removeSchema(schema);
                        commitOrFail(index, schema, generation);
                    });
                    next();
                };
            }
        m_builtSchema = true;
        for (const QString &schema : wanted)
            if (full || !m_index->covers(schema))
                queueBuild(schema, false);
            else
            {
                queueRefresh(schema);
                m_builtSchema = false;
            }
        next();
    });
}

// One step: ask the database, hand the rows to the writer. "at" is where in
// the queue it goes; -1 for the end.
void toMetadataIndexer::queueStep(Step step, const QString &schema, const QString &object, const QString &what, qsizetype at)
{
    ++m_total;
    const Task task = [this, step, schema, object, what]()
    {
        emit progress(m_done, m_total, what);
        const Statement &statement = Statements[step];
        const bool one = !object.isEmpty() && statement.object;
        fetch(one ? *statement.object : *statement.schema, one ? QStringList { schema, object } : QStringList { schema },
              statement.width, [this, step, schema](bool ok, const Rows &rows)
        {
            if (!ok)
            {
                fail(tr("The data dictionary could not be read (%1 of %2).").arg(title(step), schema));
                return;
            }
            write([step, schema, rows](toMetadataIndex &index)
            {
                apply(index, step, schema, rows);
            });
            next();
        });
    };
    if (at < 0)
        m_queue << task;
    else
        m_queue.insert(at, task);
}

// A schema read whole: what was there of it is replaced in one transaction.
void toMetadataIndexer::queueBuild(const QString &schema, bool atFront)
{
    qsizetype at = atFront ? 0 : -1;
    const auto put = [this, &at](const Task &task)
    {
        ++m_total;
        if (at < 0)
            m_queue << task;
        else
            m_queue.insert(at++, task);
    };
    put([this, schema]()
    {
        write([schema](toMetadataIndex &index)
        {
            index.begin();
            index.removeSchema(schema);
        });
        next();
    });
    for (int step = 0; step < StepCount; ++step)
    {
        queueStep(Step(step), schema, QString(), tr("Indexing %1: %2").arg(schema, title(Step(step))), at);
        if (at >= 0)
            ++at;
    }
    put([this, schema]()
    {
        const int generation = m_generation;
        write([this, schema, generation](toMetadataIndex &index)
        {
            index.finishSchema(schema);
            commitOrFail(index, schema, generation);
        });
        next();
    });
}

// A schema that is indexed: its objects are read and compared with those of
// the index, and what has changed is read again.
void toMetadataIndexer::queueRefresh(const QString &schema)
{
    ++m_total;
    m_queue << [this, schema]()
    {
        emit progress(m_done, m_total, tr("Checking %1 for changes").arg(schema));
        fetch(SQLObjects, QStringList { schema }, Statements[Objects].width, [this, schema](bool ok, const Rows &objects)
        {
            if (!ok)
            {
                fail(tr("The data dictionary could not be read (%1 of %2).").arg(title(Objects), schema));
                return;
            }
            const Changes changes = compare(*m_index, schema, objects);
            if (changes.changed.size() + changes.dropped.size() > RefreshLimit)
            {
                queueBuild(schema, true);
                next();
                return;
            }

            // The tasks go to the front of the queue, in this order
            qsizetype at = 0;
            Rows changedRows;
            for (const QStringList &row : objects)
                if (changes.changed.contains(row.value(0)))
                    changedRows << row;
            ++m_total;
            m_queue.insert(at++, [this, schema, changes, changedRows]()
            {
                write([schema, changes, changedRows](toMetadataIndex &index)
                {
                    index.begin();
                    for (const QString &name : changes.dropped + changes.changed.keys())
                        index.removeObject(schema, name);
                    apply(index, Objects, schema, changedRows);
                    if (changes.indexes)
                        index.removeIndexes(schema);
                });
                next();
            });
            for (auto it = changes.changed.constBegin(); it != changes.changed.constEnd(); ++it)
                for (Step step : it.value())
                    if (step != Indexes || !changes.indexes)
                        queueStep(step, schema, it.key(), tr("Indexing %1: %2").arg(schema, it.key()), at++);
            if (changes.indexes)
                queueStep(Indexes, schema, QString(), tr("Indexing %1: %2").arg(schema, title(Indexes)), at++);
            // the statistics may be newer though nothing has changed
            if (changes.changed.isEmpty())
                queueStep(NumRows, schema, QString(), tr("Indexing %1: %2").arg(schema, title(NumRows)), at++);
            const bool search = !changes.none();
            ++m_total;
            m_queue.insert(at++, [this, schema, search]()
            {
                const int generation = m_generation;
                write([this, schema, search, generation](toMetadataIndex &index)
                {
                    if (search)
                        index.finishSchema(schema);
                    commitOrFail(index, schema, generation);
                });
                next();
            });
            next();
        });
    };
}

void toMetadataIndexer::next()
{
    if (!m_busy)
        return;
    if (m_queue.isEmpty())
    {
        end();
        return;
    }
    const Task task = m_queue.takeFirst();
    ++m_done;
    task();
}

// Runs on the writer thread; a failure ends the run on the indexer's thread.
void toMetadataIndexer::commitOrFail(toMetadataIndex &index, const QString &schema, int generation)
{
    if (index.commit())
        return;
    const QString why = index.failure();
    QMetaObject::invokeMethod(this, [this, schema, generation, why]()
    {
        if (generation == m_generation)
            fail(tr("The index of %1 could not be written to the file (%2).").arg(schema, why));
    }, Qt::QueuedConnection);
}

void toMetadataIndexer::fail(const QString &why)
{
    m_queue.clear();
    m_busy = false;
    ++m_generation;
    write([](toMetadataIndex &index)
    {
        index.rollback();
    });
    m_lastResult = why + " " + tr("The index is as it was.");
    emit progress(0, 0, QString());
    emit finished(m_lastResult, false);
}

// Everything is asked for; when the writer has caught up, say what was done.
void toMetadataIndexer::end()
{
    const int generation = m_generation;
    // a refresh that built every schema anew (an index emptied by a new
    // format) is a build too
    const bool full = m_full || m_builtSchema;
    const qint64 asked = m_timer.elapsed();
    write([this, generation, full, asked](toMetadataIndex &index)
    {
        index.compact();
        const qint64 size = index.fileSize();
        QMetaObject::invokeMethod(this, [this, generation, full, asked, size]()
        {
            if (generation != m_generation)
                return;
            m_busy = false;
            const QLocale locale;
            const QString seconds = locale.toString(m_timer.elapsed() / 1000.0, 'f', 1);
            int objects = 0;
            const QStringList schemas = m_index->schemas();
            for (const QString &schema : schemas)
                objects += m_index->objects(schema).size();
            m_lastResult = (full ? tr("Local index built in %1 s (%2 s reading the dictionary): %3, %4, %5.")
                            : tr("Local index checked in %1 s (%2 s reading the dictionary): %3, %4, %5."))
                           .arg(seconds, locale.toString(asked / 1000.0, 'f', 1), schemas.join(", "),
                                objects == 1 ? tr("1 object") : tr("%1 objects").arg(locale.toString(objects)), locale.formattedDataSize(size));
            // a build is a check too: "last checked" is never before "built"
            const QString when = QDateTime::currentDateTime().toString(Qt::ISODate);
            // an index first filled by a refresh, or older than the note, is built now
            if (full || m_index->note("built").isEmpty())
                m_index->setNote("built", when);
            m_index->setNote("checked", when);
            m_index->setNote("result", m_lastResult);
            emit progress(0, 0, QString());
            emit changed();
            emit finished(m_lastResult, true);
            // asked for while this one ran: what it read may be older than the change that asked
            if (m_again)
                QTimer::singleShot(0, this, &toMetadataIndexer::refresh);
        }, Qt::QueuedConnection);
    });
}

void toMetadataIndexer::remove()
{
    if (!identified())
        return;
    ++m_generation;
    m_queue.clear();
    m_busy = false;
    if (m_thread)
    {
        // the writer's connection to the file has to be closed before the file can go
        m_writer->deleteLater();
        m_thread->quit();
        m_thread->wait();
        delete m_thread;
        m_thread = nullptr;
        m_writer = nullptr;
    }
    if (!m_index)
        m_index.reset(new toMetadataIndex(m_file));
    m_index->deleteFile();
    m_index.reset();
    m_lastResult = tr("Local index deleted.");
    emit progress(0, 0, QString());
    emit changed();
    emit finished(m_lastResult, true);
}
