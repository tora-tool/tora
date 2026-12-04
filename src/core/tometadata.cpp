// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tometadata.h"

#include "core/toconnection.h"
#include "core/toeventquery.h"
#include "core/tocache.h"
#include "core/tometadataindexer.h"
#include "core/tosql.h"

#include <QtCore/QDir>

#include <memory>

Q_DECLARE_METATYPE(QList<toCompletionSchema::Routine>)
Q_DECLARE_METATYPE(QList<toCompletionSchema::ForeignKey>)
Q_DECLARE_METATYPE(QList<QStringList>)

static toSQL SQLColumns(
    "toMetadata:Columns",
    "select column_name,\n"
    "       data_type || case\n"
    "         when data_type in ('VARCHAR2', 'NVARCHAR2', 'CHAR', 'NCHAR')\n"
    "           then '(' || char_length || case char_used when 'C' then ' CHAR' end || ')'\n"
    "         when data_type = 'RAW' then '(' || data_length || ')'\n"
    "         when data_type = 'NUMBER' and data_precision is not null\n"
    "           then '(' || data_precision || case when data_scale > 0 then ',' || data_scale end || ')'\n"
    "       end\n"
    "  from sys.all_tab_columns\n"
    " where owner = :own<char[128],in> and table_name = :nam<char[128],in>\n"
    " order by column_id",
    "The columns of a table or view in their order, with their types as declared",
    "1101",
    "Oracle"
);

static toSQL SQLSynonym(
    "toMetadata:Synonym",
    "select table_owner, table_name from sys.all_synonyms\n"
    " where synonym_name = :nam<char[128],in> and owner in (:own<char[128],in>, 'PUBLIC')\n"
    " order by decode(owner, 'PUBLIC', 1, 0)",
    "What a synonym stands for, the schema's own before a public one",
    "1101",
    "Oracle"
);

// A row for each argument; a procedure without arguments has a row of nulls.
// Position 0 is what a function returns.
static toSQL SQLMembers(
    "toMetadata:Members",
    "select p.procedure_name, nvl(p.overload, '0'), a.position, a.argument_name, a.in_out, a.data_type, a.defaulted\n"
    "  from sys.all_procedures p\n"
    "  left join sys.all_arguments a\n"
    "    on a.owner = p.owner and a.package_name = p.object_name and a.object_name = p.procedure_name\n"
    "   and nvl(a.overload, '0') = nvl(p.overload, '0') and a.data_level = 0\n"
    " where p.owner = :own<char[128],in> and p.object_name = :pkg<char[128],in> and p.procedure_name is not null\n"
    " order by p.subprogram_id, a.position",
    "The procedures and functions of a package with their arguments",
    "1101",
    "Oracle"
);

static toSQL SQLRoutine(
    "toMetadata:Routine",
    "select p.object_name, '0', a.position, a.argument_name, a.in_out, a.data_type, a.defaulted\n"
    "  from sys.all_procedures p\n"
    "  left join sys.all_arguments a\n"
    "    on a.owner = p.owner and a.package_name is null and a.object_name = p.object_name and a.data_level = 0\n"
    " where p.owner = :own<char[128],in> and p.object_name = :nam<char[128],in> and p.procedure_name is null\n"
    "   and p.object_type in ('PROCEDURE', 'FUNCTION')\n"
    " order by a.position",
    "A procedure or function that is not in a package, with its arguments",
    "1101",
    "Oracle"
);

static toSQL SQLForeignKeys(
    "toMetadata:ForeignKeys",
    "select c.constraint_name, cc.column_name, r.owner, r.table_name, rc.column_name\n"
    "  from sys.all_constraints c\n"
    "  join sys.all_cons_columns cc on cc.owner = c.owner and cc.constraint_name = c.constraint_name\n"
    "  join sys.all_constraints r on r.owner = c.r_owner and r.constraint_name = c.r_constraint_name\n"
    "  join sys.all_cons_columns rc on rc.owner = r.owner and rc.constraint_name = r.constraint_name\n"
    "   and rc.position = cc.position\n"
    " where c.owner = :own<char[128],in> and c.table_name = :nam<char[128],in> and c.constraint_type = 'R'\n"
    " order by c.constraint_name, cc.position",
    "The foreign keys of a table: their columns and the columns they refer to",
    "1101",
    "Oracle"
);

static toSQL SQLPrimaryKey(
    "toMetadata:PrimaryKey",
    "select cc.column_name\n"
    "  from sys.all_constraints c\n"
    "  join sys.all_cons_columns cc on cc.owner = c.owner and cc.constraint_name = c.constraint_name\n"
    " where c.owner = :own<char[128],in> and c.table_name = :nam<char[128],in> and c.constraint_type = 'P'\n"
    " order by cc.position",
    "The columns of the primary key of a table",
    "1101",
    "Oracle"
);

// A primary key has a unique index, so the unique indexes are both
static toSQL SQLUniqueKeys(
    "toMetadata:UniqueKeys",
    "select i.index_name, c.column_name\n"
    "  from sys.all_indexes i\n"
    "  join sys.all_ind_columns c on c.index_owner = i.owner and c.index_name = i.index_name\n"
    " where i.table_owner = :own<char[128],in> and i.table_name = :nam<char[128],in> and i.uniqueness = 'UNIQUE'\n"
    " order by i.index_name, c.column_position",
    "The columns of the unique indexes of a table",
    "1101",
    "Oracle"
);

static toSQL SQLTableOwner(
    "toMetadata:TableOwner",
    "select owner from sys.all_tables where owner = :own<char[128],in> and table_name = :nam<char[128],in>",
    "Whether a table is in a schema",
    "1101",
    "Oracle"
);

// Column names that more than half of the tables of a schema have; none for a
// schema of fewer than ten tables, where "most" says little
static toSQL SQLCommonColumns(
    "toMetadata:CommonColumns",
    "select column_name\n"
    "  from (select c.column_name, count(*) n,\n"
    "               (select count(*) from sys.all_tables where owner = :own<char[128],in>) total\n"
    "          from sys.all_tab_columns c\n"
    "          join sys.all_tables t on t.owner = c.owner and t.table_name = c.table_name\n"
    "         where c.owner = :ow2<char[128],in>\n"
    "         group by c.column_name)\n"
    " where total >= 10 and n > total / 2",
    "The column names that most tables of a schema have",
    "1101",
    "Oracle"
);

// A mark that changes when the object does: the time of its last DDL, and of
// that of its indexes with their number, since an index made or dropped does
// not count as a change of its table.
static toSQL SQLChangeMark(
    "toMetadata:ChangeMark",
    "select to_char(max(o.last_ddl_time), 'YYYYMMDDHH24MISS') || '/' || count(*)\n"
    "  from sys.all_objects o\n"
    " where (o.owner = :own<char[128],in> and o.object_name = :nam<char[128],in>)\n"
    "    or (o.owner, o.object_name) in (select i.owner, i.index_name from sys.all_indexes i\n"
    "                                     where i.table_owner = :ow2<char[128],in> and i.table_name = :na2<char[128],in>)",
    "When an object and its indexes were last changed, and how many they are",
    "1101",
    "Oracle"
);

// MySQL: the same questions to information_schema. Names keep their case.
// Binds are filled in the order they stand in the text, and are written
// as MySQL's lexer reads them: one option, no ",in".
#define TO_MD_OWN ":own<char[128]>"
#define TO_MD_NAM ":nam<char[128]>"

static toSQL SQLColumnsMySQL(
    "toMetadata:Columns",
    "select column_name, column_type from information_schema.columns\n"
    " where table_schema = " TO_MD_OWN " and table_name = " TO_MD_NAM "\n"
    " order by ordinal_position",
    "", "0800", "QMYSQL");

// MySQL has no synonyms and no packages: no rows
static toSQL SQLSynonymMySQL(
    "toMetadata:Synonym",
    "select table_schema, table_name from information_schema.tables\n"
    " where 1 = 0 and table_name = " TO_MD_NAM " and table_schema = " TO_MD_OWN,
    "", "0800", "QMYSQL");

static toSQL SQLMembersMySQL(
    "toMetadata:Members",
    "select routine_name, '0', 0, null, null, null, 'N' from information_schema.routines\n"
    " where 1 = 0 and routine_schema = " TO_MD_OWN " and routine_name = :pkg<char[128]>",
    "", "0800", "QMYSQL");

// Position 0 is what a function returns. A procedure and a function may
// have one name: the kind tells them apart, as an overload does in Oracle.
static toSQL SQLRoutineMySQL(
    "toMetadata:Routine",
    "select r.routine_name, r.routine_type, p.ordinal_position, p.parameter_name,\n"
    "       case when p.ordinal_position = 0 then 'OUT' when p.parameter_mode = 'INOUT' then 'IN/OUT' else p.parameter_mode end,\n"
    "       upper(p.dtd_identifier), 'N'\n"
    "  from information_schema.routines r\n"
    "  left join information_schema.parameters p\n"
    "    on p.specific_schema = r.routine_schema and p.specific_name = r.specific_name\n"
    " where r.routine_schema = " TO_MD_OWN " and r.routine_name = " TO_MD_NAM "\n"
    " order by r.routine_type, p.ordinal_position",
    "", "0800", "QMYSQL");

static toSQL SQLForeignKeysMySQL(
    "toMetadata:ForeignKeys",
    "select constraint_name, column_name, referenced_table_schema, referenced_table_name, referenced_column_name\n"
    "  from information_schema.key_column_usage\n"
    " where table_schema = " TO_MD_OWN " and table_name = " TO_MD_NAM " and referenced_table_name is not null\n"
    " order by constraint_name, ordinal_position",
    "", "0800", "QMYSQL");

static toSQL SQLPrimaryKeyMySQL(
    "toMetadata:PrimaryKey",
    "select column_name from information_schema.key_column_usage\n"
    " where table_schema = " TO_MD_OWN " and table_name = " TO_MD_NAM " and constraint_name = 'PRIMARY'\n"
    " order by ordinal_position",
    "", "0800", "QMYSQL");

static toSQL SQLUniqueKeysMySQL(
    "toMetadata:UniqueKeys",
    "select index_name, column_name from information_schema.statistics\n"
    " where table_schema = " TO_MD_OWN " and table_name = " TO_MD_NAM " and non_unique = 0\n"
    " order by index_name, seq_in_index",
    "", "0800", "QMYSQL");

static toSQL SQLTableOwnerMySQL(
    "toMetadata:TableOwner",
    "select table_schema from information_schema.tables\n"
    " where table_schema = " TO_MD_OWN " and table_name = " TO_MD_NAM " and table_type = 'BASE TABLE'",
    "", "0800", "QMYSQL");

static toSQL SQLCommonColumnsMySQL(
    "toMetadata:CommonColumns",
    "select column_name\n"
    "  from (select c.column_name, count(*) n,\n"
    "               (select count(*) from information_schema.tables\n"
    "                 where table_schema = " TO_MD_OWN " and table_type = 'BASE TABLE') total\n"
    "          from information_schema.columns c\n"
    "          join information_schema.tables t\n"
    "            on t.table_schema = c.table_schema and t.table_name = c.table_name and t.table_type = 'BASE TABLE'\n"
    "         where c.table_schema = :ow2<char[128]>\n"
    "         group by c.column_name) x\n"
    " where total >= 10 and n > total / 2",
    "", "0800", "QMYSQL");

// MySQL keeps no time of the last ALTER TABLE: the mark is made of the
// table's columns and indexes
static toSQL SQLChangeMarkMySQL(
    "toMetadata:ChangeMark",
    "select concat(coalesce(date_format(t.create_time, '%Y%m%d%H%i%s'), ''), '/',\n"
    "              (select coalesce(sum(crc32(concat_ws('|', c.column_name, c.ordinal_position, c.column_type, c.is_nullable))), 0)\n"
    "                 from information_schema.columns c where c.table_schema = t.table_schema and c.table_name = t.table_name), '/',\n"
    "              (select coalesce(sum(crc32(concat_ws('|', s.index_name, s.seq_in_index, s.column_name, s.non_unique))), 0)\n"
    "                 from information_schema.statistics s where s.table_schema = t.table_schema and s.table_name = t.table_name))\n"
    "  from information_schema.tables t\n"
    " where t.table_schema = " TO_MD_OWN " and t.table_name = " TO_MD_NAM "\n"
    "   and t.table_schema = :ow2<char[128]> and t.table_name = :na2<char[128]>",
    "", "0800", "QMYSQL");

// PostgreSQL: the same questions to pg_catalog. Names are stored as
// given in quotes, folded to lower case otherwise. Binds are bound by
// name (no name twice) after the MySQL lexer has read them (no "::").
#define TO_MD_PG_OWN ":own<char[128]>"
#define TO_MD_PG_NAM ":nam<char[128]>"
#define TO_MD_PG_FROM "  from pg_class c join pg_namespace n on n.oid = c.relnamespace\n"
#define TO_MD_PG_WHERE " where n.nspname = " TO_MD_PG_OWN " and c.relname = " TO_MD_PG_NAM
#define TO_MD_PG_TABLE TO_MD_PG_FROM TO_MD_PG_WHERE

static toSQL SQLColumnsPg(
    "toMetadata:Columns",
    "select a.attname, format_type(a.atttypid, a.atttypmod)\n"
    TO_MD_PG_FROM
    "  join pg_attribute a on a.attrelid = c.oid and a.attnum > 0 and not a.attisdropped\n"
    TO_MD_PG_WHERE " and c.relkind in ('r', 'p', 'v', 'm', 'f')\n"
    " order by a.attnum",
    "", "1100", "QPSQL");

// PostgreSQL has no synonyms and no packages: no rows
static toSQL SQLSynonymPg(
    "toMetadata:Synonym",
    "select n.nspname, c.relname" TO_MD_PG_TABLE " and 1 = 0",
    "", "1100", "QPSQL");

static toSQL SQLMembersPg(
    "toMetadata:Members",
    "select p.proname, '0', 0, null, null, null, 'N' from pg_proc p join pg_namespace n on n.oid = p.pronamespace\n"
    " where 1 = 0 and n.nspname = " TO_MD_PG_OWN " and p.proname = :pkg<char[128]>",
    "", "1100", "QPSQL");

// A row for each argument of each overload, the overload told by its oid;
// position 0 is what a function returns
static toSQL SQLRoutinePg(
    "toMetadata:Routine",
    "with p as (select p.* from pg_proc p join pg_namespace n on n.oid = p.pronamespace\n"
    "            where n.nspname = " TO_MD_PG_OWN " and p.proname = " TO_MD_PG_NAM " and p.prokind in ('f', 'p')),\n"
    "     a as (select p.oid, a.t, a.m, a.nm, a.n,\n"
    "                  sum(case when coalesce(a.m, 'i') in ('i', 'b', 'v') then 1 else 0 end) over (partition by p.oid order by a.n) as k\n"
    "             from p left join lateral unnest(coalesce(p.proallargtypes, cast(p.proargtypes as oid[])), p.proargmodes, p.proargnames)\n"
    "                  with ordinality as a(t, m, nm, n) on true)\n"
    "select p.proname, cast(p.oid as text), a.n, coalesce(nullif(a.nm, ''), '$' || a.n),\n"
    "       case coalesce(a.m, 'i') when 'o' then 'OUT' when 'b' then 'IN/OUT' else 'IN' end,\n"
    "       format_type(a.t, null),\n"
    "       case when coalesce(a.m, 'i') in ('i', 'b', 'v') and a.k > p.pronargs - p.pronargdefaults then 'Y' else 'N' end\n"
    "  from p join a on a.oid = p.oid\n"
    " where coalesce(a.m, 'i') <> 't'\n"
    "union all\n"
    "select p.proname, cast(p.oid as text), 0, null, 'OUT', pg_get_function_result(p.oid), 'N'\n"
    "  from p where p.prokind = 'f'\n"
    " order by 2, 3",
    "", "1100", "QPSQL");

static toSQL SQLForeignKeysPg(
    "toMetadata:ForeignKeys",
    "select k.conname, a.attname, rn.nspname, r.relname, ra.attname\n"
    TO_MD_PG_FROM
    "  join pg_constraint k on k.conrelid = c.oid and k.contype = 'f'\n"
    "  join pg_class r on r.oid = k.confrelid join pg_namespace rn on rn.oid = r.relnamespace\n"
    "  cross join lateral unnest(k.conkey, k.confkey) with ordinality as u(attnum, refnum, position)\n"
    "  join pg_attribute a on a.attrelid = c.oid and a.attnum = u.attnum\n"
    "  join pg_attribute ra on ra.attrelid = r.oid and ra.attnum = u.refnum\n"
    TO_MD_PG_WHERE "\n"
    " order by k.conname, u.position",
    "", "1100", "QPSQL");

static toSQL SQLPrimaryKeyPg(
    "toMetadata:PrimaryKey",
    "select a.attname\n"
    TO_MD_PG_FROM
    "  join pg_constraint k on k.conrelid = c.oid and k.contype = 'p'\n"
    "  cross join lateral unnest(k.conkey) with ordinality as u(attnum, position)\n"
    "  join pg_attribute a on a.attrelid = c.oid and a.attnum = u.attnum\n"
    TO_MD_PG_WHERE "\n"
    " order by u.position",
    "", "1100", "QPSQL");

// the key columns of the unique indexes; one on an expression has no column to offer
static toSQL SQLUniqueKeysPg(
    "toMetadata:UniqueKeys",
    "select x.relname, a.attname\n"
    TO_MD_PG_FROM
    "  join pg_index i on i.indrelid = c.oid and i.indisunique and i.indexprs is null\n"
    "  join pg_class x on x.oid = i.indexrelid\n"
    "  cross join lateral unnest(i.indkey) with ordinality as u(attnum, position)\n"
    "  join pg_attribute a on a.attrelid = c.oid and a.attnum = u.attnum\n"
    TO_MD_PG_WHERE " and u.position <= i.indnkeyatts\n"
    " order by x.relname, u.position",
    "", "1100", "QPSQL");

static toSQL SQLTableOwnerPg(
    "toMetadata:TableOwner",
    "select n.nspname" TO_MD_PG_TABLE " and c.relkind in ('r', 'p', 'f')",
    "", "1100", "QPSQL");

static toSQL SQLCommonColumnsPg(
    "toMetadata:CommonColumns",
    "select column_name\n"
    "  from (select a.attname as column_name, count(*) as n,\n"
    "               (select count(*) from pg_class t join pg_namespace tn on tn.oid = t.relnamespace\n"
    "                 where tn.nspname = " TO_MD_PG_OWN " and t.relkind in ('r', 'p')) as total\n"
    "          from pg_class c join pg_namespace n on n.oid = c.relnamespace\n"
    "          join pg_attribute a on a.attrelid = c.oid and a.attnum > 0 and not a.attisdropped\n"
    "         where n.nspname = :ow2<char[128]> and c.relkind in ('r', 'p')\n"
    "         group by a.attname) x\n"
    " where total >= 10 and n > total / 2",
    "", "1100", "QPSQL");

// No time of the last change: the mark is made of the table's columns,
// indexes and constraints
static toSQL SQLChangeMarkPg(
    "toMetadata:ChangeMark",
    "select md5(concat_ws('/',\n"
    "           (select string_agg(a.attname || ' ' || format_type(a.atttypid, a.atttypmod) || ' ' || a.attnotnull, ',' order by a.attnum)\n"
    "              from pg_attribute a where a.attrelid = c.oid and a.attnum > 0 and not a.attisdropped),\n"
    "           (select string_agg(pg_get_indexdef(i.indexrelid), ',' order by i.indexrelid) from pg_index i where i.indrelid = c.oid),\n"
    "           (select string_agg(k.conname || ' ' || pg_get_constraintdef(k.oid), ',' order by k.conname)\n"
    "              from pg_constraint k where k.conrelid = c.oid)))\n"
    TO_MD_PG_TABLE "\n"
    "   and n.nspname = :ow2<char[128]> and c.relname = :na2<char[128]>",
    "", "1100", "QPSQL");

namespace
{
    // What is known is checked against the database again after this long
    const int RecheckSeconds = 600;
}

toMetadata &toMetadata::of(toConnection &connection)
{
    toMetadata *found = connection.findChild<toMetadata*>(QString(), Qt::FindDirectChildrenOnly);
    return found ? *found : *new toMetadata(connection);
}

toMetadata::toMetadata(toConnection &connection)
    : QObject(&connection)
    , m_connection(connection)
{
}

bool toMetadata::supported() const
{
    return m_connection.providerIs("Oracle") || m_connection.providerIs("QMYSQL") || m_connection.providerIs("QPSQL");
}

void toMetadata::forget()
{
    m_entries.clear();
    ++m_generation;
}

void toMetadata::fetch(const toSQL &sql, const toQueryParams &params, int width, std::function<void(const Rows &)> done)
{
    const int generation = m_generation;
    try
    {
        toEventQuery *query = new toEventQuery(this, m_connection, toSQL::sql(sql, m_connection), params, toEventQuery::READ_ALL);
        auto values = std::make_shared<QList<toQValue> >();
        const auto finish = [this, query, values, width, done, generation](bool failed)
        {
            disconnect(query, nullptr, this, nullptr);
            query->deleteLater();
            if (generation != m_generation)
                return; // forgotten meanwhile
            Rows rows;
            if (!failed)
                for (qsizetype i = 0; i + width <= values->size(); i += width)
                    rows << values->mid(i, width);
            done(rows);
        };
        connect(query, &toEventQuery::dataAvailable, this, [values](toEventQuery *q)
        {
            while (q->hasMore())
                values->append(q->readValue());
        });
        connect(query, &toEventQuery::error, this, [finish](toEventQuery*, const toConnection::exception &)
        {
            // not allowed to read the dictionary, or the connection is gone: nothing is known
            finish(true);
        });
        connect(query, &toEventQuery::done, this, [values, finish](toEventQuery *q, unsigned long)
        {
            while (q->hasMore())
                values->append(q->readValue());
            finish(false);
        });
        query->start();
    }
    catch (...)
    {
        done(Rows());
    }
}

void toMetadata::fetchFollowingSynonym(const QString &schema, const QString &name, const Ask &ask, const Found &done)
{
    ask(schema, name, [this, schema, name, ask, done](const Rows &rows)
    {
        if (!rows.isEmpty())
        {
            done(schema, name, rows);
            return;
        }
        fetch(SQLSynonym, toQueryParams() << name << schema, 2, [schema, name, ask, done](const Rows &target)
        {
            if (target.isEmpty())
            {
                done(schema, name, Rows());
                return;
            }
            const QString owner = (QString) target[0][0], object = (QString) target[0][1];
            ask(owner, object, [owner, object, done](const Rows &rows)
            {
                done(owner, object, rows);
            });
        });
    });
}

void toMetadata::changeMark(const QString &owner, const QString &object, std::function<void(const QString &)> done)
{
    fetch(SQLChangeMark, toQueryParams() << owner << object << owner << object, 1, [done](const Rows &rows)
    {
        done(rows.isEmpty() ? QString() : (QString) rows[0][0]);
    });
}

// The state of an entry, starting what it takes to make it Ready:
// - known in this run: Ready; if it was last checked long ago, it is checked
//   again in the background and read anew if the object has changed;
// - else read.
toMetadata::State toMetadata::ensure(const QString &key, const std::function<void()> &load)
{
    const QDateTime now = QDateTime::currentDateTime();
    auto known = m_entries.find(key);
    if (known != m_entries.end())
    {
        Entry &entry = known.value();
        if (entry.ready && !entry.checking && !entry.changeMark.isEmpty() && entry.checkedAt.secsTo(now) > RecheckSeconds)
        {
            entry.checking = true;
            const QString was = entry.changeMark;
            changeMark(entry.owner, entry.object, [this, key, was, load](const QString &mark)
            {
                auto checked = m_entries.find(key);
                if (checked == m_entries.end())
                    return;
                checked->checking = false;
                checked->checkedAt = QDateTime::currentDateTime();
                if (!mark.isEmpty() && mark != was)
                    load(); // the old value stays until the new one arrives
            });
        }
        return entry.ready ? Ready : Loading;
    }

    Entry &entry = m_entries[key];
    entry.load = load;
    load();
    return Loading;
}

// An entry has been read: it is Ready. The change mark of its object is
// asked for, to check against later.
void toMetadata::loaded(const QString &key, const QVariant &value, const QString &owner, const QString &object)
{
    Entry &entry = m_entries[key];
    entry.ready = true;
    entry.value = value;
    entry.owner = owner;
    entry.object = object;
    entry.checkedAt = QDateTime::currentDateTime();
    emit arrived();

    if (key.startsWith('M'))
        return; // the common columns of a schema: no object to watch
    changeMark(owner, object, [this, key](const QString &mark)
    {
        auto known = m_entries.find(key);
        if (known != m_entries.end() && !mark.isEmpty())
            known->changeMark = mark;
    });
}

// The local index, if it holds the object; then owner and name are where it
// is, a synonym followed. Null if the schema is not indexed, or the name is
// not in it (a public synonym, say): then the database is asked.
const toMetadataIndex *toMetadata::indexed(const QString &schema, const QString &object, QString &owner, QString &name) const
{
    const toMetadataIndexer *indexer = m_connection.findChild<toMetadataIndexer*>(QString(), Qt::FindDirectChildrenOnly);
    const toMetadataIndex *index = indexer ? indexer->index() : nullptr;
    if (!index || !index->covers(schema))
        return nullptr;
    for (const toMetadataIndex::Object &found : index->object(schema, object))
        if (found.type != "SYNONYM")
        {
            owner = schema;
            name = object;
            return index;
        }
    toMetadataIndex::Synonym synonym;
    if (index->synonym(schema, object, synonym) && synonym.dbLink.isEmpty() && index->covers(synonym.targetSchema)
            && !index->object(synonym.targetSchema, synonym.targetName).isEmpty())
    {
        owner = synonym.targetSchema;
        name = synonym.targetName;
        return index;
    }
    return nullptr;
}

toMetadata::State toMetadata::columns(const QString &schema, const QString &object, QStringList &columns)
{
    columns.clear();
    if (!supported())
        return Ready;
    QString owner, name;
    if (const toMetadataIndex *index = indexed(schema, object, owner, name))
    {
        for (const toMetadataIndex::Column &column : index->columns(owner, name))
            columns << column.name;
        return Ready;
    }
    const QString key = "C:" + schema + "." + object;
    const State state = ensure(key, [this, key, schema, object]
    {
        fetchFollowingSynonym(schema, object,
                              [this](const QString &owner, const QString &name, std::function<void(const Rows &)> then)
        {
            fetch(SQLColumns, toQueryParams() << owner << name, 2, then);
        },
        [this, key](const QString &owner, const QString &name, const Rows &rows)
        {
            // each column as its name, a tab and its type
            QStringList named;
            for (const QList<toQValue> &row : rows)
                named << (QString) row[0] + "\t" + (QString) row[1];
            loaded(key, named, owner, name);
        });
    });
    for (const QString &named : m_entries.value(key).value.toStringList())
        columns << named.section('\t', 0, 0);
    return state;
}

toMetadata::State toMetadata::columnTypes(const QString &schema, const QString &object, QStringList &types)
{
    types.clear();
    QString owner, name;
    if (const toMetadataIndex *index = indexed(schema, object, owner, name))
    {
        for (const toMetadataIndex::Column &column : index->columns(owner, name))
            types << column.type;
        return Ready;
    }
    // read with the columns
    QStringList names;
    const State state = columns(schema, object, names);
    types.clear();
    for (const QString &named : m_entries.value("C:" + schema + "." + object).value.toStringList())
        types << named.section('\t', 1);
    return state;
}

toMetadata::State toMetadata::primaryKey(const QString &schema, const QString &table, QStringList &columns)
{
    columns.clear();
    if (!supported())
        return Ready;
    QString owner, name;
    if (const toMetadataIndex *index = indexed(schema, table, owner, name))
    {
        for (const toMetadataIndex::Constraint &constraint : index->constraints(owner, name))
            if (constraint.type == 'P')
                columns = constraint.columns;
        return Ready;
    }
    const QString key = "P:" + schema + "." + table;
    const State state = ensure(key, [this, key, schema, table]
    {
        fetchFollowingSynonym(schema, table,
                              [this](const QString &owner, const QString &name, std::function<void(const Rows &)> then)
        {
            fetch(SQLTableOwner, toQueryParams() << owner << name, 1, then);
        },
        [this, key](const QString &owner, const QString &name, const Rows &there)
        {
            if (there.isEmpty())
            {
                loaded(key, QStringList(), owner, name);
                return;
            }
            fetch(SQLPrimaryKey, toQueryParams() << owner << name, 1, [this, key, owner, name](const Rows &rows)
            {
                QStringList found;
                for (const QList<toQValue> &row : rows)
                    found << (QString) row[0];
                loaded(key, found, owner, name);
            });
        });
    });
    columns = m_entries.value(key).value.toStringList();
    return state;
}

toMetadata::State toMetadata::routines(const QString &schema, const QString &package, const QString &name, QList<Routine> &routines)
{
    routines.clear();
    if (!supported())
        return Ready;
    {
        QString owner, object;
        if (const toMetadataIndex *index = indexed(schema, package.isEmpty() ? name : package, owner, object))
        {
            routines = package.isEmpty() ? index->routines(owner, QString(), object) : index->routines(owner, object, name);
            return Ready;
        }
    }
    // a package is read whole, whatever name is asked for
    const bool standsAlone = package.isEmpty();
    const QString key = "R:" + schema + "." + package + "." + (standsAlone ? name : QString());
    const State state = ensure(key, [this, key, schema, package, name, standsAlone]
    {
        fetchFollowingSynonym(schema, standsAlone ? name : package,
                              [this, standsAlone](const QString &owner, const QString &object, std::function<void(const Rows &)> then)
        {
            fetch(standsAlone ? SQLRoutine : SQLMembers, toQueryParams() << owner << object, 7, then);
        },
        [this, key](const QString &owner, const QString &object, const Rows &rows)
        {
            QList<Routine> found;
            QString last;
            for (const QList<toQValue> &row : rows)
            {
                const QString routine = (QString) row[0], overload = (QString) row[1];
                if (found.isEmpty() || routine + "/" + overload != last)
                {
                    found << Routine();
                    found.last().name = routine;
                    last = routine + "/" + overload;
                }
                if (row[5].isNull())
                    continue; // no arguments
                if (row[3].isNull())
                    found.last().returns = (QString) row[5];
                else
                {
                    Parameter parameter;
                    parameter.name = (QString) row[3];
                    parameter.mode = ((QString) row[4]).replace('/', ' ');
                    parameter.type = (QString) row[5];
                    parameter.hasDefault = ((QString) row[6]).startsWith('Y');
                    found.last().parameters << parameter;
                }
            }
            loaded(key, QVariant::fromValue(found), owner, object);
        });
    });
    for (const Routine &routine : m_entries.value(key).value.value<QList<Routine> >())
        if (standsAlone || name.isEmpty() || routine.name == name)
            routines << routine;
    return state;
}

toMetadata::State toMetadata::foreignKeys(const QString &schema, const QString &table, QList<ForeignKey> &keys)
{
    keys.clear();
    if (!supported())
        return Ready;
    QString owner, name;
    if (const toMetadataIndex *index = indexed(schema, table, owner, name))
    {
        for (const toMetadataIndex::Constraint &constraint : index->constraints(owner, name))
            if (constraint.type == 'R')
            {
                ForeignKey key;
                key.columns = constraint.columns;
                key.schema = constraint.refSchema;
                key.table = constraint.refTable;
                key.referenced = constraint.refColumns;
                keys << key;
            }
        return Ready;
    }
    const QString key = "F:" + schema + "." + table;
    const State state = ensure(key, [this, key, schema, table]
    {
        fetchFollowingSynonym(schema, table,
                              [this](const QString &owner, const QString &name, std::function<void(const Rows &)> then)
        {
            // the table has to be there for a synonym not to be looked for; its keys come after
            fetch(SQLTableOwner, toQueryParams() << owner << name, 1, then);
        },
        [this, key](const QString &owner, const QString &name, const Rows &there)
        {
            if (there.isEmpty())
            {
                loaded(key, QVariant::fromValue(QList<ForeignKey>()), owner, name);
                return;
            }
            fetch(SQLForeignKeys, toQueryParams() << owner << name, 5, [this, key, owner, name](const Rows &rows)
            {
                QList<ForeignKey> found;
                QString last;
                for (const QList<toQValue> &row : rows)
                {
                    const QString constraint = (QString) row[0];
                    if (found.isEmpty() || constraint != last)
                    {
                        found << ForeignKey();
                        found.last().schema = (QString) row[2];
                        found.last().table = (QString) row[3];
                        last = constraint;
                    }
                    found.last().columns << (QString) row[1];
                    found.last().referenced << (QString) row[4];
                }
                loaded(key, QVariant::fromValue(found), owner, name);
            });
        });
    });
    keys = m_entries.value(key).value.value<QList<ForeignKey> >();
    return state;
}

toMetadata::State toMetadata::uniqueKeys(const QString &schema, const QString &table, QList<QStringList> &keys)
{
    keys.clear();
    if (!supported())
        return Ready;
    QString owner, name;
    if (const toMetadataIndex *index = indexed(schema, table, owner, name))
    {
        for (const toMetadataIndex::Index &unique : index->indexes(owner, name))
            if (unique.unique)
                keys << unique.columns;
        return Ready;
    }
    const QString key = "U:" + schema + "." + table;
    const State state = ensure(key, [this, key, schema, table]
    {
        fetchFollowingSynonym(schema, table,
                              [this](const QString &owner, const QString &name, std::function<void(const Rows &)> then)
        {
            fetch(SQLUniqueKeys, toQueryParams() << owner << name, 2, then);
        },
        [this, key](const QString &owner, const QString &name, const Rows &rows)
        {
            QList<QStringList> found;
            QString last;
            for (const QList<toQValue> &row : rows)
            {
                const QString index = (QString) row[0];
                if (found.isEmpty() || index != last)
                {
                    found << QStringList();
                    last = index;
                }
                found.last() << (QString) row[1];
            }
            loaded(key, QVariant::fromValue(found), owner, name);
        });
    });
    keys = m_entries.value(key).value.value<QList<QStringList> >();
    return state;
}

toMetadata::State toMetadata::commonColumns(const QString &schema, const QString &table, QStringList &columns)
{
    columns.clear();
    if (!supported())
        return Ready;
    QString owner, name;
    if (const toMetadataIndex *index = indexed(schema, table, owner, name))
    {
        columns = index->commonColumns(owner);
        return Ready;
    }
    const QString key = "M:" + schema + "." + table;
    const State state = ensure(key, [this, key, schema, table]
    {
        // the schema the table is really in, then that schema's common columns, read once for the schema
        fetchFollowingSynonym(schema, table,
                              [this](const QString &owner, const QString &name, std::function<void(const Rows &)> then)
        {
            fetch(SQLTableOwner, toQueryParams() << owner << name, 1, then);
        },
        [this, key](const QString &, const QString &, const Rows &rows)
        {
            if (rows.isEmpty())
            {
                loaded(key, QStringList(), QString(), QString());
                return;
            }
            const QString owner = (QString) rows[0][0];
            const QString ownerKey = "S:" + owner;
            const auto known = m_entries.constFind(ownerKey);
            if (known != m_entries.constEnd() && known->ready)
            {
                loaded(key, known->value, QString(), QString());
                return;
            }
            fetch(SQLCommonColumns, toQueryParams() << owner << owner, 1, [this, key, ownerKey](const Rows &names)
            {
                QStringList common;
                for (const QList<toQValue> &row : names)
                    common << (QString) row[0];
                Entry &ownerEntry = m_entries[ownerKey];
                ownerEntry.ready = true;
                ownerEntry.value = common;
                loaded(key, common, QString(), QString());
            });
        });
    });
    columns = m_entries.value(key).value.toStringList();
    return state;
}
