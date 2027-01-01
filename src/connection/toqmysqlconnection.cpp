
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

#include "connection/toqmysqlconnection.h"
#include "core/tomysqlstatement.h"
#include "parsing/toscriptsplit.h"
#include <QtCore/QCoreApplication>
#include <QtCore/QSet>
#include <QtCore/QRegularExpression>
#include "connection/toqsqlconnection.h"
#include "connection/toqmysqlquery.h"
#include "core/tosql.h"
#include "core/utils.h"

#include <QtSql/QSqlDriver>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>

#if defined(Q_OS_WIN32)
#include <qt_windows.h>
#else
#include <dlfcn.h>
#endif

static toSQL SQLVersion("toQSqlConnection:Version",
                        "SHOW VARIABLES LIKE 'version'",
                        "Show version of the database",
                        "",
                        "QMYSQL");

static toSQL SQLListDatabases("toQSqlConnection:ListDatabases",
                              "show databases where `Database` = :f1<quote> or :f1<quote> = ''",
                              "List the available databases for a mysql connection",
                              "0300",
                              "QMYSQL");

static toSQL SQLListObjectsDatabase("toQSqlConnection:ListObjectsDatabase",
                                    "show table status from :f1<noquote> where `Name` = :f2<quote> or :f2<quote> = ''",
                                    "Get the available tables for a specific database (MySQL specific, won't work for anything else)",
                                    "0300",
                                    "QMYSQL");

static toSQL SQLListObjects("toQSqlConnection:ListObjects",
                            "show tables",
                            "Get the available tables for a connection",
                            "0300",
                            "QMYSQL");

static toSQL SQLConnectionID("toQSqlConnection:ConnectionID",
                             "SELECT connection_id()",
                             "Get a connection ID for a session",
                             "",
                             "QMYSQL");

toQMySqlConnectionImpl::toQMySqlConnectionImpl(toConnection &conn)
    : toQSqlConnectionImpl(conn)
{
}

// Opens a session of the connection under the name given: the server,
// port, database, options and login of the New Connection dialog. Throws
// the server's message when it cannot.
static QSqlDatabase openSession(toConnection const &conn, QString const &name)
{
    QSqlDatabase db = QSqlDatabase::addDatabase(conn.provider(), name);
    db.setDatabaseName(conn.database());
    QString host = conn.host();
    int pos = host.indexOf(QString(":"));
    if (pos < 0)
    {
        db.setHostName(host);
        // the Port field of the New Connection dialog
        if (conn.connectionOptions().port > 0)
            db.setPort(conn.connectionOptions().port);
    }
    else
    {
        db.setHostName(host.mid(0, pos));
        db.setPort(host.mid(pos + 1).toInt());
    }

    // An UPDATE counts the rows it found, not only those it changed: the
    // Data tab takes 0 rows as "somebody deleted the row", and a value set
    // to what it was changes none
    QString opt = QString::fromLatin1(";CLIENT_FOUND_ROWS");

    QSet<QString> options = conn.options();
    if (options.find("Compress") != options.end())
        opt += ";CLIENT_COMPRESS";
    if (options.find("Ignore Space") != options.end())
        opt += ";CLIENT_IGNORE_SPACE";
    if (options.find("No Schema") != options.end())
        opt += ";CLIENT_NO_SCHEMA";
    if (options.find("SSL") != options.end())
        opt += ";CLIENT_SSL";

    db.setConnectOptions(opt.mid(1)); // Strip first ; character

    db.open(conn.user(), conn.password());
    if (!db.isOpen())
    {
        QString t = toQMySqlConnectionSub::ErrorString(db.lastError());
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(name);
        throw t;
    }
    return db;
}

namespace
{
    // The status the server sends with each answer (SERVER_STATUS_*): the
    // protocol's own word on whether a transaction is open.
    const int InTrans = 1, AutoCommitOn = 2;

    // Qt's driver does not pass the status on. The client library it is
    // built on does, when that is MariaDB Connector/C:
    //   my_bool mariadb_get_infov(MYSQL *, enum mariadb_value, void *, ...)
    // TOra is not linked with the library. Null: the driver's library has
    // no such call.
    typedef char (*ClientInfo)(void *, int, void *, ...);
    const int ServerStatus = 30;    // MARIADB_CONNECTION_SERVER_STATUS: unsigned int
    const int ConnectionSchema = 15; // MARIADB_CONNECTION_SCHEMA: const char *

    // A function of the client library that Qt's driver is linked with. It
    // is looked up through the driver's own module, never by a library's
    // name: a library of that name on the system need not be the one whose
    // handles the driver gives out, and a call into another one reads
    // memory that is not laid out as it expects.
    QFunctionPointer clientCall(const QSqlDriver *driver, const char *symbol)
    {
        if (!driver)
            return nullptr;
        // (the driver's class lives in the module that is linked with the library)
        const void *inDriver = driver->metaObject();
#if defined(Q_OS_WIN32)
        HMODULE module = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                reinterpret_cast<LPCWSTR>(inDriver), &module) || !module)
            return nullptr;
        // the libraries the module names as its own, as Windows has loaded them for it
        const char *base = reinterpret_cast<const char *>(module);
        const IMAGE_DOS_HEADER *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(base);
        const IMAGE_NT_HEADERS *nt = reinterpret_cast<const IMAGE_NT_HEADERS *>(base + dos->e_lfanew);
        const IMAGE_DATA_DIRECTORY &imports = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if (!imports.VirtualAddress)
            return nullptr;
        for (const IMAGE_IMPORT_DESCRIPTOR *each = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR *>(base + imports.VirtualAddress);
                each->Name; ++each)
            if (HMODULE library = GetModuleHandleA(base + each->Name))
                if (FARPROC call = GetProcAddress(library, symbol))
                    return reinterpret_cast<QFunctionPointer>(call);
        return nullptr;
#else
        Dl_info module;
        if (!dladdr(inDriver, &module) || !module.dli_fname)
            return nullptr;
        // (loaded already: nothing new is opened; the search goes through the module and what it is linked with)
        void *handle = dlopen(module.dli_fname, RTLD_NOLOAD | RTLD_LAZY);
        if (!handle)
            return nullptr;
        void *call = dlsym(handle, symbol);
        dlclose(handle);
        return reinterpret_cast<QFunctionPointer>(call);
#endif
    }

    ClientInfo clientInfo(const QSqlDriver *driver)
    {
        static const ClientInfo found = reinterpret_cast<ClientInfo>(clientCall(driver, "mariadb_get_infov"));
        return found;
    }
}

void *toQMySqlConnectionSub::client()
{
    QVariant handle = Connection.driver()->handle();
    if (!handle.isValid() || (qstrcmp(handle.typeName(), "MYSQL*") != 0 && qstrcmp(handle.typeName(), "st_mysql*") != 0))
        return nullptr;
    return *static_cast<void **>(handle.data());
}

int toQMySqlConnectionSub::statusNow()
{
    const ClientInfo info = clientInfo(Connection.driver());
    if (!info)
        return -1;
    void *mysql = client();
    unsigned int flags = 0;
    if (!mysql || info(mysql, ServerStatus, &flags) != 0)
        return -1;
    return int(flags);
}

int toQMySqlConnectionSub::warningsNow()
{
    // unsigned int mysql_warning_count(MYSQL *), of the library the driver is linked with
    typedef unsigned int (*Count)(void *);
    static const Count count = reinterpret_cast<Count>(clientCall(Connection.driver(), "mysql_warning_count"));
    void *mysql = count ? client() : nullptr;
    return mysql ? int(count(mysql)) : -1;
}

QSqlError toQMySqlConnectionSub::lostAnswer()
{
    // unsigned int mysql_errno(MYSQL *) and const char *mysql_error(MYSQL *)
    typedef unsigned int (*Number)(void *);
    typedef const char *(*Text)(void *);
    static const Number number = reinterpret_cast<Number>(clientCall(Connection.driver(), "mysql_errno"));
    static const Text text = reinterpret_cast<Text>(clientCall(Connection.driver(), "mysql_error"));
    if (void *mysql = number && text ? client() : nullptr)
        if (const unsigned int code = number(mysql))
            return QSqlError(QString(), QString::fromUtf8(text(mysql)), QSqlError::ConnectionError, QString::number(code));
    // the library names no error: the session answers for itself
    QSqlQuery asked(Connection);
    if (!asked.exec(QString::fromLatin1("DO 0")))
        return asked.lastError();
    return QSqlError();
}

QString toQMySqlConnectionSub::schemaNow(bool)
{
    const ClientInfo info = clientInfo(Connection.driver());
    if (!info)
        return QString();
    void *mysql = client();
    const char *schema = nullptr;
    if (!mysql || info(mysql, ConnectionSchema, &schema) != 0 || !schema)
        return QString();
    return QString::fromUtf8(schema);
}

toConnectionSub *toQMySqlConnectionImpl::createConnection(void)
{
    // TODO shouldn't be this method reenteant?
    static QAtomicInt ID_COUNTER(0);
    int ID = ID_COUNTER.fetchAndAddAcquire(1);

    // Qt keeps one list of session names for the whole program: the name
    // carries the provider, or a session of another provider's counter
    // took it and Qt dropped the first one ("Driver not loaded")
    QString dbName = QString::fromLatin1("tora-mysql-%1").arg(ID);
    auto ret = std::make_unique<toQMySqlConnectionSub>(parentConnection(), dbName);
    ret->Functions = Functions;
    ret->Owner.call([&]
    {
        ret->Connection = openSession(parentConnection(), dbName);
        const int opened = ret->statusNow();
        // Every change waits for Commit or Rollback.
        QSqlQuery manual(ret->Connection);
        if (!manual.exec(QString::fromLatin1("SET autocommit = 0")))
            throw toQMySqlConnectionSub::ErrorString(manual.lastError());
        // The status is believed once it has been seen to follow the
        // session: autocommit on as the session opened, off after this.
        const int set = ret->statusNow();
        ret->Status = opened >= 0 && set >= 0 && (opened & AutoCommitOn) && !(set & (AutoCommitOn | InTrans));
        QSqlQuery id(ret->Connection);
        if (id.exec(QString::fromLatin1("SELECT connection_id()")) && id.next())
            ret->ConnectionID = id.value(0).toString();
        id.finish();
        ret->readTextModes();
        // (which of the two servers it is, by what it can be asked)
        ret->transactionAsked();
    });
    OpenedWith = ret->textModes();
    return ret.release();
}

void toQMySqlConnectionSub::readTextModes()
{
    QSqlQuery query(Connection);
    if (!query.exec(QString::fromLatin1("SELECT @@session.sql_mode, @@session.autocommit")) || !query.next())
    {
        TextModes = toScriptSplit::ModesUnknown;
        return;
    }
    noteAutoCommit(query.value(1).toInt() != 0);
    const QStringList modes = query.value(0).toString().toUpper().split(',', Qt::SkipEmptyParts);
    int now = 0;
    if (modes.contains(QString::fromLatin1("ANSI_QUOTES")))
        now |= toScriptSplit::AnsiQuotes;
    if (modes.contains(QString::fromLatin1("NO_BACKSLASH_ESCAPES")))
        now |= toScriptSplit::NoBackslashEscapes;
    TextModes = now;
}

void toQMySqlConnectionSub::noteAutoCommit(bool on)
{
    // Autocommit on, by a text TOra could not read (EXECUTE, a routine):
    // the next borrower's changes would be committed as they are made
    if (on)
        setAltered();
    // switching it on has committed what waited
    if (on && !AutoCommit)
        Changed = Open = Explicit = false;
    AutoCommit = on;
}

void toQMySqlConnectionSub::sessionAfter(const QString &sql)
{
    // A question of TOra's here takes the place of the user's statement in
    // what SHOW WARNINGS tells (on MySQL), so none is sent after a
    // statement that cannot have set the session's sql_mode or autocommit.
    const QString first = toScriptSplit::bare(sql, toScriptSplit::MySql, true, TextModes)
                          .section(QRegularExpression("[\\s(;]"), 0, 0, QString::SectionSkipEmpty);
    static const QSet<QString> rows = { "INSERT", "UPDATE", "DELETE", "REPLACE" };
    // They set nothing in the session. (A routine's sql_mode is its own, and
    // the caller's is back when it returns; autocommit set in a procedure stays.)
    static const QSet<QString> setNothing =
    {
        "ALTER", "ANALYZE", "CACHE", "CALL", "CHECK", "CHECKSUM", "COMMIT", "CREATE", "DEALLOCATE", "DO", "DROP", "FLUSH", "GET", "GRANT",
        "HANDLER", "INSTALL", "KILL", "LOAD", "LOCK", "OPTIMIZE", "PREPARE", "PURGE", "RELEASE", "RENAME", "REPAIR", "RESET",
        "REVOKE", "ROLLBACK", "SAVEPOINT", "START", "TRUNCATE", "UNINSTALL", "UNLOCK", "USE", "XA"
    };
    // a text that names the mode is asked about whatever it is
    bool modes = (TextModes & toScriptSplit::ModesUnknown) || sql.contains(QLatin1String("sql_mode"), Qt::CaseInsensitive);
    bool autoCommit = false;
    if (rows.contains(first))
        ;
    else if (setNothing.contains(first))
        autoCommit = first == QLatin1String("CALL");
    else if (first == QLatin1String("SET"))
    {
        // its own text tells the mode it sets, where it is plain
        const int after = toScriptSplit::textModesAfter(sql, TextModes);
        if (after & toScriptSplit::ModesUnknown)
            modes = true;
        else
        {
            TextModes = after;
            modes = false;
        }
        autoCommit = true;
    }
    else
        // EXECUTE, a block, anything else: it runs text that is not read here
        modes = autoCommit = true;
    // autocommit comes with the server's answer, where the status is had
    if (const int status = !modes && autoCommit && Status ? statusNow() : -1; status >= 0)
        noteAutoCommit(status & AutoCommitOn);
    else if (modes || autoCommit)
        readTextModes();
}

void toQMySqlConnectionSub::cancel()
{
    bool number = false;
    const qulonglong id = ConnectionID.toULongLong(&number);
    if (!number)
        throw QString::fromLatin1("The statement cannot be stopped: the id of its session is not known");

    // a session of its own, closed again at once: a session of the pool
    // could be busy, and plain KILL would end the user's session
    static QAtomicInt counter(0);
    const QString name = QString::fromLatin1("tora-mysql-cancel-%1").arg(counter.fetchAndAddRelaxed(1));
    QString problem;
    {
        QSqlDatabase db = openSession(ParentConnection, name);
        QSqlQuery kill(db);
        if (!kill.exec(QString::fromLatin1("KILL QUERY %1").arg(id)))
            problem = ErrorString(kill.lastError());
        kill.finish();
        db.close();
    }
    QSqlDatabase::removeDatabase(name);
    if (!problem.isEmpty())
        throw problem;

    // Nothing is said of the stopped statement itself: what became of it is
    // its own answer's to tell. It may have ended before the request came,
    // and what it wrote to a table without transactions, or in the earlier
    // steps of a procedure, stays.
    Utils::toStatusMessage(Changed
                           ? QObject::tr("Cancelled. What this session changed and has not committed still waits for Commit or Rollback.")
                           : QObject::tr("Cancelled."),
                           false, false);
}

bool toQMySqlConnectionSub::gone(const QSqlError &error)
{
    static const QSet<QString> codes = { "2006", "2013", "2055", "4031" };
    if (!codes.contains(error.nativeErrorCode()))
        return false;
    Broken = true;
    Changed = Open = Unsure = Explicit = false;
    return true;
}

void toQMySqlConnectionSub::keepAlive()
{
    if (!Owner.here())
        return Owner.call([this] { return keepAlive(); });
    // not while a statement runs: "Busy" is thrown, and the session left alone.
    // DO reads no table, so it opens no transaction with autocommit off
    LockingPtr<QSqlDatabase> ptr(Connection, Lock, true);
    QSqlQuery query(*ptr);
    if (!query.exec(QString::fromLatin1("DO 0")))
        gone(query.lastError());
}

void toQMySqlConnectionSub::commit()
{
    if (!Owner.here())
        return Owner.call([this] { return commit(); });
    LockingPtr<QSqlDatabase> ptr(Connection, Lock);
    QSqlQuery query(*ptr);
    const bool done = query.exec(QString::fromLatin1("COMMIT"));
    if (!done)
    {
        // a commit the server refused has not ended anything TOra knows of:
        // the session keeps saying that changes wait
        ptr.unlock();
        if (gone(query.lastError()))
            throw commitUnknown();
        throw ErrorString(query.lastError(), QString::fromLatin1("COMMIT"));
    }
    Changed = false;
    Open = false;
    Locked = false;
    Explicit = false;
}

void toQMySqlConnectionSub::rollback()
{
    if (!Owner.here())
        return Owner.call([this] { return rollback(); });
    LockingPtr<QSqlDatabase> ptr(Connection, Lock);
    QSqlQuery query(*ptr);
    const bool changed = Changed;
    const bool done = query.exec(QString::fromLatin1("ROLLBACK"));
    if (done)
    {
        Changed = false;
        Open = false;
        Explicit = false;
    }
    else
    {
        ptr.unlock();
        // the server undid what was open when it closed the session: a
        // rollback with nothing to undo has nothing to say
        if (gone(query.lastError()))
        {
            if (changed)
                throw sessionGone();
            return;
        }
        throw ErrorString(query.lastError(), QString::fromLatin1("ROLLBACK"));
    }
}

void toQMySqlConnectionSub::noteStatement(const QString &sql)
{
    toMySqlStatement::State state;
    state.Changed = Changed;
    state.Open = Open;
    state.Locked = Locked;
    state.Unsure = Unsure;
    state.AutoCommit = AutoCommit;
    state.Explicit = Explicit;
    state.MariaDb = InTransaction == 1;
    state = toMySqlStatement::note(sql, state, TextModes);
    Changed = state.Changed;
    Open = state.Open;
    Locked = state.Locked;
    Unsure = state.Unsure;
    Explicit = state.Explicit;
    Defines = state.Functions;
    // A stored function called in a query may have changed data, which then
    // waits like any change: the server says later whether a transaction is
    // open at all. (With autocommit on it is committed with the statement.)
    if (!Changed && (!AutoCommit || Explicit) && storedAmong(state.Called))
        Changed = Open = Unsure = true;
}

bool toQMySqlConnectionSub::storedAmong(const QStringList &names)
{
    if (names.isEmpty())
        return false;
    // a name in quotes is not read: it may be one
    if (names.contains(QString()) || !Functions)
        return true;
    QMutexLocker locked(&Functions->Lock);
    // Read again after half a minute, for what another connection made since
    if (!Functions->Read.isValid() || Functions->Read.elapsed() > 30000)
    {
        Functions->Names.clear();
        Functions->Known = false;
        static QAtomicInt counter(0);
        const QString name = QString::fromLatin1("tora-mysql-functions-%1").arg(counter.fetchAndAddRelaxed(1));
        try
        {
            QSqlDatabase db = openSession(ParentConnection, name);
            {
                QSqlQuery query(db);
                query.setForwardOnly(true);
                if (query.exec(QString::fromLatin1("SELECT DISTINCT UPPER(routine_name) FROM information_schema.routines WHERE routine_type = 'FUNCTION'")))
                {
                    while (query.next())
                        Functions->Names << query.value(0).toString();
                    Functions->Known = true;
                }
            }
            db.close();
            db = QSqlDatabase();
            QSqlDatabase::removeDatabase(name);
        }
        catch (const QString &)
        {
            // no session to be had: tried again after the half minute
        }
        Functions->Read.start();
    }
    // not to be read: any of the names may be one
    if (!Functions->Known)
        return true;
    for (const QString &name : names)
        if (Functions->Names.contains(name))
            return true;
    return false;
}

void toQMySqlConnectionSub::statementDone(bool executed)
{
    Stale = !executed;
    if (!Defines || !Functions)
        return;
    Defines = false;
    QMutexLocker locked(&Functions->Lock);
    Functions->Read.invalidate();
}

int toQMySqlConnectionSub::transactionBefore()
{
    if (!Status || Stale)
        return -1;
    const int status = statusNow();
    return status < 0 ? -1 : (status & InTrans) ? 1 : 0;
}

toConnection::exception::Transaction toQMySqlConnectionSub::statementFailed(const Noted &before, int openBefore, const QSqlError &error)
{
    // The statement was noted before it ran: whether it would have ended
    // the transaction (DDL, which commits first and then runs)
    const bool ends = !Open;
    // One that failed has, as a rule, not ended a transaction or made
    // changes go away: whatever waited before it still does. (A lost
    // session is told apart by gone().)
    Changed = Changed || before.Changed;
    Open = Open || before.Open;
    Locked = Locked || before.Locked;
    Explicit = Explicit || before.Explicit;
    // (the server's word on what was open counts before TOra's notes)
    if (!Changed && !Open && openBefore != 1)
        return toConnection::exception::NotSaid;
    // Not so when the server undid the transaction (a deadlock), or had
    // committed before the statement failed. The server's status says
    // which it is; without it, MariaDB can be asked.
    const int open = transactionOnServer();
    bool ended = open == 0;
    if (open < 0)
    {
        // MySQL does not, and the driver's library did not give the
        // server's status. 1213: the deadlock's victim is rolled back as a
        // whole. The others: errors of DDL that is past its commit (the
        // table is there already, is not there, a column or key likewise,
        // no right to the database).
        static const QSet<QString> rolledBack = { "1213" };
        static const QSet<QString> pastCommit = { "1007", "1008", "1044", "1050", "1051", "1060", "1061", "1091", "1146" };
        const QString code = error.nativeErrorCode();
        ended = rolledBack.contains(code) || (ends && pastCommit.contains(code));
    }
    if (ended)
        Changed = Open = Explicit = false;
    // said to the user when a transaction was there and is not any more
    if (!ended || openBefore == 0 || (openBefore < 0 && !before.Changed && !before.Open))
        return toConnection::exception::NotSaid;
    // 1213: the server's word for the victim of a deadlock, whose whole
    // transaction it rolls back. Any other way it does not say.
    return error.nativeErrorCode() == QLatin1String("1213") ? toConnection::exception::RolledBack : toConnection::exception::Ended;
}

int toQMySqlConnectionSub::transactionOnServer()
{
    if (Status)
    {
        // The status came with the last answer, unless that was an error.
        // Then a statement has to bring it: one that reads the warnings,
        // the only kind that leaves them, the errors and their counts
        // as they are for the user to read.
        int status = -1;
        if (!Stale)
            status = statusNow();
        else if (QSqlQuery reads(Connection); reads.exec(QString::fromLatin1("SHOW WARNINGS LIMIT 0")))
        {
            status = statusNow();
            Stale = false;
        }
        if (status >= 0)
            return (status & InTrans) ? 1 : 0;
    }
    return transactionAsked();
}

int toQMySqlConnectionSub::transactionAsked()
{
    if (InTransaction == 0)
        return -1;
    QSqlQuery query(Connection);
    if (query.exec(QString::fromLatin1("SELECT @@in_transaction")) && query.next())
    {
        InTransaction = 1;
        return query.value(0).toInt() != 0 ? 1 : 0;
    }
    if (InTransaction < 0 && query.lastError().text().contains(QLatin1String("Unknown system variable"), Qt::CaseInsensitive))
        InTransaction = 0; // MySQL has no such variable
    return -1;
}

bool toQMySqlConnectionSub::hasTransaction()
{
    if (!Owner.here())
        return Owner.call([this] { return hasTransaction(); });
    if (Broken)
        return false;
    if (Unsure && (Status || InTransaction != 0))
    {
        try
        {
            // not while a statement runs: then it stays unsure
            LockingPtr<QSqlDatabase> ptr(Connection, Lock, true);
            if (transactionOnServer() == 0)
                Changed = Open = Explicit = false; // it committed (or rolled back)
            Unsure = false;
        }
        catch (...)
        {
        }
    }
    return Changed;
}

int toQMySqlConnectionSub::serverTransaction()
{
    if (!Owner.here())
        return Owner.call([this] { return serverTransaction(); });
    if (Broken)
        return -1;
    try
    {
        // not while a statement runs
        LockingPtr<QSqlDatabase> ptr(Connection, Lock, true);
        return transactionOnServer();
    }
    catch (...)
    {
        return -1;
    }
}

void toQMySqlConnectionSub::readCommittedNext()
{
    if (!Owner.here())
        return Owner.call([this] { return readCommittedNext(); });
    LockingPtr<QSqlDatabase> ptr(Connection, Lock);
    QSqlQuery query(*ptr);
    const auto refused = [&](const QString &sql)
    {
        ptr.unlock();
        const QSqlError error = query.lastError();
        // a session the server closed: in the words a statement of the
        // user's gets, without the question of TOra's own that met it
        if (gone(error))
            return sessionGone() + QString::fromLatin1("\n\nERROR %1: %2").arg(error.nativeErrorCode(), ErrorString(error));
        return ErrorString(error, sql);
    };
    // Neither statement reads a table: with autocommit off the transaction
    // is still to begin after them, and the level is the one it begins with.
    const QString asks = QString::fromLatin1("SHOW VARIABLES WHERE Variable_name IN ('log_bin', 'binlog_format')");
    if (!query.exec(asks))
        throw refused(asks);
    bool logs = false, statements = false;
    while (query.next())
    {
        const QString name = query.value(0).toString(), value = query.value(1).toString();
        if (name.compare(QLatin1String("log_bin"), Qt::CaseInsensitive) == 0)
            logs = value.compare(QLatin1String("ON"), Qt::CaseInsensitive) == 0;
        else
            statements = value.compare(QLatin1String("STATEMENT"), Qt::CaseInsensitive) == 0;
    }
    static const bool smoke = QCoreApplication::arguments().contains(QStringLiteral("--smoke-test"));
    if (smoke && qEnvironmentVariableIsSet("TORA_TEST_MYSQL_LOG_STATEMENTS"))
        logs = statements = true;
    // error 1665 on every write at this level
    if (logs && statements)
        return;
    const QString sets = QString::fromLatin1("SET TRANSACTION ISOLATION LEVEL READ COMMITTED");
    if (!query.exec(sets))
        throw refused(sets);
}

void toQMySqlConnectionImpl::closeConnection(toConnectionSub *)
{

}

queryImpl* toQMySqlConnectionSub::driverQuery(toQueryAbstr *query)
{
    return new mysqlQuery(query, this);
}
