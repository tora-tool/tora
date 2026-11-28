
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
#include "core/tocache.h"
#include "core/tometadatastore.h"
#include "core/tosql.h"

#include <QtCore/QDir>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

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

namespace
{
    // What is known is checked against the database again after this long
    const int RecheckSeconds = 600;
    // What has no object to check, the common columns of a schema, is read again after this long
    const int ExpireSeconds = 24 * 3600;

    QJsonArray jsonList(const QStringList &list)
    {
        return QJsonArray::fromStringList(list);
    }

    QStringList listJson(const QJsonValue &value)
    {
        QStringList list;
        for (const QJsonValue &item : value.toArray())
            list << item.toString();
        return list;
    }

    // The kind of an entry is the first letter of its key
    QByteArray toJson(QChar kind, const QVariant &value)
    {
        QJsonArray array;
        if (kind == 'C' || kind == 'M' || kind == 'P')
            array = jsonList(value.toStringList());
        else if (kind == 'U')
            for (const QStringList &key : value.value<QList<QStringList> >())
                array << jsonList(key);
        else if (kind == 'F')
            for (const toCompletionSchema::ForeignKey &key : value.value<QList<toCompletionSchema::ForeignKey> >())
                array << QJsonObject { { "columns", jsonList(key.columns) }, { "schema", key.schema }, { "table", key.table },
                                       { "referenced", jsonList(key.referenced) } };
        else if (kind == 'R')
            for (const toCompletionSchema::Routine &routine : value.value<QList<toCompletionSchema::Routine> >())
            {
                QJsonArray parameters;
                for (const toCompletionSchema::Parameter &parameter : routine.parameters)
                    parameters << QJsonObject { { "name", parameter.name }, { "mode", parameter.mode }, { "type", parameter.type },
                                                { "default", parameter.hasDefault } };
                array << QJsonObject { { "name", routine.name }, { "returns", routine.returns }, { "parameters", parameters } };
            }
        return QJsonDocument(array).toJson(QJsonDocument::Compact);
    }

    QVariant fromJson(QChar kind, const QByteArray &json)
    {
        const QJsonArray array = QJsonDocument::fromJson(json).array();
        if (kind == 'C' || kind == 'M' || kind == 'P')
            return listJson(array);
        if (kind == 'U')
        {
            QList<QStringList> keys;
            for (const QJsonValue &key : array)
                keys << listJson(key);
            return QVariant::fromValue(keys);
        }
        if (kind == 'F')
        {
            QList<toCompletionSchema::ForeignKey> keys;
            for (const QJsonValue &item : array)
            {
                const QJsonObject object = item.toObject();
                toCompletionSchema::ForeignKey key;
                key.columns = listJson(object["columns"]);
                key.schema = object["schema"].toString();
                key.table = object["table"].toString();
                key.referenced = listJson(object["referenced"]);
                keys << key;
            }
            return QVariant::fromValue(keys);
        }
        QList<toCompletionSchema::Routine> routines;
        for (const QJsonValue &item : array)
        {
            const QJsonObject object = item.toObject();
            toCompletionSchema::Routine routine;
            routine.name = object["name"].toString();
            routine.returns = object["returns"].toString();
            for (const QJsonValue &each : object["parameters"].toArray())
            {
                const QJsonObject p = each.toObject();
                toCompletionSchema::Parameter parameter;
                parameter.name = p["name"].toString();
                parameter.mode = p["mode"].toString();
                parameter.type = p["type"].toString();
                parameter.hasDefault = p["default"].toBool();
                routine.parameters << parameter;
            }
            routines << routine;
        }
        return QVariant::fromValue(routines);
    }

    // One file for the program, beside the cache of object names
    toMetadataStore &store()
    {
        static toMetadataStore theStore(toCache::cacheDir().filePath("metadata.sqlite"));
        return theStore;
    }
}

toMetadata &toMetadata::of(toConnection &connection)
{
    toMetadata *found = connection.findChild<toMetadata*>(QString(), Qt::FindDirectChildrenOnly);
    return found ? *found : *new toMetadata(connection);
}

toMetadata::toMetadata(toConnection &connection)
    : QObject(&connection)
    , m_connection(connection)
    , m_connectionId(connection.user() + "@" + connection.database())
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
    store().forget(m_connectionId);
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
// - in the store from an earlier run: checked against the object's change
//   mark, and taken if that is the same, else read anew;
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
    const toMetadataStore::Entry stored = store().get(m_connectionId, key);
    if (stored.found && key.startsWith('M'))
    {
        // nothing in the database to check it against: good for a day
        if (stored.readAt.secsTo(now) < ExpireSeconds)
        {
            entry.ready = true;
            entry.value = fromJson('M', stored.value);
            return Ready;
        }
    }
    else if (stored.found && !stored.changeMark.isEmpty())
    {
        changeMark(stored.owner, stored.object, [this, key, stored, load](const QString &mark)
        {
            if (mark != stored.changeMark)
            {
                load();
                return;
            }
            Entry &checked = m_entries[key];
            checked.ready = true;
            checked.value = fromJson(key.at(0), stored.value);
            checked.owner = stored.owner;
            checked.object = stored.object;
            checked.changeMark = mark;
            checked.checkedAt = QDateTime::currentDateTime();
            emit arrived();
        });
        return Loading;
    }
    load();
    return Loading;
}

// An entry has been read: it is Ready, and goes into the store with the
// change mark of its object, which is asked for now.
void toMetadata::loaded(const QString &key, const QVariant &value, const QString &owner, const QString &object)
{
    Entry &entry = m_entries[key];
    entry.ready = true;
    entry.value = value;
    entry.owner = owner;
    entry.object = object;
    entry.checkedAt = QDateTime::currentDateTime();
    emit arrived();

    toMetadataStore::Entry stored;
    stored.owner = owner;
    stored.object = object;
    stored.readAt = entry.checkedAt;
    stored.value = toJson(key.at(0), value);
    if (key.startsWith('M'))
    {
        store().put(m_connectionId, key, stored);
        return;
    }
    changeMark(owner, object, [this, key, stored](const QString &mark)
    {
        auto known = m_entries.find(key);
        if (known == m_entries.end() || mark.isEmpty())
            return;
        known->changeMark = mark;
        toMetadataStore::Entry withMark = stored;
        withMark.changeMark = mark;
        store().put(m_connectionId, key, withMark);
    });
}

toMetadata::State toMetadata::columns(const QString &schema, const QString &object, QStringList &columns)
{
    columns.clear();
    if (!supported())
        return Ready;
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
