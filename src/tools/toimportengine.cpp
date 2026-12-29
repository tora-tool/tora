// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "tools/toimportengine.h"

#include <QtCore/QDir>
#include <QtCore/QCryptographicHash>
#include <QtCore/QSaveFile>
#include <QtCore/QTemporaryFile>
#include <filesystem>
#include <system_error>
#include <cstring>

#include "core/toimportscratchreader.h"

#include "core/toconnection.h"
#include <QtCore/QSettings>
#include "core/toconnectionsub.h"
#include "core/toconnectionsubloan.h"
#include "core/toconnectionlife.h"
#include "core/toimportsql.h"
#include "core/toquery.h"
#include "core/toxlsxreader.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QMutex>
#include <QtCore/QTextStream>
#include <QtCore/QThread>

#include <atomic>

using namespace toImport;

struct toImportEngine::State
{
    std::atomic<bool> busy { false };
    std::atomic<bool> cancel { false };
    QMutex lock;
    toConnectionSub *sub = nullptr;                 // of the statement that runs, for the break
    std::unique_ptr<toConnectionSubLoan> kept;      // a load not committed (the worker's, and the owner's while none works)
    std::atomic<quint64> run { 0 };                 // counts the operations: a break is for the one that asked
    std::atomic<bool> holds { false };              // "kept is set", for whoever asks while a worker runs
    std::atomic<bool> ending { false };             // its commit or rollback is under way
    // What the last load put into the table, for the copy the user may
    // keep: the rows of the file up to `to` but for those left out.
    struct Loaded
    {
        bool known = false;
        bool pending = false;       // not committed yet
        toImportFile file;
        QStringList headings;
        int columns = 0;
        QList<qint64> leftOut;      // rows rejected, ascending
        qint64 to = 0;
        bool fits1252 = true;       // every value of the rows that passed the check, and the headings
        // Verify row counts and source values on reread so the copy matches the
        // loaded data.
        quint64 markA = 0, markB = 0;
        qint64 markRows = 0;
    } loaded;
};

namespace
{
const int FirstFailures = 500;
const int SampleRows = 500;

// The mark of a set of rows: a sum over the rows, so the order in which they
// went in (single rows and batches mix) does not matter.
struct RowsMark
{
    quint64 a = 0, b = 0;
    qint64 rows = 0;
    void add(const toImportRow &row)
    {
        QCryptographicHash hash(QCryptographicHash::Sha1);
        const qint64 number = row.number;
        hash.addData(QByteArrayView(reinterpret_cast<const char *>(&number), sizeof number));
        // trailing cells with nothing in them are no part of the row: a
        // text file's copy pads its records to one width
        qsizetype width = row.values.size();
        while (width > 0 && row.values.at(width - 1).kind == toImportValue::Empty)
            --width;
        for (qsizetype i = 0; i < width; ++i)
        {
            const toImportValue &value = row.values.at(i);
            const char kind = char('A' + int(value.kind));
            hash.addData(QByteArrayView(&kind, 1));
            const QByteArray text = value.kind == toImportValue::Boolean ? QByteArray(value.truth ? "1" : "0")
                                    : value.kind == toImportValue::Date || value.kind == toImportValue::DateTime
                                      || value.kind == toImportValue::Time
                                    ? (value.date.toString(Qt::ISODate) + QLatin1Char(' ') + value.time.toString(Qt::ISODateWithMs) + QLatin1Char(' ') + value.text).toUtf8()
                                    : value.text.toUtf8();
            const qint32 size = qint32(text.size());
            hash.addData(QByteArrayView(reinterpret_cast<const char *>(&size), sizeof size));
            hash.addData(text);
        }
        const QByteArray digest = hash.result();
        quint64 x = 0, y = 0;
        memcpy(&x, digest.constData(), sizeof x);
        memcpy(&y, digest.constData() + sizeof x, sizeof y);
        a += x;
        b += y;
        ++rows;
    }
    // part of the mark, and no row of data
    void addHeadings(const toImportRow &row)
    {
        add(row);
        --rows;
    }
    bool operator==(const RowsMark &other) const { return a == other.a && b == other.b && rows == other.rows; }
    bool is(const toImportRowsSeen &seen) const { return a == seen.a && b == seen.b && rows == seen.rows; }
    toImportRowsSeen seen() const
    {
        toImportRowsSeen s;
        s.known = true;
        s.a = a;
        s.b = b;
        s.rows = rows;
        return s;
    }
};

struct Opened
{
    std::unique_ptr<toImportReader> reader;
    QList<toImportReader::Sheet> sheets;
    toCsvReader::Format format;
    QByteArray hash;
    QString error;
};

// hashed: a workbook's SHA-256 is wanted
Opened open(const toImportFile &file, bool hashed = false)
{
    Opened o;
    if (!file.scratch.isEmpty())
    {
        auto reader = std::make_unique<toImportScratchReader>();
        if (!reader->open(file.scratch, file.scratchTable) || !reader->select(0))
        {
            o.error = reader->error();
            return o;
        }
        o.reader = std::move(reader);
    }
    else if (file.csv)
    {
        auto reader = std::make_unique<toCsvReader>();
        if (!reader->open(file.path))
        {
            o.error = reader->error();
            return o;
        }
        o.format = reader->format();
        if (!file.delimiter.isNull())
            o.format.delimiter = file.delimiter;
        if (file.encoding >= 0)
            o.format.encoding = toCsvReader::Encoding(file.encoding);
        if (!file.delimiter.isNull() || file.encoding >= 0)
            reader->setFormat(o.format);
        if (!reader->select(0))
        {
            o.error = reader->error();
            return o;
        }
        o.reader = std::move(reader);
    }
    else
    {
        auto reader = std::make_unique<toXlsxReader>();
        if (hashed || !file.takeUnconfirmedOf.isEmpty())
        {
            // before the reading: of a file replaced in between, the user's
            // word for its formula results holds for neither
            QFile whole(file.path);
            QCryptographicHash hash(QCryptographicHash::Sha256);
            if (whole.open(QIODevice::ReadOnly) && hash.addData(&whole))
                o.hash = hash.result();
        }
        reader->setTakeUnconfirmed(!o.hash.isEmpty() && o.hash == file.takeUnconfirmedOf);
        if (!reader->open(file.path))
        {
            o.error = reader->error();
            return o;
        }
        o.sheets = reader->sheets();
        // by its name: sheets change places
        int sheet = file.sheet.isEmpty() ? 0 : -1;
        for (int i = 0; i < o.sheets.size() && sheet < 0; ++i)
            if (o.sheets.at(i).name == file.sheet)
                sheet = i;
        if (sheet < 0)
        {
            o.error = toImportEngine::tr("The workbook has no sheet \"%1\" any more: choose the sheet to load.").arg(file.sheet);
            return o;
        }
        if (!reader->select(sheet))
        {
            o.error = reader->error();
            return o;
        }
        o.reader = std::move(reader);
    }
    if (o.reader)
        o.sheets = o.reader->sheets();
    return o;
}

// whether the row is one of the data rows; `past`: nothing more to read
bool wanted(const toImportFile &file, const toImportRow &row, bool &past)
{
    past = file.lastRow > 0 && row.number > file.lastRow;
    return !past && row.number >= file.firstRow && row.number != file.headerRow;
}

QString text(const toQValue &value)
{
    return value.isNull() ? QString() : value.displayData();
}

QList<QStringList> rowsOf(toConnectionSubLoan &loan, const QString &sql, const toQueryParams &params, int columns)
{
    QList<QStringList> rows;
    toQuery query(loan, sql, params);
    QStringList row;
    while (!query.eof())
    {
        row << text(query.readValue());
        if (row.size() == columns)
        {
            rows << row;
            row.clear();
        }
    }
    return rows;
}

QString csvField(const toImportValue &value)
{
    if (value.kind == toImportValue::Empty)
        return QString();
    QString t = shown(value);
    if (t.isEmpty() || t.contains(QLatin1Char(',')) || t.contains(QLatin1Char('"')) || t.contains(QLatin1Char('\n')) || t.contains(QLatin1Char('\r'))
            || t.at(0).isSpace() || t.at(t.size() - 1).isSpace())
        t = QLatin1Char('"') + t.replace(QLatin1Char('"'), QLatin1String("\"\"")) + QLatin1Char('"');
    return t;
}

// what the database said, without the statement it quotes after it
// thrown where a commit of the load fails; see the load
struct CommitFailed { QString text; };
// thrown where the database took rows without an error and stored fewer
struct Skipped { QString text; };

QString firstLine(const QString &error)
{
    return error.trimmed().section(QLatin1Char('\n'), 0, 0).trimmed();
}

QString csvText(const QString &text)
{
    return csvField(toImportValue::ofText(text));
}

toImportShownRow shownRow(const toImportRow &row, const RowResult &result, const Mapping &mapping)
{
    toImportShownRow s;
    s.number = row.number;
    for (int i = 0; i < result.values.size(); ++i)
    {
        const Converted &c = result.values.at(i);
        if (c.failed != Failure::None)
        {
            const Source &source = mapping.sources.value(i);
            s.values << (source.kind == Source::File && source.column >= 0 && source.column < row.values.size() ? shown(row.values.at(source.column)) : QString());
        }
        else
            s.values << (c.null ? QString() : c.text);
    }
    for (const Failure &f : result.failures)
    {
        if (f.column >= 0)
            s.failed << f.column;
        s.reasons << f.reason;
    }
    return s;
}
}

bool toImportFile::isWorkbook(const QString &path)
{
    return path.endsWith(QLatin1String(".xlsx"), Qt::CaseInsensitive) || path.endsWith(QLatin1String(".xlsm"), Qt::CaseInsensitive);
}

toImportEngine::toImportEngine(toConnection &connection, QObject *parent)
    : QObject(parent)
    , Connection(connection)
    , Use(toConnectionUse::ifOpen(connection))
    , S(std::make_shared<State>())
{
    qRegisterMetaType<toImportPreview>();
    qRegisterMetaType<toImportCheckResult>();
    qRegisterMetaType<toImportLoadResult>();
    qRegisterMetaType<toImport::Table>();
}

toImportEngine::~toImportEngine()
{
    cancelApart();
    if (Thread)
    {
        Thread->wait();
        delete Thread;
    }
    // What was never committed is not kept by closing the window. The rollback is a call to the
    // database: on a thread of its own, waited for a while only.
    if (S->kept)
    {
        std::shared_ptr<toConnectionSubLoan> kept(S->kept.release());
        S->holds = false;
        QThread *back = QThread::create([kept]() mutable
        {
            try
            {
                (*kept)->rollback();
            }
            catch (...)
            {
            }
            kept.reset();
        });
        kept.reset();
        connect(back, &QThread::finished, back, &QObject::deleteLater);
        back->start();
        back->wait(letGoWait());
    }
}

int toImportEngine::letGoWait()
{
    return 5000;
}

void toImportEngine::letGo()
{
    cancelApart();
    if (!Thread || Thread->wait(letGoWait()))
    {
        delete this;
        return;
    }
    // told to nobody any more; the destructor finds the thread ended
    disconnect();
    setParent(nullptr);
    connect(Thread, &QThread::finished, this, &QObject::deleteLater);
    if (Thread->isFinished())
        deleteLater();
}

bool toImportEngine::busy() const
{
    return S->busy;
}

bool toImportEngine::start(std::function<void()> work)
{
    if (S->busy)
        return false;
    if (Thread)
    {
        Thread->wait();
        delete Thread;
    }
    S->busy = true;
    S->cancel = false;
    ++S->run;
    Thread = QThread::create(std::move(work));
    Thread->start();
    return true;
}

void toImportEngine::cancel()
{
    S->cancel = true;
    QMutexLocker locker(&S->lock);
    if (S->sub)
    {
        try
        {
            S->sub->cancel();
        }
        catch (...)
        {
        }
    }
}

void toImportEngine::cancelApart()
{
    S->cancel = true;
    // The state outlives the engine, and the session is the worker's until it takes it out of
    // the state under the same lock: the break cannot reach whoever borrows the session next
    // (nor a later operation of this window: the break is for the one that runs now)
    QThread *apart = QThread::create([state = S, asked = S->run.load()]()
    {
        toTestBarrier::at("import.cancel");
        QMutexLocker locker(&state->lock);
        if (state->sub && state->run == asked)
        {
            try
            {
                state->sub->cancel();
            }
            catch (...)
            {
            }
        }
    });
    QObject::connect(apart, &QThread::finished, apart, &QObject::deleteLater);
    apart->start();
}

bool toImportEngine::dialectOf(const toConnection &connection, Dialect &dialect)
{
    if (connection.providerIs("Oracle"))
        dialect = Oracle;
    else if (connection.providerIs("QMYSQL"))
        dialect = connection.mariaDb() ? MariaDb : MySql;
    else if (connection.providerIs("QPSQL"))
        dialect = PostgreSql;
    else
        return false;
    return true;
}

void toImportEngine::tableName(const toConnection &connection, const QString &typed, QString &schema, QString &table)
{
    Dialect dialect = Oracle;
    dialectOf(connection, dialect);
    // parts at the points outside quotes
    QStringList parts;
    QList<bool> wasQuoted;
    QString current;
    bool inside = false, quotedPart = false;
    const QChar quote = dialect == MySql || dialect == MariaDb ? QLatin1Char('`') : QLatin1Char('"');
    const QString t = typed.trimmed();
    for (int i = 0; i < t.size(); ++i)
    {
        const QChar c = t.at(i);
        if (c == quote)
        {
            if (inside && i + 1 < t.size() && t.at(i + 1) == quote)
            {
                current += c;
                ++i;
                continue;
            }
            inside = !inside;
            quotedPart = true;
        }
        else if (c == QLatin1Char('.') && !inside)
        {
            parts << current;
            wasQuoted << quotedPart;
            current.clear();
            quotedPart = false;
        }
        else
            current += c;
    }
    parts << current;
    wasQuoted << quotedPart;
    const auto folded = [&](int i)
    {
        const QString part = parts.at(i);
        if (wasQuoted.at(i))
            return part;
        return dialect == Oracle ? part.toUpper() : dialect == PostgreSql ? part.toLower() : part;
    };
    table = folded(int(parts.size()) - 1);
    if (parts.size() > 1)
        schema = folded(int(parts.size()) - 2);
    else if (dialect == Oracle)
        schema = connection.defaultSchema().isEmpty() ? connection.user().toUpper() : connection.defaultSchema();
    else if (dialect == PostgreSql)
        schema = connection.defaultSchema().isEmpty() ? QStringLiteral("public") : connection.defaultSchema();
    else
        schema = connection.defaultSchema().isEmpty() ? connection.database() : connection.defaultSchema();
}

Table toImportEngine::readTable(toConnection &connection, const QString &schema, const QString &table)
{
    Table t;
    t.schema = schema;
    t.name = table;
    if (!dialectOf(connection, t.dialect))
    {
        t.problem = tr("The import of table data works with Oracle, MySQL, MariaDB and PostgreSQL.");
        return t;
    }
    try
    {
        toConnectionSubLoan loan(connection);
        if (t.dialect == Oracle)
        {
            const toQueryParams names = toQueryParams() << toQValue(schema) << toQValue(table);
            const QList<QStringList> columns = rowsOf(loan, QStringLiteral(
                    "SELECT column_name, data_type, data_length, char_length, char_used, data_precision, data_scale, nullable, default_length, virtual_column\n"
                    "  FROM sys.all_tab_cols\n"
                    " WHERE owner = :o<char[128],in> AND table_name = :t<char[128],in> AND hidden_column = 'NO'\n"
                    " ORDER BY column_id"), names, 10);
            QHash<QString, QString> identity;
            try
            {
                for (const QStringList &row : rowsOf(loan, QStringLiteral(
                            "SELECT column_name, generation_type FROM sys.all_tab_identity_cols WHERE owner = :o<char[128],in> AND table_name = :t<char[128],in>"), names, 2))
                    identity.insert(row.at(0), row.at(1));
            }
            catch (const QString &)
            {
                // before 12c there are no identity columns to ask about
            }
            QSet<QString> key;
            for (const QStringList &row : rowsOf(loan, QStringLiteral(
                        "SELECT cc.column_name\n"
                        "  FROM sys.all_constraints c JOIN sys.all_cons_columns cc ON cc.owner = c.owner AND cc.constraint_name = c.constraint_name\n"
                        " WHERE c.owner = :o<char[128],in> AND c.table_name = :t<char[128],in> AND c.constraint_type = 'P'"), names, 1))
                key.insert(row.at(0));
            for (const QStringList &r : columns)
            {
                Column c = oracleColumn(r.at(0), r.at(1), r.at(2).toInt(), r.at(3).toInt(), r.at(4), r.at(5), r.at(6), r.at(7), !r.at(8).isEmpty(),
                                        identity.value(r.at(0)), r.at(9));
                c.key = key.contains(c.name);
                t.columns << c;
            }
            try
            {
                for (const QStringList &row : rowsOf(loan, QStringLiteral(
                            "SELECT search_condition_vc FROM sys.all_constraints\n"
                            " WHERE owner = :o<char[128],in> AND table_name = :t<char[128],in> AND constraint_type = 'C' AND status = 'ENABLED'"), names, 1))
                    toImport::takeCheck(t, row.at(0));
            }
            catch (const QString &)
            {
                // before 12c the condition is a LONG only: its checks are the database's to make
            }
            for (const QStringList &row : rowsOf(loan, QStringLiteral("SELECT value FROM nls_database_parameters WHERE parameter = 'NLS_CHARACTERSET'"), toQueryParams(), 1))
                t.byteCount = oracleByteCount(row.at(0));
            for (const QStringList &row : rowsOf(loan, QStringLiteral(
                        "SELECT sequence_owner || '.' || sequence_name FROM sys.all_sequences\n"
                        " WHERE sequence_owner = :o<char[128],in> OR sequence_owner = USER ORDER BY 1"), toQueryParams() << toQValue(schema), 1))
                t.sequences << row.at(0);
        }
        else if (t.dialect == PostgreSql)
        {
            const toQueryParams names = toQueryParams() << toQValue(schema) << toQValue(table);
            // attidentity and attgenerated through to_jsonb: a server that has no such column gives null, not an error
            const QList<QStringList> columns = rowsOf(loan, QStringLiteral(
                    "SELECT a.attname, format_type(a.atttypid, a.atttypmod), t.typtype,\n"
                    "       CASE WHEN a.attnotnull THEN 'Y' ELSE 'N' END, CASE WHEN a.atthasdef THEN 'Y' ELSE 'N' END,\n"
                    "       coalesce(to_jsonb(a)->>'attidentity', ''), coalesce(to_jsonb(a)->>'attgenerated', ''),\n"
                    "       coalesce((SELECT string_agg(e.enumlabel, chr(31) ORDER BY e.enumsortorder) FROM pg_catalog.pg_enum e WHERE e.enumtypid = a.atttypid), ''),\n"
                    "       CASE WHEN EXISTS (SELECT 1 FROM pg_catalog.pg_index i WHERE i.indrelid = a.attrelid AND i.indisprimary AND a.attnum = ANY (i.indkey)) THEN 'Y' ELSE 'N' END\n"
                    "  FROM pg_catalog.pg_attribute a\n"
                    "  JOIN pg_catalog.pg_class c ON c.oid = a.attrelid\n"
                    "  JOIN pg_catalog.pg_namespace n ON n.oid = c.relnamespace\n"
                    "  JOIN pg_catalog.pg_type t ON t.oid = a.atttypid\n"
                    " WHERE n.nspname = :s<char[128]> AND c.relname = :t<char[128]> AND a.attnum > 0 AND NOT a.attisdropped\n"
                    " ORDER BY a.attnum"), names, 9);
            for (const QStringList &r : columns)
            {
                Column c = postgresColumn(r.at(0), r.at(1), r.at(2), r.at(3) == QLatin1String("Y"), r.at(4) == QLatin1String("Y"), r.at(5), r.at(6),
                                          r.at(7).isEmpty() ? QStringList() : r.at(7).split(QChar(31)));
                c.key = r.at(8) == QLatin1String("Y");
                t.columns << c;
            }
            for (const QStringList &row : rowsOf(loan, QStringLiteral(
                        "SELECT pg_catalog.pg_get_expr(k.conbin, k.conrelid) FROM pg_catalog.pg_constraint k\n"
                        "  JOIN pg_catalog.pg_class c ON c.oid = k.conrelid JOIN pg_catalog.pg_namespace n ON n.oid = c.relnamespace\n"
                        " WHERE n.nspname = :s<char[128]> AND c.relname = :t<char[128]> AND k.contype = 'c'"), names, 1))
                toImport::takeCheck(t, row.at(0));
            for (const QStringList &row : rowsOf(loan, QStringLiteral(
                        "SELECT n.nspname || '.' || c.relname FROM pg_catalog.pg_class c JOIN pg_catalog.pg_namespace n ON n.oid = c.relnamespace\n"
                        " WHERE c.relkind = 'S' AND n.nspname NOT IN ('pg_catalog', 'information_schema') ORDER BY 1"), toQueryParams(), 1))
                t.sequences << row.at(0);
        }
        else
        {
            const QList<QStringList> columns = rowsOf(loan, QStringLiteral(
                    "SELECT column_name, column_type, character_maximum_length, numeric_precision, numeric_scale, datetime_precision, is_nullable,\n"
                    "       CASE WHEN column_default IS NULL THEN 'N' ELSE 'Y' END, extra, column_key\n"
                    "  FROM information_schema.columns\n"
                    " WHERE table_schema = :s<char[128]> AND table_name = :t<char[128]>\n"
                    " ORDER BY ordinal_position"), toQueryParams() << toQValue(schema) << toQValue(table), 10);
            for (const QStringList &r : columns)
            {
                Column c = mysqlColumn(r.at(0), r.at(1), r.at(2), r.at(3), r.at(4), r.at(5), r.at(6), r.at(7) == QLatin1String("Y"), r.at(8), r.at(9));
                // MariaDB writes "no default" of a column that may be null as the word NULL
                if (c.nullable)
                    c.hasDefault = false;
                t.columns << c;
            }
            try
            {
                for (const QStringList &row : rowsOf(loan, QStringLiteral(
                            "SELECT cc.check_clause FROM information_schema.table_constraints tc\n"
                            "  JOIN information_schema.check_constraints cc ON cc.constraint_schema = tc.constraint_schema AND cc.constraint_name = tc.constraint_name\n"
                            " WHERE tc.table_schema = :s<char[128]> AND tc.table_name = :t<char[128]> AND tc.constraint_type = 'CHECK'"),
                            toQueryParams() << toQValue(schema) << toQValue(table), 1))
                    toImport::takeCheck(t, row.at(0));
            }
            catch (const QString &)
            {
                // MySQL before 8.0.16 has no checks to ask about
            }
            // a storage engine without transactions takes nothing back; until
            // the server has said which it is, nothing is taken for granted
            t.transactionsKnown = false;
            try
            {
                for (const QStringList &row : rowsOf(loan, QStringLiteral(
                            "SELECT t.engine, e.transactions FROM information_schema.tables t\n"
                            "  LEFT JOIN information_schema.engines e ON e.engine = t.engine\n"
                            " WHERE t.table_schema = :s<char[128]> AND t.table_name = :t<char[128]>"),
                            toQueryParams() << toQValue(schema) << toQValue(table), 2))
                {
                    t.engine = row.at(0);
                    // (a view has no engine, and an engine may say neither)
                    const QString keeps = row.at(1).trimmed().toUpper();
                    if (keeps == QLatin1String("YES") || keeps == QLatin1String("NO"))
                    {
                        t.transactions = keeps == QLatin1String("YES");
                        t.transactionsKnown = true;
                    }
                }
            }
            catch (const QString &)
            {
            }
        }
        // the reads above began a transaction where the session has no autocommit
        if (t.dialect != Oracle)
        {
            try
            {
                loan->rollback();
            }
            catch (...)
            {
            }
        }
        if (t.columns.isEmpty())
            t.problem = tr("There is no table %1.%2 that this login can see.").arg(schema, table);
    }
    catch (const QString &error)
    {
        t.problem = error;
    }
    catch (const std::exception &e)
    {
        t.problem = QString::fromLocal8Bit(e.what());
    }
    catch (...)
    {
        t.problem = tr("The table's columns could not be read.");
    }
    return t;
}

bool toImportEngine::preview(const toImportFile &file, int rows)
{
    return start([this, file, rows, state = S]()
    {
        toImportPreview p;
        Opened o = open(file);
        p.error = o.error;
        p.format = o.format;
        p.sheets = o.sheets;
        if (o.reader)
        {
            toImportRow row;
            while (p.rows.size() < rows && o.reader->next(row))
                p.add(row);
            if (p.rows.size() < rows)
                p.error = o.reader->error();
        }
        state->busy = false;
        emit previewed(p);
    });
}

bool toImportEngine::describe(const QString &schema, const QString &table)
{
    return start([this, schema, table, state = S]()
    {
        const Table t = readTable(Connection, schema, table);
        state->busy = false;
        emit described(t);
    });
}

bool toImportEngine::check(const toImportFile &file, const Table &table, const Mapping &mapping, Mode mode, int fileColumns)
{
    return start([this, file, table, mapping, mode, fileColumns, state = S]()
    {
        toImportCheckResult result;
        // against the columns as they are now, not as they were when the table was chosen
        result.table = readTable(Connection, table.schema, table.name);
        if (!result.table.sameAs(table))
        {
            result.tableChanged = true;
            state->busy = false;
            emit checked(result);
            return;
        }
        Opened o = open(file, true);
        result.error = result.read.error = o.error;
        result.read.format = o.format;
        result.read.sheets = o.sheets;
        result.hash = o.hash;
        if (o.reader)
        {
            Checker checker(table, mapping, mode, fileColumns);
            toImportRow row;
            RowsMark read;
            QElapsedTimer told;
            told.start();
            // the last wanted row is behind: what follows is no part of the check, it only completes `read`
            bool ended = false;
            while (o.reader->next(row))
            {
                if (state->cancel)
                {
                    result.canceled = true;
                    break;
                }
                if (result.read.rows.size() < PreviewRows)
                    result.read.add(row);
                bool past = false;
                if (ended || !wanted(file, row, past))
                {
                    if (past)
                        result.unconfirmed = o.reader->unconfirmed();
                    else if (!ended && row.number == file.headerRow)
                        read.addHeadings(row);
                    ended = ended || past;
                    if (ended && result.read.rows.size() >= PreviewRows)
                        break;
                    continue;
                }
                read.add(row);
                const RowResult r = checker.check(row);
                result.failures += r.failures.size();
                for (const Failure &f : r.failures)
                    if (result.first.size() < FirstFailures)
                        result.first << f;
                if (result.sample.size() < SampleRows)
                    result.sample << shownRow(row, r, mapping);
                if (!r.failures.isEmpty() && result.failingSample.size() < SampleRows)
                    result.failingSample << shownRow(row, r, mapping);
                if (told.elapsed() > 200)
                {
                    told.restart();
                    emit progress(checker.rows(), checker.failingRows(), 0);
                }
            }
            if (!result.canceled && !ended)
                result.error = o.reader->error();
            if (result.read.rows.size() < PreviewRows)
                result.read.error = o.reader->error();
            result.rows = checker.rows();
            result.failingRows = checker.failingRows();
            result.counts = checker.counts();
            result.readings = checker.readings();
            if (!ended)
                result.unconfirmed = o.reader->unconfirmed();
            if (!result.canceled && result.error.isEmpty())
                result.seen = read.seen();
        }
        state->busy = false;
        emit checked(result);
    });
}

bool toImportEngine::load(const toImportFile &file, const Table &table, const Mapping &mapping, const toImportOptions &options,
                          int fileColumns, const QStringList &headings)
{
    if (S->holds)
        return false;   // the load before this one waits for its commit or rollback
    return start([this, file, table, mapping, options, fileColumns, headings, state = S]()
    {
        toImportLoadResult result;
        QElapsedTimer clock;
        clock.start();
        std::unique_ptr<toConnectionSubLoan> loan;
        // Stage SQL and reject output beside their destinations so a failed
        // or canceled run preserves any existing file.
        QSaveFile sqlFile;
        QSaveFile rejectFile;
        QTextStream sql, rejects;
        qint64 sinceCommit = 0, lastDoneRow = 0;
        // Whether the server had a transaction open for this session after
        // the first statement that stored something since the load began or
        // last committed: 1, 0, -1 when it does not say (toConnectionSub::serverTransaction)
        const int NotAsked = -2;
        int openBefore = NotAsked;
        // (the test has the server say nothing)
        const bool silent = QCoreApplication::arguments().contains(QStringLiteral("--smoke-test"))
                            && qEnvironmentVariableIntValue("TORA_TEST_IMPORT_SERVER_SILENT") != 0;
        const auto serverSays = [&]() { return silent || !loan ? -1 : (*loan)->serverTransaction(); };
        const auto noteOpen = [&]()
        {
            if (openBefore == NotAsked && loan && (table.dialect == MySql || table.dialect == MariaDb))
                openBefore = serverSays();
        };
        QList<qint64> leftOut;
        // the rows that went in, and those of them that are committed
        RowsMark in, committedIn;
        // for the copy of a file in Windows-1252: whether that set holds
        // every value that goes into the table
        bool fits1252 = true;
        for (const QString &heading : headings)
            fits1252 = fits1252 && toImportCopy::fits1252(heading);
        {
            QMutexLocker locker(&state->lock);
            state->loaded = State::Loaded();
        }
        const Statements statements(table, mapping, options.mode);
        const auto reject = [&](const toImportRow &row, const QStringList &reasons)
        {
            if (!rejectFile.isOpen())
            {
                result.rejectFile = file.path + QStringLiteral(".rejects.csv");
                rejectFile.setFileName(result.rejectFile);
                if (!rejectFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
                    throw tr("The reject file %1 cannot be written: %2").arg(result.rejectFile, rejectFile.errorString());
                rejects.setDevice(&rejectFile);
                rejects.setEncoding(QStringConverter::Utf8);
                QStringList head;
                for (int i = 0; i < qMax(fileColumns, int(headings.size())); ++i)
                    head << csvText(i < headings.size() && !headings.at(i).isEmpty() ? headings.at(i) : tr("Column %1").arg(i + 1));
                head << csvText(tr("Row")) << csvText(tr("Error"));
                rejects << head.join(QLatin1Char(',')) << "\n";
            }
            QStringList fields;
            for (int i = 0; i < qMax(qMax(fileColumns, int(headings.size())), int(row.values.size())); ++i)
                fields << (i < row.values.size() ? csvField(row.values.at(i)) : QString());
            fields << QString::number(row.number) << csvText(reasons.join(QStringLiteral("; ")));
            rejects << fields.join(QLatin1Char(',')) << "\n";
            ++result.rejected;
            leftOut << row.number;
        };
        // what the server remarked on the statement run last
        toQueryRemarks said;
        const auto run = [&](const QString &text, const toQueryParams &params = toQueryParams())
        {
            toQuery query(*loan, text, params);
            query.eof();
            said = query.remarks();
            return qint64(query.rowsProcessed());
        };
        // The warnings of a statement of rows, taken right after it: the
        // first that differ are read while they are the statement's (the
        // session is the load's own). Counted when its rows are stored.
        enum { WarningsKept = 3 };
        const auto warned = [&]()
        {
            toQueryRemarks mine = said;
            said = toQueryRemarks();
            if (mine.warnings > 0 && result.remarks.texts.size() < WarningsKept)
                toQuery::readRemarks(*loan, mine, WarningsKept);
            mine.listedBy.clear();
            return mine;
        };
        const auto remarked = [&](const toQueryRemarks &mine)
        {
            result.remarks.warnings += mine.warnings;
            for (const QString &text : mine.texts)
                if (result.remarks.texts.size() < WarningsKept && !result.remarks.texts.contains(text))
                    result.remarks.texts << text;
        };
        // every wanted row as this load reads it
        RowsMark read;
        const QString changedFile = tr("The file no longer reads as it did when it was checked: %1. Check it again; what the check "
                                       "shows then is what a load puts into the table.");
        // The load reads a copy of its own, made before anything is sent
        // and compared with what the check read: a file changed or replaced
        // while the load runs changes nothing of what goes into the table.
        toImportFile source = file;
        QTemporaryFile snapshot(QDir::temp().filePath(QStringLiteral("tora-import-XXXXXX.") + QFileInfo(file.path).suffix()));
        try
        {
            if (file.scratch.isEmpty())
            {
                QFile original(file.path);
                if (!original.open(QIODevice::ReadOnly))
                    throw tr("The file %1 cannot be read: %2").arg(file.path, original.errorString());
                if (!snapshot.open())
                    throw tr("No copy of the file could be made to load from (%1). Nothing was sent to the database.").arg(snapshot.errorString());
                QByteArray piece;
                while (!(piece = original.read(1 << 20)).isEmpty())
                {
                    if (state->cancel)
                    {
                        result.canceled = true;
                        throw QString();
                    }
                    if (snapshot.write(piece) != piece.size())
                        throw tr("No copy of the file could be made to load from (%1). Nothing was sent to the database.").arg(snapshot.errorString());
                }
                if (original.error() != QFileDevice::NoError)
                    throw tr("The file %1 cannot be read: %2").arg(file.path, original.errorString());
                if (!snapshot.flush())
                    throw tr("No copy of the file could be made to load from (%1). Nothing was sent to the database.").arg(snapshot.errorString());
                snapshot.close();
                source.path = snapshot.fileName();
            }
            if (options.checked.known)
            {
                // Read through once before anything is sent: the table is
                // emptied, and rows are committed, only for the rows the
                // user saw checked.
                Opened first = open(source);
                if (!first.reader)
                    throw first.error;
                RowsMark now;
                toImportRow each;
                while (first.reader->next(each))
                {
                    if (state->cancel)
                    {
                        result.canceled = true;
                        throw QString();
                    }
                    bool past = false;
                    if (!wanted(file, each, past))
                    {
                        if (past)
                            break;
                        if (each.number == file.headerRow)
                            now.addHeadings(each);
                        continue;
                    }
                    now.add(each);
                }
                if (!first.reader->error().isEmpty())
                    throw first.reader->error();
                if (!now.is(options.checked))
                    throw changedFile.arg(now.rows == options.checked.rows ? tr("its headings or rows are others")
                                          : tr("it has %1 rows of data, the check read %2").arg(now.rows).arg(options.checked.rows))
                          + QLatin1Char(' ') + tr("Nothing was sent to the database.");
            }
            // and for the columns the user saw checked
            if (!readTable(Connection, table.schema, table.name).sameAs(table))
                throw tr("The table %1 is not as it was when the file was checked: its columns were changed since. Check again; what the check "
                         "shows then is what a load puts into the table.").arg(statements.tableName())
                      + QLatin1Char(' ') + tr("Nothing was sent to the database.");
            toTestBarrier::at("import.read");
            Opened o = open(source);
            if (!o.reader)
                throw o.error;
            if (options.toFile)
            {
                sqlFile.setFileName(options.sqlFile);
                if (!sqlFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
                    throw tr("The file %1 cannot be written: %2").arg(options.sqlFile, sqlFile.errorString());
                result.sqlFile = options.sqlFile;
                sql.setDevice(&sqlFile);
                sql.setEncoding(QStringConverter::Utf8);
                if (table.dialect == Oracle)
                    // for SQL*Plus: no "&" asked about, no blank line ending a statement
                    sql << "SET DEFINE OFF\nSET SQLBLANKLINES ON\n";
                // the script stores what the load would: its mode first, and
                // the mode of whoever runs it is back at its end
                if (!statements.sessionMode().isEmpty())
                    sql << "SET @TORA_SQL_MODE = @@SESSION.sql_mode;\n" << statements.sessionMode() << ";\n";
                if (options.before != toImportOptions::Keep)
                    sql << statements.emptyTable(options.before == toImportOptions::Truncate, options.reuseStorage) << ";\n";
            }
            else
            {
                // A Cancel that has returned holds for everything not yet
                // sent: it is asked about before the table is emptied and
                // before each commit, which cannot be taken back.
                const auto notCanceled = [&]()
                {
                    if (state->cancel)
                    {
                        result.canceled = true;
                        throw QString();
                    }
                };
                toTestBarrier::at("import.loan");
                loan = std::make_unique<toConnectionSubLoan>(Connection);
                {
                    QMutexLocker locker(&state->lock);
                    state->sub = *loan;
                }
                notCanceled();
                if (const QString mode = statements.sessionMode(); !mode.isEmpty())
                {
                    // The session is the load's own from here: nobody is
                    // lent it with this mode, it is closed when given back.
                    (*loan)->setAltered();
                    if (QCoreApplication::arguments().contains(QStringLiteral("--smoke-test")) && qEnvironmentVariableIsSet("TORA_TEST_IMPORT_LOOSE_SESSION"))
                        run(QStringLiteral("SET SESSION sql_mode = ''"));
                    run(mode);
                }
                // the storage engine could not be read: what a rollback takes
                // back, of the rows removed or stored, is not promised
                result.undo = table.undo();
                result.engine = table.engine.isEmpty() ? QStringLiteral("?") : table.engine;
                if (options.before != toImportOptions::Keep)
                {
                    for (const QStringList &row : rowsOf(*loan, statements.countRows(), toQueryParams(), 1))
                        result.emptied = row.at(0).toLongLong();
                    toTestBarrier::at("import.counted");
                    notCanceled();
                    run(statements.emptyTable(options.before == toImportOptions::Truncate, options.reuseStorage));
                    // (a DELETE is part of the load's transaction; a TRUNCATE has committed, and what it left says nothing of the rows to come)
                    if (options.before != toImportOptions::Truncate)
                        noteOpen();
                    // PostgreSQL's TRUNCATE is part of the transaction
                    result.emptiedForGood = (options.before == toImportOptions::Truncate && table.dialect != PostgreSql)
                                            || table.undo() == NotUndoable;
                }
            }
            // PostgreSQL gives up the whole transaction at a statement that
            // fails: a row the database refuses is undone to a savepoint
            const bool savepoints = loan && table.dialect == PostgreSql && options.goodOnly;
            Checker checker(table, mapping, options.mode, fileColumns);
            toImportRow row;
            QElapsedTimer told;
            told.start();
            // Batch inserts to reduce round trips. Retry rejected statements row
            // by row to identify individual failures. Commit failures are
            // handled separately.
            struct Waiting { toImportRow row; QList<Converted> values; };
            QList<Waiting> waiting;
            qint64 waitingBytes = 0;
            // A table without transactions: what a statement stored before it
            // failed stays, so the rows go one by one (none is sent twice), and
            // each is in for good as it is stored.
            const bool atOnce = loan && table.undo() == NotUndoable;
            // Not known whether it has them: one by one as well, so that no
            // row is sent twice, and committed or rolled back as chosen.
            const int batchRows = loan && table.undo() == Undoable ? qBound(1, QSettings().value(QStringLiteral("Import/BatchRows"), table.dialect == Oracle ? 100 : 500).toInt(), 5000) : 1;
            int usedColumns = 0;
            for (const Source &source : mapping.sources)
                usedColumns += source.kind == Source::File || source.kind == Source::Constant ? 1 : 0;
            // A failed commit leaves the batch outcome unknown. Stop without
            // retrying any rows. Smoke tests can suppress the nth commit to
            // simulate failure.
            const int failingCommit = QCoreApplication::arguments().contains(QStringLiteral("--smoke-test"))
                                      ? qEnvironmentVariableIntValue("TORA_TEST_IMPORT_COMMIT_FAILS") : 0;
            int commits = 0;
            const auto commitNow = [&]()
            {
                try
                {
                    if (++commits == failingCommit)
                        throw QStringLiteral("the test had this commit fail");
                    (*loan)->commit();
                    openBefore = NotAsked;
                }
                catch (const QString &error)
                {
                    throw CommitFailed { firstLine(error) };
                }
            };
            const auto committedEvery = [&](qint64 rows)
            {
                sinceCommit += rows;
                if (options.commit == toImportOptions::EveryN && sinceCommit >= qMax(options.every, 1))
                {
                    toTestBarrier::at("import.commit");
                    if (state->cancel)
                        return;     // the loop ends the load: these rows go back
                    commitNow();
                    sinceCommit = 0;
                    result.committed = result.done;
                    result.committedTo = lastDoneRow;
                    result.committedSeveral = result.several;
                    result.committedExtra = result.extra;
                    result.committedUnmatched = result.unmatched;
                    committedIn = in;
                }
            };
            // An error may undo more than its statement: the victim of a
            // deadlock loses its whole transaction on MySQL and MariaDB,
            // and with it the rows sent since the last commit. The server
            // says whether the session has a transaction: asked after the
            // first statement that stored something since the last commit,
            // and again after an error. Had it one and has none now, the
            // load stops: gone on with, it would commit a file with a hole.
            // It stops as well when the server does not say. Had it none,
            // every row was in for good as it was stored, and an error
            // undid nothing but its own statement. (An open transaction
            // does not say that the rows are held by it: MySQL with a
            // binary log has one open for a table that keeps none. So this
            // tells that a transaction is gone, never what a rollback
            // takes back.)
            const auto undone = [&](qint64 atRow, const QString &error)
            {
                if (!loan || (table.dialect != MySql && table.dialect != MariaDb) || openBefore == NotAsked || openBefore == 0)
                    return;
                const int now = serverSays();
                if (openBefore == 1 && now == 1)
                    return;
                result.errorRow = atRow;
                if (openBefore == 1 && now == 0)
                    throw tr("At row %1 of the file: %2. The server undid the whole transaction with it, as it does for a deadlock: "
                             "the rows sent since the last commit are not in the table, and the load stops here.").arg(atRow).arg(firstLine(error));
                throw tr("At row %1 of the file: %2. The server does not say whether the load's transaction is still there after this error, "
                         "and the victim of a deadlock loses all of it: the rows sent since the last commit may not be in the table, "
                         "and the load stops here.").arg(atRow).arg(firstLine(error));
            };
            const auto one = [&](const toImportRow &row, const QList<Converted> &values)
            {
                const Statement s = statements.bound(values);
                toQueryParams params;
                for (const QString &value : s.values)
                    params << toQValue(value);
                try
                {
                    if (savepoints)
                        run(QStringLiteral("SAVEPOINT tora_import_row"));
                    qint64 changed = run(s.sql, params);
                    toQueryRemarks rowSaid = warned();
                    if (!s.then.isEmpty())
                    {
                        toQueryParams after;
                        for (const QString &value : s.thenValues)
                            after << toQValue(value);
                        changed += run(s.then, after);
                        rowSaid.add(warned());
                    }
                    if (options.mode == Insert && changed == 0)
                    {
                        // No error and no row: a trigger or a rule of the
                        // table left it out. It is not in the table, so it
                        // is not counted, committed or copied as if it were.
                        if (savepoints)
                            run(QStringLiteral("RELEASE SAVEPOINT tora_import_row"));
                        const QString why = tr("the database took the row and stored none (a trigger or a rule of the table left it out)");
                        if (!options.goodOnly)
                        {
                            result.errorRow = row.number;
                            throw Skipped { tr("Row %1 of the file: %2").arg(row.number).arg(why) };
                        }
                        ++result.skipped;
                        reject(row, QStringList(why));
                        committedEvery(1);
                        return;
                    }
                    if (savepoints)
                        run(QStringLiteral("RELEASE SAVEPOINT tora_import_row"));
                    noteOpen();
                    ++result.done;
                    remarked(rowSaid);
                    lastDoneRow = row.number;
                    // the key is in several rows of the table: each of them was changed
                    if (options.mode != Insert && changed > 1)
                    {
                        ++result.several;
                        result.extra += changed - 1;
                    }
                    if ((options.mode == Update || options.mode == Delete) && changed == 0)
                    {
                        // the key is in no row of the table: nothing went in,
                        // and the copy of what was loaded has no such row
                        ++result.unmatched;
                        leftOut << row.number;
                    }
                    else
                        in.add(row);
                    if (atOnce)
                    {
                        result.committed = result.done;
                        result.committedTo = lastDoneRow;
                        result.committedSeveral = result.several;
                        result.committedExtra = result.extra;
                        result.committedUnmatched = result.unmatched;
                        committedIn = in;
                    }
                }
                catch (const Skipped &skipped)
                {
                    throw skipped.text;
                }
                catch (const QString &error)
                {
                    if (state->cancel)
                        return;
                    undone(row.number, error);
                    if (!options.goodOnly)
                    {
                        result.errorRow = row.number;
                        throw tr("Row %1 of the file: %2").arg(row.number).arg(firstLine(error));
                    }
                    if (savepoints)
                        run(QStringLiteral("ROLLBACK TO SAVEPOINT tora_import_row"));
                    reject(row, QStringList(firstLine(error)));
                }
                committedEvery(1);
            };
            const auto flush = [&]()
            {
                if (waiting.isEmpty())
                    return;
                const QList<Waiting> rows = waiting;
                waiting.clear();
                waitingBytes = 0;
                if (rows.size() > 1)
                {
                    QList<QList<Converted>> values;
                    for (const Waiting &each : rows)
                        values << each.values;
                    const Statement s = statements.boundBatch(values);
                    toQueryParams params;
                    for (const QString &value : s.values)
                        params << toQValue(value);
                    // PostgreSQL gives up the whole transaction at a statement that fails
                    const bool guarded = table.dialect == PostgreSql;
                    // Retry individual rows only after statement rollback (to
                    // the savepoint on PostgreSQL). Keep commit outside the
                    // retry path.
                    bool sent = false, held = false;
                    try
                    {
                        if (guarded)
                        {
                            run(QStringLiteral("SAVEPOINT tora_import_rows"));
                            held = true;
                        }
                        const qint64 stored = run(s.sql, params);
                        const toQueryRemarks rowsSaid = warned();
                        if (stored != rows.size())
                        {
                            // Fewer rows than were sent, and no saying which:
                            // with the statement undone each row is sent by
                            // itself and tells; where it cannot be undone
                            // alone the load ends, for no row may go in twice.
                            if (!held)
                                throw Skipped { tr("The database stored %1 of the %2 rows sent together, up to row %3 of the file, and does "
                                                   "not say which (a trigger or a rule of the table leaves rows out).")
                                                .arg(stored).arg(rows.size()).arg(rows.last().row.number) };
                            throw QString();
                        }
                        sent = true;
                        remarked(rowsSaid);
                        noteOpen();
                        if (guarded)
                        {
                            held = false;
                            run(QStringLiteral("RELEASE SAVEPOINT tora_import_rows"));
                        }
                    }
                    catch (const Skipped &skipped)
                    {
                        throw skipped.text;
                    }
                    catch (const QString &error)
                    {
                        if (state->cancel)
                            return;
                        if (sent)
                            throw;      // the rows are in: the savepoint's release failed, which is no reason to send them twice
                        undone(rows.last().row.number, error);
                        if (held)
                            run(QStringLiteral("ROLLBACK TO SAVEPOINT tora_import_rows"));
                        // which row it was: each by itself
                    }
                    if (sent)
                    {
                        result.done += rows.size();
                        for (const Waiting &each : rows)
                            in.add(each.row);
                        lastDoneRow = rows.last().row.number;
                        committedEvery(rows.size());
                        return;
                    }
                }
                for (const Waiting &each : rows)
                {
                    if (state->cancel)
                        return;
                    one(each.row, each.values);
                }
            };
            while (o.reader->next(row))
            {
                if (state->cancel)
                {
                    result.canceled = true;
                    break;
                }
                bool past = false;
                if (!wanted(file, row, past))
                {
                    if (past)
                        break;
                    if (row.number == file.headerRow)
                        read.addHeadings(row);
                    continue;
                }
                ++result.rows;
                read.add(row);
                const RowResult r = checker.check(row);
                if (!r.failures.isEmpty())
                {
                    QStringList reasons;
                    for (const Failure &f : r.failures)
                        reasons << (f.column >= 0 ? table.columns.at(f.column).name + QStringLiteral(": ") + f.reason : f.reason);
                    if (!options.goodOnly)
                    {
                        result.errorRow = row.number;
                        throw tr("Row %1 of the file fails the check: %2").arg(row.number).arg(reasons.join(QStringLiteral("; ")));
                    }
                    flush();
                    reject(row, reasons);
                    continue;
                }
                if (fits1252)
                    for (const toImportValue &value : std::as_const(row.values))
                        if (!value.text.isEmpty() && !toImportCopy::fits1252(value.text))
                        {
                            fits1252 = false;
                            break;
                        }
                if (options.toFile)
                {
                    sql << statements.literal(r.values) << ";\n";
                    ++result.done;
                }
                else if (batchRows > 1 && statements.batchable(r.values))
                {
                    qint64 bytes = 0;
                    for (const Converted &value : r.values)
                        bytes += value.text.size();
                    waiting << Waiting { row, r.values };
                    waitingBytes += bytes;
                    // a batch ends where the user's "commit every N" falls: the
                    // commit comes after N rows, not after the batch they are in
                    const bool interval = options.commit == toImportOptions::EveryN
                                          && sinceCommit + waiting.size() >= qMax(options.every, 1);
                    if (interval || waiting.size() >= batchRows || waiting.size() * qMax(1, usedColumns) >= 20000 || waitingBytes > 2000000)
                        flush();
                }
                else
                {
                    flush();
                    one(row, r.values);
                }
                if (state->cancel)
                {
                    result.canceled = true;
                    break;
                }
                if (told.elapsed() > 200)
                {
                    told.restart();
                    emit progress(result.rows, result.rejected, result.done);
                }
            }
            if (!result.canceled)
                flush();
            if (state->cancel)
                result.canceled = true;
            if (!result.canceled && !o.reader->error().isEmpty())
                throw o.reader->error();
            if (result.canceled)
                throw QString();
            // both readings were of the load's own copy: they differ only
            // if that copy was touched
            if (options.checked.known && !read.is(options.checked))
                throw changedFile.arg(tr("the copy the load read from was changed while it ran"));
            if (loan)
            {
                // (nothing waits in a table without transactions)
                if (options.commit == toImportOptions::Never && !atOnce)
                    result.uncommitted = true;
                else
                {
                    toTestBarrier::at("import.commit");
                    if (state->cancel)
                    {
                        result.canceled = true;
                        throw QString();
                    }
                    commitNow();
                    result.committed = result.done;
                    result.committedTo = lastDoneRow;
                    result.committedSeveral = result.several;
                    result.committedExtra = result.extra;
                    result.committedUnmatched = result.unmatched;
                    committedIn = in;
                }
            }
            else
                result.committed = result.done;
        }
        catch (const CommitFailed &failed)
        {
            result.commitFailed = true;
            result.uncertainTo = lastDoneRow;
            result.error = result.committedTo > 0
                           ? tr("The commit failed: %1. The rows up to row %2 of the file are committed. Whether the database kept "
                                "the rows after it, up to row %3, is not known: look at the table before loading the file again.")
                             .arg(failed.text).arg(result.committedTo).arg(lastDoneRow)
                           : tr("The commit failed: %1. Whether the database kept the rows sent, up to row %2 of the file, is not "
                                "known: look at the table before loading the file again.").arg(failed.text).arg(lastDoneRow);
            // what the database still holds uncommitted is taken back; no row is sent again
            try
            {
                (*loan)->rollback();
            }
            catch (...)
            {
            }
        }
        catch (const QString &error)
        {
            result.error = error;
            // how far the rows went that the rollback below may not take back
            if (result.undo == UndoNotKnown && result.done > result.committed)
                result.uncertainTo = lastDoneRow;
            if (loan)
            {
                // what is not committed is taken back
                try
                {
                    (*loan)->rollback();
                }
                catch (...)
                {
                }
            }
            if (options.toFile && (result.canceled || !error.isEmpty()))
            {
                // half a script is none
                sqlFile.cancelWriting();
                result.sqlFile.clear();
                result.done = 0;
            }
        }
        catch (const std::exception &e)
        {
            result.error = QString::fromLocal8Bit(e.what());
            if (loan)
            {
                try
                {
                    (*loan)->rollback();
                }
                catch (...)
                {
                }
            }
        }
        if (options.toFile && sqlFile.isOpen() && !statements.sessionMode().isEmpty())
            sql << "SET SESSION sql_mode = @TORA_SQL_MODE;\n";
        sql.flush();
        rejects.flush();
        if (rejectFile.isOpen())
        {
            const bool forced = QCoreApplication::arguments().contains(QStringLiteral("--smoke-test"))
                                && qEnvironmentVariableIsSet("TORA_TEST_REJECT_WRITE_FAILS");
            if (forced || rejects.status() != QTextStream::Ok)
                rejectFile.cancelWriting();
            if (forced || !rejectFile.commit())
            {
                result.rejectProblem = tr("The reject file %1 could not be written whole (%2): the rows left out are not in it.")
                                       .arg(result.rejectFile, forced ? tr("made to fail by the test") : rejectFile.errorString());
                result.rejectFile.clear();
            }
        }
        if (options.toFile && sqlFile.isOpen() && result.error.isEmpty() && !result.canceled)
        {
            const bool streamed = sql.status() == QTextStream::Ok;
            if (!streamed)
                sqlFile.cancelWriting();
            if (!streamed || !sqlFile.commit())
            {
                result.error = tr("The file %1 could not be written whole (%2): no file of statements was made.")
                               .arg(options.sqlFile, sqlFile.errorString());
                result.sqlFile.clear();
                result.done = 0;
            }
        }
        {
            QMutexLocker locker(&state->lock);
            state->sub = nullptr;
            if (result.uncommitted)
            {
                state->kept = std::move(loan);
                state->holds = true;
            }
            // Include applied rows on completion and only committed rows after
            // cancellation or failure. Exclude deletes and script output.
            const qint64 to = result.error.isEmpty() && !result.canceled ? lastDoneRow : result.committedTo;
            // (an Update whose keys all matched nothing put nothing in either)
            const RowsMark &went = to == lastDoneRow ? in : committedIn;
            if (!options.toFile && options.mode != Delete && to > 0 && went.rows > 0)
            {
                state->loaded.known = true;
                state->loaded.pending = result.uncommitted;
                state->loaded.file = file;
                state->loaded.headings = headings;
                state->loaded.columns = fileColumns;
                std::sort(leftOut.begin(), leftOut.end());
                state->loaded.leftOut = leftOut;
                state->loaded.to = to;
                state->loaded.fits1252 = fits1252;
                const RowsMark &mark = to == lastDoneRow ? in : committedIn;
                state->loaded.markA = mark.a;
                state->loaded.markB = mark.b;
                state->loaded.markRows = mark.rows;
            }
        }
        loan.reset();
        result.seconds = clock.elapsed() / 1000.0;
        state->busy = false;
        emit loaded(result);
    });
}

bool toImportEngine::copyKnown() const
{
    QMutexLocker locker(&S->lock);
    return S->loaded.known && !S->loaded.pending;
}

bool toImportEngine::copyFits1252() const
{
    QMutexLocker locker(&S->lock);
    return S->loaded.fits1252;
}

bool toImportEngine::saveCopy(const QString &path, bool workbook, const toImportCopy::Text &text)
{
    if (!copyKnown())
        return false;
    return start([this, path, workbook, text, state = S]()
    {
        State::Loaded loaded;
        {
            QMutexLocker locker(&state->lock);
            loaded = state->loaded;
        }
        QString error;
        qint64 rows = 0;
        // Stage the copy in a unique sibling file and replace the destination
        // atomically. Cancellation, read errors and disk exhaustion must leave
        // the previous copy intact.
        QString part;
        {
            QTemporaryFile made(path + QString::fromLatin1(".XXXXXX.part"));
            made.setAutoRemove(false);
            if (made.open())
                part = made.fileName();
        }
        try
        {
            if (part.isEmpty())
                throw tr("No file can be written in the folder of %1.").arg(path);
            Opened o = open(loaded.file);
            if (!o.reader)
                throw o.error;
            // a workbook's copy has the name of the sheet the rows came from
            const QString sheet = loaded.file.sheet.isEmpty() ? o.sheets.value(0).name : loaded.file.sheet;
            toImportCopy copy;
            const QString refused = copy.open(part, workbook, text, sheet);
            if (!refused.isEmpty())
                throw refused;
            bool named = false;
            for (const QString &heading : std::as_const(loaded.headings))
                named = named || !heading.isEmpty();
            int width = qMax(loaded.columns, int(loaded.headings.size()));
            if (named)
            {
                QStringList headings = loaded.headings;
                while (headings.size() < width)
                    headings << QString();
                copy.headings(headings);
            }
            toImportRow row;
            RowsMark written;
            while (o.reader->next(row))
            {
                if (state->cancel)
                    throw tr("Canceled: no copy was written.");
                bool past = false;
                if (!wanted(loaded.file, row, past))
                {
                    if (past)
                        break;
                    continue;
                }
                if (row.number > loaded.to)
                    break;
                if (std::binary_search(loaded.leftOut.constBegin(), loaded.leftOut.constEnd(), row.number))
                    continue;
                written.add(row);
                // a text file has the same number of fields in every record
                if (!workbook)
                    while (row.values.size() < width)
                        row.values << toImportValue();
                copy.row(row.values);
            }
            if (!o.reader->error().isEmpty())
            {
                copy.close();
                throw o.reader->error();
            }
            rows = copy.rows();
            const QString failed = copy.close();
            if (!failed.isEmpty())
                throw failed;
            // The rows just read are those that were loaded only while the
            // source is what it was then.
            RowsMark was;
            was.a = loaded.markA;
            was.b = loaded.markB;
            was.rows = loaded.markRows;
            if (!(written == was))
                throw tr("The file has changed since it was loaded: its rows are not the rows that went into the table "
                         "any more, so no copy of them can be written.");
            std::error_code failedRename;
            std::filesystem::rename(std::filesystem::path(part.toStdU16String()), std::filesystem::path(path.toStdU16String()), failedRename);
            if (failedRename)
                throw tr("The copy could not be given its name %1 (%2): what was there is as it was.")
                      .arg(path, QString::fromStdString(failedRename.message()));
        }
        catch (const QString &e)
        {
            error = e;
            rows = 0;
            if (!part.isEmpty())
                QFile::remove(part);
        }
        state->cancel = false;
        state->busy = false;
        emit copySaved(path, rows, error);
    });
}

bool toImportEngine::uncommitted() const
{
    return S->holds;
}

bool toImportEngine::ending() const
{
    return S->ending;
}

bool toImportEngine::commit()
{
    if (!S->holds || S->busy)
        return false;
    S->ending = true;
    return start([this, state = S]()
    {
        QString error;
        try
        {
            (*state->kept)->commit();
        }
        catch (const QString &e)
        {
            error = e;
        }
        catch (...)
        {
            error = tr("The commit failed.");
        }
        state->kept.reset();
        state->holds = false;
        state->ending = false;
        {
            QMutexLocker locker(&state->lock);
            if (error.isEmpty())
                state->loaded.pending = false;
            else
                state->loaded = State::Loaded();    // what the database kept is not known
        }
        state->busy = false;
        emit transactionEnded(true, error);
    });
}

bool toImportEngine::look(const QString &table, int rows)
{
    if (!S->holds || S->busy)
        return false;
    return start([this, state = S, table, rows]()
    {
        qint64 count = -1;
        QJsonArray columns, found;
        QString error;
        try
        {
            {
                toQuery counting(*state->kept, QStringLiteral("select count(*) from ") + table, toQueryParams());
                if (!counting.eof())
                    count = QString(counting.readValue()).toLongLong();
            }
            toQuery query(*state->kept, QStringLiteral("select * from ") + table, toQueryParams());
            bool named = false;
            while (!query.eof() && found.size() < rows)
            {
                if (!named)
                {
                    for (const auto &column : query.describe())
                        columns << column.Name;
                    named = true;
                }
                QJsonArray row;
                for (qsizetype i = 0; i < columns.size(); ++i)
                    row << QString(query.readValue()).left(200);
                found << row;
            }
        }
        catch (const QString &e)
        {
            error = e;
        }
        catch (...)
        {
            error = tr("The table could not be read.");
        }
        state->busy = false;
        emit looked(count, columns, found, error);
    });
}

bool toImportEngine::rollback()
{
    if (!S->holds || S->busy)
        return false;
    S->ending = true;
    return start([this, state = S]()
    {
        QString error;
        try
        {
            (*state->kept)->rollback();
        }
        catch (const QString &e)
        {
            error = e;
        }
        catch (...)
        {
            error = tr("The rollback failed.");
        }
        state->kept.reset();
        state->holds = false;
        state->ending = false;
        {
            QMutexLocker locker(&state->lock);
            state->loaded = State::Loaded();        // the rows are taken back
        }
        state->busy = false;
        emit transactionEnded(false, error);
    });
}
