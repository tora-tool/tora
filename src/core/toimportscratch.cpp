// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toimportscratch.h"

#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QSet>
#include <QtCore/QUuid>

#include <sqlite3.h>

namespace
{
const char FilePrefix[] = "import-";
const char FileSuffix[] = ".sqlite";

QString message(sqlite3 *db)
{
    return db ? QString::fromUtf8(sqlite3_errmsg(db)) : QStringLiteral("no database");
}

// what the query of a combine step may call: scalar functions that read
// their arguments and nothing else
const QSet<QByteArray> &plainFunctions()
{
    static const QSet<QByteArray> names
    {
        "abs", "coalesce", "concat", "concat_ws", "format", "glob", "hex", "ifnull", "iif", "instr", "length", "like", "lower",
        "ltrim", "nullif", "printf", "replace", "round", "rtrim", "sign", "substr", "substring", "trim", "typeof", "unicode", "upper",
    };
    return names;
}

struct Guard
{
    QSet<QByteArray> tables;   // lower case
    QByteArray denied;         // the first thing refused, for the message
    QElapsedTimer running;
    int milliseconds = 0;
    bool timedOut = false;
    bool aggregates = false;
};

int authorize(void *data, int action, const char *first, const char *second, const char *, const char *)
{
    Guard *guard = static_cast<Guard*>(data);
    const auto deny = [&](const QByteArray &what)
    {
        if (guard->denied.isEmpty())
            guard->denied = what;
        return SQLITE_DENY;
    };
    switch (action)
    {
        case SQLITE_SELECT:
            return SQLITE_OK;
        case SQLITE_READ:
            // a column of a table: only of the tables the step reads
            if (first && guard->tables.contains(QByteArray(first).toLower()))
                return SQLITE_OK;
            return deny(QByteArray("reading ") + (first ? first : "?"));
        case SQLITE_FUNCTION:
            if (second && plainFunctions().contains(QByteArray(second).toLower()))
                return SQLITE_OK;
            if (second && guard->aggregates)
            {
                static const QSet<QByteArray> counting { "count", "sum", "total", "min", "max", "avg", "group_concat" };
                if (counting.contains(QByteArray(second).toLower()))
                    return SQLITE_OK;
            }
            return deny(QByteArray("the function ") + (second ? second : "?"));
        case SQLITE_ATTACH:
            return deny("ATTACH");
        case SQLITE_PRAGMA:
            return deny("PRAGMA");
        case SQLITE_RECURSIVE:
            return deny("a recursive query");
        default:
            return deny("a statement that is not a plain SELECT");
    }
}

int tick(void *data)
{
    Guard *guard = static_cast<Guard*>(data);
    if (guard->milliseconds > 0 && guard->running.elapsed() > guard->milliseconds)
    {
        guard->timedOut = true;
        return 1;   // interrupts the query
    }
    return 0;
}

QString quoted(const QString &name)
{
    return QLatin1Char('"') + QString(name).replace(QLatin1Char('"'), QLatin1String("\"\"")) + QLatin1Char('"');
}
}

toImportScratch::toImportScratch() = default;

toImportScratch::~toImportScratch()
{
    close();
}

bool toImportScratch::fail(const QString &doing)
{
    Error = doing + QStringLiteral(": ") + message(Db);
    return false;
}

int toImportScratch::sweep(const QString &folder)
{
    int removed = 0;
    const QDir dir(folder);
    const QStringList files = dir.entryList(QStringList() << (QLatin1String(FilePrefix) + QLatin1Char('*') + QLatin1String(FileSuffix)), QDir::Files);
    for (const QString &name : files)
    {
        // held by a TOra that runs: its lock cannot be taken. A lock left
        // by one that is gone is stale and is taken at once.
        QLockFile lock(dir.filePath(name + QStringLiteral(".lock")));
        lock.setStaleLockTime(0);
        if (!lock.tryLock(0))
            continue;
        for (const char *tail : { "", "-journal", "-wal", "-shm" })
            QFile::remove(dir.filePath(name + QLatin1String(tail)));
        lock.unlock();
        QFile::remove(dir.filePath(name + QStringLiteral(".lock")));
        ++removed;
    }
    return removed;
}

bool toImportScratch::create(const QString &folder)
{
    close();
    Error.clear();
    QDir dir(folder);
    if (!dir.exists())
    {
        if (!QDir().mkpath(folder))
        {
            Error = tr("The folder %1 could not be made").arg(QDir::toNativeSeparators(folder));
            return false;
        }
        // rows of the user's files will be in it: for the user alone
        QFile::setPermissions(folder, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }
    const QString name = QLatin1String(FilePrefix) + QUuid::createUuid().toString(QUuid::WithoutBraces) + QLatin1String(FileSuffix);
    Path = dir.filePath(name);
    Lock = std::make_unique<QLockFile>(Path + QStringLiteral(".lock"));
    Lock->setStaleLockTime(0);
    if (!Lock->tryLock(0))
    {
        Error = tr("The scratch file %1 could not be locked").arg(QDir::toNativeSeparators(Path));
        Lock.reset();
        return false;
    }
    {
        // made empty with its permissions before SQLite writes a row into it
        QFile file(Path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly))
        {
            Error = tr("The scratch file %1 could not be made: %2").arg(QDir::toNativeSeparators(Path), file.errorString());
            Lock.reset();
            return false;
        }
        file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
    if (sqlite3_open_v2(Path.toUtf8().constData(), &Db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_NOMUTEX, nullptr) != SQLITE_OK)
    {
        fail(tr("The scratch database could not be opened"));
        sqlite3_close(Db);
        Db = nullptr;
        QFile::remove(Path);
        Lock.reset();
        return false;
    }
    sqlite3_extended_result_codes(Db, 1);
    // A crash loses the import, not more: no syncing to disk. The journal
    // in memory, so that no second file of the user's rows is written.
    exec(QStringLiteral("PRAGMA synchronous = OFF"));
    exec(QStringLiteral("PRAGMA journal_mode = MEMORY"));
    exec(QStringLiteral("PRAGMA temp_store = MEMORY"));
    Error.clear();
    return true;
}

void toImportScratch::close()
{
    if (Db)
    {
        sqlite3_close_v2(Db);
        Db = nullptr;
    }
    if (!Path.isEmpty())
    {
        for (const char *tail : { "", "-journal", "-wal", "-shm" })
            QFile::remove(Path + QLatin1String(tail));
        Path.clear();
    }
    if (Lock)
    {
        const QString lockFile = Lock->fileName();
        Lock->unlock();
        Lock.reset();
        QFile::remove(lockFile);
    }
}

// ------------------------------------------------------------- statements

toImportScratch::Query::~Query()
{
    sqlite3_finalize(Statement);
}

void toImportScratch::Query::bind(int index, const QString &text)
{
    const QByteArray utf8 = text.toUtf8();
    sqlite3_bind_text(Statement, index, utf8.constData(), int(utf8.size()), SQLITE_TRANSIENT);
}

void toImportScratch::Query::bind(int index, qint64 number)
{
    sqlite3_bind_int64(Statement, index, number);
}

void toImportScratch::Query::bind(int index, const Value &value)
{
    if (value)
        bind(index, *value);
    else
        bindNull(index);
}

void toImportScratch::Query::bindNull(int index)
{
    sqlite3_bind_null(Statement, index);
}

bool toImportScratch::Query::step()
{
    const int result = sqlite3_step(Statement);
    if (result == SQLITE_ROW)
        return true;
    if (result != SQLITE_DONE)
        Error = message(Db);
    return false;
}

bool toImportScratch::Query::run()
{
    while (step())
        ;
    const bool ok = Error.isEmpty();
    reset();
    return ok;
}

void toImportScratch::Query::reset()
{
    sqlite3_reset(Statement);
    sqlite3_clear_bindings(Statement);
}

int toImportScratch::Query::columns() const
{
    return sqlite3_column_count(Statement);
}

QString toImportScratch::Query::name(int column) const
{
    return QString::fromUtf8(sqlite3_column_name(Statement, column));
}

bool toImportScratch::Query::isNull(int column) const
{
    return sqlite3_column_type(Statement, column) == SQLITE_NULL;
}

QString toImportScratch::Query::text(int column) const
{
    const unsigned char *bytes = sqlite3_column_text(Statement, column);
    return bytes ? QString::fromUtf8(reinterpret_cast<const char*>(bytes), sqlite3_column_bytes(Statement, column)) : QString();
}

toImportScratch::Value toImportScratch::Query::value(int column) const
{
    if (isNull(column))
        return std::nullopt;
    return text(column);
}

qint64 toImportScratch::Query::integer(int column) const
{
    return sqlite3_column_int64(Statement, column);
}

std::unique_ptr<toImportScratch::Query> toImportScratch::prepare(const QString &sql)
{
    if (!Db)
    {
        Error = tr("The scratch database is not open");
        return nullptr;
    }
    std::unique_ptr<Query> query(new Query);
    query->Db = Db;
    const QByteArray utf8 = sql.toUtf8();
    if (sqlite3_prepare_v2(Db, utf8.constData(), int(utf8.size()), &query->Statement, nullptr) != SQLITE_OK)
    {
        fail(sql);
        return nullptr;
    }
    return query;
}

bool toImportScratch::exec(const QString &sql)
{
    if (!Db)
    {
        Error = tr("The scratch database is not open");
        return false;
    }
    char *problem = nullptr;
    if (sqlite3_exec(Db, sql.toUtf8().constData(), nullptr, nullptr, &problem) != SQLITE_OK)
    {
        Error = sql + QStringLiteral(": ") + QString::fromUtf8(problem ? problem : "?");
        sqlite3_free(problem);
        return false;
    }
    return true;
}

qint64 toImportScratch::changes() const
{
    return Db ? sqlite3_changes64(Db) : 0;
}

bool toImportScratch::begin()
{
    return exec(QStringLiteral("BEGIN"));
}

bool toImportScratch::commit()
{
    return exec(QStringLiteral("COMMIT"));
}

void toImportScratch::rollback()
{
    if (Db && !sqlite3_get_autocommit(Db))
        sqlite3_exec(Db, "ROLLBACK", nullptr, nullptr, nullptr);
}

// ---------------------------------------------------------------- sources

bool toImportScratch::validId(const QString &id)
{
    if (id.isEmpty() || id.size() > 30 || id.at(0) < QLatin1Char('a') || id.at(0) > QLatin1Char('z'))
        return false;
    for (const QChar c : id)
        if (!((c >= QLatin1Char('a') && c <= QLatin1Char('z')) || (c >= QLatin1Char('0') && c <= QLatin1Char('9')) || c == QLatin1Char('_')))
            return false;
    return true;
}

toImportScratch::Value toImportScratch::fixedForm(const toImportValue &value, QChar &kind)
{
    switch (value.kind)
    {
        case toImportValue::Empty:
            kind = QLatin1Char('t');
            return std::nullopt;
        case toImportValue::Text:
            kind = QLatin1Char('t');
            return value.text;
        case toImportValue::Number:
            kind = QLatin1Char('n');
            return value.text;
        case toImportValue::Boolean:
            kind = QLatin1Char('b');
            return value.truth ? QStringLiteral("true") : QStringLiteral("false");
        case toImportValue::Date:
            kind = QLatin1Char('d');
            return value.date.toString(Qt::ISODate);
        case toImportValue::Time:
            kind = QLatin1Char('i');
            return value.time.toString(value.time.msec() ? QStringLiteral("HH:mm:ss.zzz") : QStringLiteral("HH:mm:ss"));
        case toImportValue::DateTime:
            kind = QLatin1Char('m');
            return value.date.toString(Qt::ISODate) + QLatin1Char(' ')
                   + value.time.toString(value.time.msec() ? QStringLiteral("HH:mm:ss.zzz") : QStringLiteral("HH:mm:ss"));
        case toImportValue::Error:
            kind = QLatin1Char('e');
            return value.text;
    }
    kind = QLatin1Char('t');
    return std::nullopt;
}

toImportScratch::Loaded toImportScratch::loadSource(const QString &id, toImportReader &reader, const std::function<bool()> &canceled)
{
    Loaded result;
    if (!validId(id))
    {
        result.error = tr("\"%1\" is no name for a source").arg(id);
        return result;
    }
    const QString table = QStringLiteral("src_") + id;
    if (hasTable(table))
    {
        // written once: the first form of every value is what undo reads
        result.error = tr("The source %1 is already read").arg(id);
        return result;
    }
    if (!begin() || !exec(QStringLiteral("CREATE TABLE %1 (_row INTEGER PRIMARY KEY)").arg(table)))
    {
        result.error = Error;
        rollback();
        return result;
    }
    std::unique_ptr<Query> insert;
    int prepared = -1;      // the width the insert was made for
    toImportRow row;
    while (reader.next(row))
    {
        if (canceled && (result.rows & 1023) == 0 && canceled())
        {
            result.canceled = true;
            break;
        }
        if (!row.problem.isEmpty())
        {
            result.error = tr("Row %1: %2").arg(row.number).arg(row.problem);
            break;
        }
        // cells at the end with nothing in them say nothing about the width
        int width = int(row.values.size());
        while (width > 0 && row.values.at(width - 1).kind == toImportValue::Empty)
            --width;
        if (width == 0)
            continue;   // an empty row is not kept: its number stays free
        while (result.columns < width)
        {
            ++result.columns;
            if (!exec(QStringLiteral("ALTER TABLE %1 ADD COLUMN c%2 TEXT").arg(table).arg(result.columns))
                    || !exec(QStringLiteral("ALTER TABLE %1 ADD COLUMN k%2 TEXT").arg(table).arg(result.columns)))
            {
                result.error = Error;
                break;
            }
        }
        if (!result.error.isEmpty())
            break;
        if (prepared != result.columns)
        {
            QStringList names(QStringLiteral("_row")), marks(QStringLiteral("?"));
            for (int c = 1; c <= result.columns; ++c)
            {
                names << QStringLiteral("c%1").arg(c) << QStringLiteral("k%1").arg(c);
                marks << QStringLiteral("?") << QStringLiteral("?");
            }
            insert = prepare(QStringLiteral("INSERT INTO %1 (%2) VALUES (%3)").arg(table, names.join(QLatin1Char(',')), marks.join(QLatin1Char(','))));
            if (!insert)
            {
                result.error = Error;
                break;
            }
            prepared = result.columns;
        }
        insert->bind(1, row.number);
        for (int c = 0; c < result.columns; ++c)
        {
            QChar kind(QLatin1Char('t'));
            const Value value = c < width ? fixedForm(row.values.at(c), kind) : Value();
            insert->bind(2 + 2 * c, value);
            if (value)
                insert->bind(3 + 2 * c, QString(kind));
            else
                insert->bindNull(3 + 2 * c);
        }
        if (!insert->run())
        {
            result.error = tr("Row %1: %2").arg(row.number).arg(insert->error());
            break;
        }
        ++result.rows;
        result.lastRow = row.number;
    }
    insert.reset();
    if (result.error.isEmpty() && !result.canceled && !reader.error().isEmpty())
        result.error = reader.error();
    if (!result.error.isEmpty() || result.canceled)
    {
        rollback();
        return result;
    }
    if (!commit())
        result.error = Error;
    return result;
}

bool toImportScratch::resetWorking(const QString &id, qint64 headerRow, qint64 firstRow, qint64 lastRow)
{
    if (!validId(id))
    {
        Error = tr("\"%1\" is no name for a source").arg(id);
        return false;
    }
    const QString source = QStringLiteral("src_") + id, working = QStringLiteral("w_") + id;
    const QStringList ids = columnIds(source);
    QStringList columns;
    for (const QString &c : ids)
        columns << c << QLatin1Char('k') + c.mid(1);
    const QString list = columns.isEmpty() ? QString() : QLatin1Char(',') + columns.join(QLatin1Char(','));
    QString where = QStringLiteral("_row >= %1 AND _row <> %2").arg(qMax<qint64>(firstRow, 1)).arg(headerRow);
    if (lastRow > 0)
        where += QStringLiteral(" AND _row <= %1").arg(lastRow);
    const bool own = sqlite3_get_autocommit(Db);    // else part of the caller's transaction
    if (own && !begin())
        return false;
    if (!exec(QStringLiteral("DROP TABLE IF EXISTS %1").arg(working))
            || !exec(QStringLiteral("CREATE TABLE %1 AS SELECT _row, '%2:' || _row AS _from%3 FROM %4 WHERE %5 ORDER BY _row")
                     .arg(working, id, list, source, where))
            || !exec(QStringLiteral("CREATE INDEX %1_row ON %1 (_row)").arg(working)))
    {
        if (own)
            rollback();
        return false;
    }
    return own ? commit() : true;
}

bool toImportScratch::hasTable(const QString &table)
{
    std::unique_ptr<Query> query = prepare(QStringLiteral("SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = ?"));
    if (!query)
        return false;
    query->bind(1, table);
    return query->step();
}

qint64 toImportScratch::rowCount(const QString &table)
{
    std::unique_ptr<Query> query = prepare(QStringLiteral("SELECT COUNT(*) FROM %1").arg(quoted(table)));
    return query && query->step() ? query->integer(0) : -1;
}

QStringList toImportScratch::columnIds(const QString &table)
{
    QStringList ids;
    std::unique_ptr<Query> query = prepare(QStringLiteral("SELECT name FROM pragma_table_info(?) ORDER BY cid"));
    if (!query)
        return ids;
    query->bind(1, table);
    while (query->step())
    {
        const QString name = query->text(0);
        if (name.size() > 1 && name.at(0) == QLatin1Char('c') && name.at(1).isDigit())
            ids << name;
    }
    return ids;
}

bool toImportScratch::addColumn(const QString &table, const QString &columnId)
{
    if (columnId.size() < 2 || columnId.at(0) != QLatin1Char('c'))
    {
        Error = tr("\"%1\" is no name for a column").arg(columnId);
        return false;
    }
    bool digits = true;
    for (const QChar c : columnId.mid(1))
        digits = digits && c.isDigit();
    if (!digits)
    {
        Error = tr("\"%1\" is no name for a column").arg(columnId);
        return false;
    }
    return exec(QStringLiteral("ALTER TABLE %1 ADD COLUMN %2 TEXT").arg(quoted(table), columnId))
           && exec(QStringLiteral("ALTER TABLE %1 ADD COLUMN k%2 TEXT").arg(quoted(table), columnId.mid(1)));
}

// ------------------------------------------------------- restricted query

QString toImportScratch::selectRestricted(const QString &sql, const QStringList &tables, const Limits &limits,
                                          const std::function<bool(const QStringList &, const QList<Value> &)> &row)
{
    if (!Db)
        return tr("The scratch database is not open");
    sqlite3 *reader = nullptr;
    if (sqlite3_open_v2(Path.toUtf8().constData(), &reader, SQLITE_OPEN_READONLY | SQLITE_OPEN_NOMUTEX, nullptr) != SQLITE_OK)
    {
        const QString problem = message(reader);
        sqlite3_close(reader);
        return tr("The scratch database could not be opened for reading: %1").arg(problem);
    }
    Guard guard;
    for (const QString &table : tables)
        guard.tables << table.toLower().toUtf8();
    guard.milliseconds = limits.milliseconds;
    guard.aggregates = limits.aggregates;
    // nothing but the main database, whatever the query asks for
    sqlite3_limit(reader, SQLITE_LIMIT_ATTACHED, 0);
    sqlite3_db_config(reader, SQLITE_DBCONFIG_ENABLE_LOAD_EXTENSION, 0, nullptr);
    sqlite3_db_config(reader, SQLITE_DBCONFIG_TRUSTED_SCHEMA, 0, nullptr);
    sqlite3_set_authorizer(reader, authorize, &guard);
    sqlite3_progress_handler(reader, 1000, tick, &guard);

    QString problem;
    sqlite3_stmt *statement = nullptr;
    const QByteArray utf8 = sql.toUtf8();
    const char *rest = nullptr;
    if (sqlite3_prepare_v2(reader, utf8.constData(), int(utf8.size()), &statement, &rest) != SQLITE_OK)
        problem = !guard.denied.isEmpty() ? tr("Not allowed in this query: %1").arg(QString::fromUtf8(guard.denied)) : message(reader);
    else if (!statement)
        problem = tr("There is no query");
    else if (rest && !QByteArray(rest).trimmed().isEmpty() && QByteArray(rest).trimmed() != ";")
        problem = tr("One query only");
    else if (!sqlite3_stmt_readonly(statement))
        problem = tr("Not allowed in this query: a statement that is not a plain SELECT");
    else
    {
        guard.running.start();
        QStringList names;
        const int width = sqlite3_column_count(statement);
        for (int c = 0; c < width; ++c)
            names << QString::fromUtf8(sqlite3_column_name(statement, c));
        qint64 rows = 0;
        for (;;)
        {
            const int result = sqlite3_step(statement);
            if (result == SQLITE_DONE)
                break;
            if (result != SQLITE_ROW)
            {
                problem = guard.timedOut ? tr("The query ran longer than %1 seconds and was stopped").arg(limits.milliseconds / 1000.0, 0, 'f', 0)
                          : !guard.denied.isEmpty() ? tr("Not allowed in this query: %1").arg(QString::fromUtf8(guard.denied))
                          : message(reader);
                break;
            }
            if (++rows > limits.rows)
            {
                problem = tr("The query gives more than %1 rows and was stopped").arg(limits.rows);
                break;
            }
            QList<Value> values;
            values.reserve(width);
            for (int c = 0; c < width; ++c)
            {
                if (sqlite3_column_type(statement, c) == SQLITE_NULL)
                    values << Value();
                else
                    values << QString::fromUtf8(reinterpret_cast<const char*>(sqlite3_column_text(statement, c)), sqlite3_column_bytes(statement, c));
            }
            if (row && !row(names, values))
                break;
        }
    }
    sqlite3_finalize(statement);
    sqlite3_close(reader);
    return problem;
}
