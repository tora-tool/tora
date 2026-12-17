// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tometadataindex.h"

#include <QCryptographicHash>
#include <algorithm>

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QStandardPaths>
#include <QtCore/QUuid>
#include <QtCore/QVariant>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlError>

namespace
{
    const char *const Tables[] =
    {
        "create table note (key text primary key, value text) without rowid",
        "create table schema (name text primary key, finished_at text) without rowid",
        "create table object (schema text not null, name text not null, type text not null,"
        " last_ddl text, status text, num_rows integer, comment text,"
        " primary key (schema, name, type)) without rowid",
        "create table col (schema text not null, object text not null, position integer not null,"
        " name text not null, type text, nullable integer, comment text,"
        " primary key (schema, object, position)) without rowid",
        "create index col_name on col (schema, name)",
        // the lists of columns are JSON arrays: a quoted name may hold any separator
        "create table key (schema text not null, tab text not null, name text not null, type text not null,"
        " columns text, ref_schema text, ref_table text, ref_columns text,"
        " primary key (schema, tab, name)) without rowid",
        "create index key_ref on key (ref_schema, ref_table)",
        "create table idx (schema text not null, tab text not null, name text not null, is_unique integer, columns text,"
        " primary key (schema, tab, name)) without rowid",
        "create table routine (schema text not null, package text not null, position integer not null,"
        " name text not null, returns text, parameters text,"
        " primary key (schema, package, name, position)) without rowid",
        "create table synonym (schema text not null, name text not null,"
        " target_schema text, target_name text, db_link text,"
        " primary key (schema, name)) without rowid",
        // names and comments, for search(); only the last two columns are looked through
        "create virtual table words using fts5 (schema unindexed, kind unindexed, parent unindexed, name, comment)",
    };
    const char *const TableNames[] = { "note", "schema", "object", "col", "key", "idx", "routine", "synonym", "words" };

    QString json(const QStringList &list)
    {
        return QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(list)).toJson(QJsonDocument::Compact));
    }

    QStringList list(const QVariant &json)
    {
        QStringList result;
        for (const QJsonValue &item : QJsonDocument::fromJson(json.toString().toUtf8()).array())
            result << item.toString();
        return result;
    }

    // for LIKE with "escape '\'"
    QString literalLike(const QString &text)
    {
        QString result = text;
        return result.replace('\\', "\\\\").replace('%', "\\%").replace('_', "\\_");
    }
}

namespace
{
    // Windows opens no path past 259 characters unless long paths are switched
    // on, and SQLite adds "-journal" to the name for its own file
    const int LongestPath = 250;

    QString indexDirectory()
    {
        return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/index";
    }

    QString digestOf(const QStringList &identity)
    {
        const QByteArray exact = identity.join(QChar(0x1f)).toUtf8();
        return QString::fromLatin1(QCryptographicHash::hash(exact, QCryptographicHash::Sha256).toHex().left(12));
    }

    /* The parts, made safe for a file system and cut to "longest" each, then
     * the digest when one is given. A path that would not fit is made of
     * shorter parts and always carries the digest, which keeps such names
     * apart; a path that fits keeps the name it always had. */
    QString placed(const QString &directory, QStringList parts, int longest, const QString &digest, const QString &fallbackDigest)
    {
        // what is not a letter, a digit, "." or "-" could mean something to a file system
        static const QRegularExpression other("[^A-Za-z0-9.-]");
        for (QString &part : parts)
            part.replace(other, "_");
        const QDir dir(directory);
        const auto name = [&parts](int each, const QString &tail)
        {
            QStringList cut;
            for (const QString &part : parts)
                cut << part.left(each);
            if (!tail.isEmpty())
                cut << tail;
            return cut.join('-') + ".sqlite";
        };
        const QString usual = dir.filePath(name(longest, digest));
        if (usual.length() <= LongestPath)
            return usual;
        const int room = LongestPath - dir.filePath(name(0, fallbackDigest)).length();
        return dir.filePath(name(std::max(1, room / int(parts.size())), fallbackDigest));
    }
}

QString toMetadataIndex::fileName(const QString &databaseId, const QString &service, const QString &user)
{
    return fileNameIn(indexDirectory(), databaseId, service, user);
}

QString toMetadataIndex::fileNameIn(const QString &directory, const QString &databaseId, const QString &service, const QString &user)
{
    return placed(directory, { databaseId, service.toLower(), user.toUpper() }, 60, QString(),
                  digestOf({ databaseId, service, user }));
}

QString toMetadataIndex::fileName(const QString &databaseId, const QString &service, const QString &schema, const QString &login)
{
    return fileNameIn(indexDirectory(), databaseId, service, schema, login);
}

QString toMetadataIndex::fileNameIn(const QString &directory, const QString &databaseId, const QString &service, const QString &schema, const QString &login)
{
    // the readable parts are cut and folded; the digest keeps apart what they
    // do not. Four parts, the digest and what SQLite adds for its own files
    // stay inside the 255 bytes a file's name may have.
    const QString digest = digestOf({ databaseId, service, schema, login });
    return placed(directory, { databaseId, service.toLower(), schema.toUpper(), login }, 40, digest, digest);
}

bool toMetadataIndex::belongsTo(const QString &identity)
{
    if (!m_open)
        return false;
    QString named = note("identity");
    if (named.isEmpty())
    {
        // a file that could not take the name is nobody's
        setNote("identity", identity);
        named = note("identity");
    }
    return named == identity;
}

toMetadataIndex::toMetadataIndex(const QString &file)
    : m_name("toMetadataIndex-" + QUuid::createUuid().toString(QUuid::WithoutBraces))
    , m_file(file)
{
    QDir().mkpath(QFileInfo(file).absolutePath());
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", m_name);
    db.setDatabaseName(file);
    if (!db.open())
        return;
    m_open = true;
    // the indexer writes while the program reads
    exec("pragma journal_mode = wal");
    exec("pragma synchronous = normal");
    exec("pragma busy_timeout = 5000");

    QSqlQuery version(db);
    int format = 0;
    if (version.exec("pragma user_version") && version.next())
        format = version.value(0).toInt();
    version.finish();
    if (format == Format)
        return;
    for (const char *table : TableNames)
        exec(QString("drop table if exists %1").arg(table));
    for (const char *table : Tables)
        if (!exec(table))
        {
            m_open = false;
            db.close();
            return;
        }
    exec(QString("pragma user_version = %1").arg(Format));
}

toMetadataIndex::~toMetadataIndex()
{
    {
        QSqlDatabase db = QSqlDatabase::database(m_name, false);
        if (db.isValid())
            db.close();
    }
    QSqlDatabase::removeDatabase(m_name);
}

bool toMetadataIndex::isOpen() const
{
    return m_open;
}

QString toMetadataIndex::file() const
{
    return m_file;
}

qint64 toMetadataIndex::fileSize() const
{
    return QFileInfo(m_file).size() + QFileInfo(m_file + "-wal").size();
}

bool toMetadataIndex::deleteFile()
{
    {
        QSqlDatabase db = QSqlDatabase::database(m_name, false);
        if (db.isValid())
            db.close();
    }
    m_open = false;
    QFile::remove(m_file + "-wal");
    QFile::remove(m_file + "-shm");
    return QFile::remove(m_file) || !QFile::exists(m_file);
}

bool toMetadataIndex::exec(const QString &sql, const QVariantList &binds) const
{
    if (!m_open)
        return false;
    QSqlQuery query(QSqlDatabase::database(m_name, false));
    // SQLite may end the transaction on a failed write (RAISE(ROLLBACK),
    // SQLITE_FULL); later writes would then autocommit
    if (m_blocked)
        return false;
    bool done = query.prepare(sql);
    if (done)
    {
        for (const QVariant &bind : binds)
            query.addBindValue(bind);
        done = query.exec();
    }
    // the callers write row after row and do not look at each: the first
    // failure is kept, and commit() gives up what was written with it
    if (!done && m_writing && m_failed.isEmpty())
        m_failed = query.lastError().text().isEmpty() ? QString::fromLatin1("a statement failed") : query.lastError().text();
    if (!done && m_writing)
        m_blocked = true;
    return done;
}

// A query for reading, run; rows are fetched from it with next()
#define TO_INDEX_QUERY(query, sql, ...) \
    QSqlQuery query(QSqlDatabase::database(m_name, false)); \
    query.setForwardOnly(true); \
    if (m_open && query.prepare(sql)) { \
        for (const QVariant &bind : QVariantList { __VA_ARGS__ }) \
            query.addBindValue(bind); \
        query.exec(); \
    }

QString toMetadataIndex::note(const QString &key) const
{
    TO_INDEX_QUERY(query, "select value from note where key = ?", key);
    return query.next() ? query.value(0).toString() : QString();
}

void toMetadataIndex::setNote(const QString &key, const QString &value)
{
    exec("insert or replace into note (key, value) values (?, ?)", { key, value });
}

QStringList toMetadataIndex::schemas() const
{
    QStringList result;
    TO_INDEX_QUERY(query, "select name from schema where finished_at is not null order by name");
    while (query.next())
        result << query.value(0).toString();
    return result;
}

bool toMetadataIndex::covers(const QString &schema) const
{
    TO_INDEX_QUERY(query, "select 1 from schema where name = ? and finished_at is not null", schema);
    return query.next();
}

QList<toMetadataIndex::Object> toMetadataIndex::objects(const QString &schema, const QStringList &types,
                                                        const QString &nameLike, int limit) const
{
    QString sql = "select name, type, last_ddl, status, num_rows, comment from object where schema = ?";
    QVariantList binds { schema };
    if (!types.isEmpty())
    {
        sql += " and type in (" + QStringList(types.size(), "?").join(", ") + ")";
        for (const QString &type : types)
            binds << type;
    }
    if (!nameLike.isEmpty())
    {
        sql += " and name like ? escape '\\'";
        binds << nameLike;
    }
    sql += " order by name, type";
    if (limit >= 0)
        sql += QString(" limit %1").arg(limit);

    QList<Object> result;
    QSqlQuery query(QSqlDatabase::database(m_name, false));
    query.setForwardOnly(true);
    if (!m_open || !query.prepare(sql))
        return result;
    for (const QVariant &bind : std::as_const(binds))
        query.addBindValue(bind);
    query.exec();
    while (query.next())
    {
        Object object;
        object.name = query.value(0).toString();
        object.type = query.value(1).toString();
        object.lastDdl = query.value(2).toString();
        object.status = query.value(3).toString();
        object.numRows = query.value(4).isNull() ? -1 : query.value(4).toLongLong();
        object.comment = query.value(5).toString();
        result << object;
    }
    return result;
}

QList<toMetadataIndex::Object> toMetadataIndex::object(const QString &schema, const QString &name) const
{
    return objects(schema, QStringList(), literalLike(name));
}

QList<toMetadataIndex::Column> toMetadataIndex::columns(const QString &schema, const QString &object) const
{
    QList<Column> result;
    TO_INDEX_QUERY(query, "select name, type, nullable, comment from col where schema = ? and object = ? order by position", schema, object);
    while (query.next())
    {
        Column column;
        column.name = query.value(0).toString();
        column.type = query.value(1).toString();
        column.nullable = query.value(2).toBool();
        column.comment = query.value(3).toString();
        result << column;
    }
    return result;
}

QList<toMetadataIndex::Constraint> toMetadataIndex::constraints(const QString &schema, const QString &table) const
{
    QList<Constraint> result;
    TO_INDEX_QUERY(query, "select name, type, columns, ref_schema, ref_table, ref_columns from key"
                   " where schema = ? and tab = ? order by case type when 'P' then 0 when 'U' then 1 else 2 end, name", schema, table);
    while (query.next())
    {
        Constraint constraint;
        constraint.name = query.value(0).toString();
        constraint.type = query.value(1).toString().at(0);
        constraint.columns = list(query.value(2));
        constraint.refSchema = query.value(3).toString();
        constraint.refTable = query.value(4).toString();
        constraint.refColumns = list(query.value(5));
        result << constraint;
    }
    return result;
}

QList<toMetadataIndex::Constraint> toMetadataIndex::referencedBy(const QString &schema, const QString &table) const
{
    QList<Constraint> result;
    TO_INDEX_QUERY(query, "select name, columns, schema, tab, ref_columns from key"
                   " where ref_schema = ? and ref_table = ? and type = 'R' order by schema, tab, name", schema, table);
    while (query.next())
    {
        Constraint constraint;
        constraint.name = query.value(0).toString();
        constraint.type = 'R';
        constraint.columns = list(query.value(1));
        constraint.refSchema = query.value(2).toString();
        constraint.refTable = query.value(3).toString();
        constraint.refColumns = list(query.value(4));
        result << constraint;
    }
    return result;
}

QList<toMetadataIndex::Index> toMetadataIndex::indexes(const QString &schema, const QString &table) const
{
    QList<Index> result;
    TO_INDEX_QUERY(query, "select name, is_unique, columns from idx where schema = ? and tab = ? order by name", schema, table);
    while (query.next())
    {
        Index index;
        index.name = query.value(0).toString();
        index.unique = query.value(1).toBool();
        index.columns = list(query.value(2));
        result << index;
    }
    return result;
}

QList<toCompletionSchema::Routine> toMetadataIndex::routines(const QString &schema, const QString &package, const QString &name) const
{
    QList<toCompletionSchema::Routine> result;
    // an empty text, not a null one: null equals nothing
    const QString wanted = name.isNull() ? QString("") : name;
    TO_INDEX_QUERY(query, "select name, returns, parameters from routine"
                   " where schema = ? and package = ? and (? = '' or name = ?) order by position, name",
                   schema, package.isNull() ? QString("") : package, wanted, wanted);
    while (query.next())
    {
        toCompletionSchema::Routine routine;
        routine.name = query.value(0).toString();
        routine.returns = query.value(1).toString();
        for (const QJsonValue &each : QJsonDocument::fromJson(query.value(2).toString().toUtf8()).array())
        {
            const QJsonObject p = each.toObject();
            toCompletionSchema::Parameter parameter;
            parameter.name = p["name"].toString();
            parameter.mode = p["mode"].toString();
            parameter.type = p["type"].toString();
            parameter.hasDefault = p["default"].toBool();
            routine.parameters << parameter;
        }
        result << routine;
    }
    return result;
}

bool toMetadataIndex::synonym(const QString &schema, const QString &name, Synonym &synonym) const
{
    TO_INDEX_QUERY(query, "select target_schema, target_name, db_link from synonym where schema = ? and name = ?", schema, name);
    if (!query.next())
        return false;
    synonym.name = name;
    synonym.targetSchema = query.value(0).toString();
    synonym.targetName = query.value(1).toString();
    synonym.dbLink = query.value(2).toString();
    return true;
}

QStringList toMetadataIndex::commonColumns(const QString &schema) const
{
    QStringList result;
    TO_INDEX_QUERY(query, "select c.name from col c join object o on o.schema = c.schema and o.name = c.object and o.type = 'TABLE'"
                   " where c.schema = ? group by c.name"
                   " having (select count(*) from object where schema = ? and type = 'TABLE') >= 10"
                   "    and 2 * count(*) > (select count(*) from object where schema = ? and type = 'TABLE')"
                   " order by c.name", schema, schema, schema);
    while (query.next())
        result << query.value(0).toString();
    return result;
}

QList<toMetadataIndex::ColumnUse> toMetadataIndex::findColumns(const QString &nameLike, const QString &schema, int limit, bool *more) const
{
    QList<ColumnUse> result;
    if (more)
        *more = false;
    {
        // tables before views; a materialized view is listed as a table too, so once
        TO_INDEX_QUERY(query, "select c.schema, c.object, min(o.type), c.name, c.type, c.nullable, c.comment"
                       "  from col c join object o on o.schema = c.schema and o.name = c.object"
                       "   and o.type in ('TABLE', 'VIEW', 'MATERIALIZED VIEW')"
                       " where c.name like ? escape '\\' and (? = '' or c.schema = ?)"
                       " group by c.schema, c.object, c.name"
                       " order by case min(o.type) when 'VIEW' then 1 else 0 end, c.schema, c.object, c.position limit ?",
                       nameLike, schema.isNull() ? QString("") : schema, schema.isNull() ? QString("") : schema, limit + 1);
        while (query.next())
        {
            if (result.size() >= limit)
            {
                if (more)
                    *more = true;
                break;
            }
            ColumnUse use;
            use.schema = query.value(0).toString();
            use.object = query.value(1).toString();
            use.objectType = query.value(2).toString();
            use.column.name = query.value(3).toString();
            use.column.type = query.value(4).toString();
            use.column.nullable = query.value(5).toBool();
            use.column.comment = query.value(6).toString();
            result << use;
        }
    }
    // the keys and indexes of each table, read once however many of its columns matched
    QString lastTable;
    QList<Constraint> keys;
    QList<Index> tableIndexes;
    for (ColumnUse &use : result)
    {
        if (use.objectType == "VIEW")
            continue;
        const QString table = use.schema + "\n" + use.object;
        if (table != lastTable)
        {
            keys = constraints(use.schema, use.object);
            tableIndexes = indexes(use.schema, use.object);
            lastTable = table;
        }
        for (const Constraint &key : std::as_const(keys))
        {
            const int at = int(key.columns.indexOf(use.column.name));
            if (at < 0)
                continue;
            if (key.type == 'P')
            {
                use.primaryKeyPosition = at + 1;
                use.primaryKeyColumns = int(key.columns.size());
            }
            else if (key.type == 'R')
                use.foreignKeys << key;
        }
        for (const Index &each : std::as_const(tableIndexes))
            if (each.columns.contains(use.column.name))
                use.indexes << each;
    }
    return result;
}

QList<toMetadataIndex::Hit> toMetadataIndex::search(const QString &text, int limit) const
{
    QList<Hit> result;
    // Only letters and digits get through to the search expression, each
    // word in quotes: nothing typed can be an operator of it.
    static const QRegularExpression separators("[^\\p{L}\\p{N}]+");
    QStringList words;
    for (const QString &word : text.split(separators, Qt::SkipEmptyParts))
        words << "\"" + word + "\"*";
    if (words.isEmpty())
        return result;
    // What has exactly the name asked for comes first; then a match in the
    // name counts ten times one in the comment.
    TO_INDEX_QUERY(query, "select schema, kind, parent, name, comment from words where words match ?"
                   " order by case when upper(name) = upper(?) then 0 else 1 end,"
                   "          bm25(words, 0.0, 0.0, 0.0, 10.0, 1.0), length(name), name limit ?", words.join(' '), text.trimmed(), limit);
    while (query.next())
    {
        Hit hit;
        hit.schema = query.value(0).toString();
        hit.kind = query.value(1).toString();
        hit.parent = query.value(2).toString();
        hit.name = query.value(3).toString();
        hit.comment = query.value(4).toString();
        result << hit;
    }
    return result;
}

bool toMetadataIndex::begin()
{
    m_failed.clear();
    m_blocked = false;
    m_writing = m_open && QSqlDatabase::database(m_name, false).transaction();
    if (m_open && !m_writing)
    {
        m_failed = QSqlDatabase::database(m_name, false).lastError().text();
        if (m_failed.isEmpty())
            m_failed = QString::fromLatin1("the transaction could not begin");
        m_blocked = true;
    }
    return m_writing;
}

bool toMetadataIndex::commit()
{
    if (!m_open)
        return false;
    QSqlDatabase db = QSqlDatabase::database(m_name, false);
    const bool began = m_writing;
    m_writing = false;
    m_blocked = false;
    if (!began && m_failed.isEmpty())
        m_failed = QString::fromLatin1("no transaction was open");
    if (!m_failed.isEmpty())
    {
        db.rollback();
        return false;
    }
    if (db.commit())
        return true;
    m_failed = db.lastError().text();
    db.rollback();
    return false;
}

void toMetadataIndex::compact()
{
    exec("pragma wal_checkpoint(truncate)");
}

void toMetadataIndex::rollback()
{
    m_writing = false;
    m_blocked = false;
    if (m_open)
        QSqlDatabase::database(m_name, false).rollback();
}

void toMetadataIndex::removeIndexes(const QString &schema)
{
    exec("delete from idx where schema = ?", { schema });
}

void toMetadataIndex::removeSchema(const QString &schema)
{
    for (const char *table : { "object", "col", "key", "idx", "routine", "synonym", "words" })
        exec(QString("delete from %1 where schema = ?").arg(table), { schema });
    exec("delete from schema where name = ?", { schema });
}

void toMetadataIndex::removeObject(const QString &schema, const QString &name)
{
    exec("delete from object where schema = ? and name = ?", { schema, name });
    exec("delete from col where schema = ? and object = ?", { schema, name });
    exec("delete from key where schema = ? and tab = ?", { schema, name });
    exec("delete from idx where schema = ? and tab = ?", { schema, name });
    exec("delete from synonym where schema = ? and name = ?", { schema, name });
    // a package with what is in it, or a procedure or function that stands for itself
    exec("delete from routine where schema = ? and (package = ? or (package = '' and name = ?))", { schema, name, name });
}

void toMetadataIndex::addObject(const QString &schema, const Object &object)
{
    exec("insert or replace into object (schema, name, type, last_ddl, status, num_rows, comment) values (?, ?, ?, ?, ?, ?, ?)",
         { schema, object.name, object.type, object.lastDdl, object.status,
           object.numRows < 0 ? QVariant() : QVariant(object.numRows), object.comment.isEmpty() ? QVariant() : QVariant(object.comment) });
}

void toMetadataIndex::addColumn(const QString &schema, const QString &object, int position, const Column &column)
{
    exec("insert or replace into col (schema, object, position, name, type, nullable, comment) values (?, ?, ?, ?, ?, ?, ?)",
         { schema, object, position, column.name, column.type, column.nullable ? 1 : 0,
           column.comment.isEmpty() ? QVariant() : QVariant(column.comment) });
}

void toMetadataIndex::addConstraint(const QString &schema, const QString &table, const Constraint &constraint)
{
    exec("insert or replace into key (schema, tab, name, type, columns, ref_schema, ref_table, ref_columns) values (?, ?, ?, ?, ?, ?, ?, ?)",
         { schema, table, constraint.name, QString(constraint.type), json(constraint.columns),
           constraint.refSchema, constraint.refTable, json(constraint.refColumns) });
}

void toMetadataIndex::addIndex(const QString &schema, const QString &table, const Index &index)
{
    exec("insert or replace into idx (schema, tab, name, is_unique, columns) values (?, ?, ?, ?, ?)",
         { schema, table, index.name, index.unique ? 1 : 0, json(index.columns) });
}

void toMetadataIndex::addRoutine(const QString &schema, const QString &package, int position, const toCompletionSchema::Routine &routine)
{
    QJsonArray parameters;
    for (const toCompletionSchema::Parameter &parameter : routine.parameters)
        parameters << QJsonObject { { "name", parameter.name }, { "mode", parameter.mode }, { "type", parameter.type },
                                    { "default", parameter.hasDefault } };
    exec("insert or replace into routine (schema, package, position, name, returns, parameters) values (?, ?, ?, ?, ?, ?)",
         { schema, package.isNull() ? QString("") : package, position, routine.name,
           routine.returns.isNull() ? QString("") : routine.returns,
           QString::fromUtf8(QJsonDocument(parameters).toJson(QJsonDocument::Compact)) });
}

void toMetadataIndex::addSynonym(const QString &schema, const Synonym &synonym)
{
    exec("insert or replace into synonym (schema, name, target_schema, target_name, db_link) values (?, ?, ?, ?, ?)",
         { schema, synonym.name, synonym.targetSchema, synonym.targetName, synonym.dbLink });
}

void toMetadataIndex::setNumRows(const QString &schema, const QString &table, qint64 numRows)
{
    exec("update object set num_rows = ? where schema = ? and name = ? and type = 'TABLE'",
         { numRows < 0 ? QVariant() : QVariant(numRows), schema, table });
}

void toMetadataIndex::setComment(const QString &schema, const QString &object, const QString &comment)
{
    exec("update object set comment = ? where schema = ? and name = ? and type in ('TABLE', 'VIEW', 'MATERIALIZED VIEW')",
         { comment, schema, object });
}

void toMetadataIndex::setColumnComment(const QString &schema, const QString &object, const QString &column, const QString &comment)
{
    exec("update col set comment = ? where schema = ? and object = ? and name = ?", { comment, schema, object, column });
}

void toMetadataIndex::finishSchema(const QString &schema)
{
    exec("delete from words where schema = ?", { schema });
    // the body of a package has the name of the package, and nothing to add to it
    exec("insert into words (schema, kind, parent, name, comment)"
         " select schema, type, '', name, coalesce(comment, '') from object where schema = ? and type <> 'PACKAGE BODY' and type <> 'TYPE BODY'", { schema });
    exec("insert into words (schema, kind, parent, name, comment)"
         " select schema, 'COLUMN', object, name, coalesce(comment, '') from col where schema = ?", { schema });
    // one entry for a name, however many overloads it has
    exec("insert into words (schema, kind, parent, name, comment)"
         " select schema, case when max(returns) <> '' then 'FUNCTION' else 'PROCEDURE' end, package, name, ''"
         "   from routine where schema = ? and package <> '' group by schema, package, name", { schema });
    exec("insert or replace into schema (name, finished_at) values (?, datetime('now'))", { schema });
}
