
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

#include "core/tometadata.h"

#include "core/toconnection.h"
#include "core/toeventquery.h"
#include "core/tosql.h"

#include <memory>

Q_DECLARE_METATYPE(QList<toCompletionSchema::Routine>)
Q_DECLARE_METATYPE(QList<toCompletionSchema::ForeignKey>)
Q_DECLARE_METATYPE(QList<QStringList>)

static toSQL SQLColumns(
    "toMetadata:Columns",
    "select column_name from sys.all_tab_columns\n"
    " where owner = :own<char[128],in> and table_name = :nam<char[128],in>\n"
    " order by column_id",
    "The columns of a table or view in their order",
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
    return m_connection.providerIs("Oracle");
}

void toMetadata::forget()
{
    m_entries.clear();
    ++m_generation;
}

void toMetadata::store(const QString &key, const QVariant &value)
{
    Entry &entry = m_entries[key];
    entry.ready = true;
    entry.value = value;
    emit arrived();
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

void toMetadata::fetchFollowingSynonym(const QString &schema, const QString &name,
                                       std::function<void(const QString &, const QString &, std::function<void(const Rows &)>)> ask,
                                       std::function<void(const Rows &)> done)
{
    ask(schema, name, [this, schema, name, ask, done](const Rows &rows)
    {
        if (!rows.isEmpty())
        {
            done(rows);
            return;
        }
        fetch(SQLSynonym, toQueryParams() << name << schema, 2, [ask, done](const Rows &target)
        {
            if (target.isEmpty())
                done(Rows());
            else
                ask((QString) target[0][0], (QString) target[0][1], done);
        });
    });
}

toMetadata::State toMetadata::columns(const QString &schema, const QString &object, QStringList &columns)
{
    columns.clear();
    if (!supported())
        return Ready;
    const QString key = "C:" + schema + "." + object;
    const auto entry = m_entries.constFind(key);
    if (entry != m_entries.constEnd())
    {
        columns = entry->value.toStringList();
        return entry->ready ? Ready : Loading;
    }
    m_entries.insert(key, Entry());
    fetchFollowingSynonym(schema, object,
                          [this](const QString &owner, const QString &name, std::function<void(const Rows &)> then)
    {
        fetch(SQLColumns, toQueryParams() << owner << name, 1, then);
    },
    [this, key](const Rows &rows)
    {
        QStringList names;
        for (const QList<toQValue> &row : rows)
            names << (QString) row[0];
        store(key, names);
    });
    return Loading;
}

toMetadata::State toMetadata::routines(const QString &schema, const QString &package, const QString &name, QList<Routine> &routines)
{
    routines.clear();
    if (!supported())
        return Ready;
    // a package is read whole, whatever name is asked for
    const QString key = "R:" + schema + "." + package + "." + (package.isEmpty() ? name : QString());
    const auto entry = m_entries.constFind(key);
    if (entry != m_entries.constEnd())
    {
        for (const Routine &routine : entry->value.value<QList<Routine> >())
            if (package.isEmpty() || name.isEmpty() || routine.name == name)
                routines << routine;
        return entry->ready ? Ready : Loading;
    }
    m_entries.insert(key, Entry());
    const bool standsAlone = package.isEmpty();
    fetchFollowingSynonym(schema, standsAlone ? name : package,
                          [this, standsAlone](const QString &owner, const QString &object, std::function<void(const Rows &)> then)
    {
        fetch(standsAlone ? SQLRoutine : SQLMembers, toQueryParams() << owner << object, 7, then);
    },
    [this, key](const Rows &rows)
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
        store(key, QVariant::fromValue(found));
    });
    return Loading;
}

toMetadata::State toMetadata::foreignKeys(const QString &schema, const QString &table, QList<ForeignKey> &keys)
{
    keys.clear();
    if (!supported())
        return Ready;
    const QString key = "F:" + schema + "." + table;
    const auto entry = m_entries.constFind(key);
    if (entry != m_entries.constEnd())
    {
        keys = entry->value.value<QList<ForeignKey> >();
        return entry->ready ? Ready : Loading;
    }
    m_entries.insert(key, Entry());
    fetch(SQLForeignKeys, toQueryParams() << schema << table, 5, [this, key](const Rows &rows)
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
        store(key, QVariant::fromValue(found));
    });
    return Loading;
}

toMetadata::State toMetadata::uniqueKeys(const QString &schema, const QString &table, QList<QStringList> &keys)
{
    keys.clear();
    if (!supported())
        return Ready;
    const QString key = "U:" + schema + "." + table;
    const auto entry = m_entries.constFind(key);
    if (entry != m_entries.constEnd())
    {
        keys = entry->value.value<QList<QStringList> >();
        return entry->ready ? Ready : Loading;
    }
    m_entries.insert(key, Entry());
    fetchFollowingSynonym(schema, table,
                          [this](const QString &owner, const QString &name, std::function<void(const Rows &)> then)
    {
        fetch(SQLUniqueKeys, toQueryParams() << owner << name, 2, then);
    },
    [this, key](const Rows &rows)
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
        store(key, QVariant::fromValue(found));
    });
    return Loading;
}

toMetadata::State toMetadata::commonColumns(const QString &schema, const QString &table, QStringList &columns)
{
    columns.clear();
    if (!supported())
        return Ready;
    const QString key = "M:" + schema + "." + table;
    const auto entry = m_entries.constFind(key);
    if (entry != m_entries.constEnd())
    {
        columns = entry->value.toStringList();
        return entry->ready ? Ready : Loading;
    }
    m_entries.insert(key, Entry());
    // the schema the table is really in, then that schema's common columns, read once for the schema
    fetchFollowingSynonym(schema, table,
                          [this](const QString &owner, const QString &name, std::function<void(const Rows &)> then)
    {
        fetch(SQLTableOwner, toQueryParams() << owner << name, 1, then);
    },
    [this, key](const Rows &rows)
    {
        if (rows.isEmpty())
        {
            store(key, QStringList());
            return;
        }
        const QString owner = (QString) rows[0][0];
        const QString ownerKey = "MS:" + owner;
        const auto known = m_entries.constFind(ownerKey);
        if (known != m_entries.constEnd() && known->ready)
        {
            store(key, known->value);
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
            store(key, common);
        });
    });
    return Loading;
}
