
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

#include "connection/toqpsqlquery.h"
#include "connection/toqpsqlprovider.h"
#include "connection/toqpsqlquery.h"
#include "connection/toqpsqlconnection.h"
#include "core/tosql.h"
#include "core/tocache.h"
#include "core/utils.h"
#include "parsing/tsqllexer.h"


#include <QtSql/QSqlQuery>
#include <QtSql/QSqlField>
#include <QtSql/QSqlError>
#include <QtSql/QSqlResult>

#ifdef TORA_HAVE_LIBPQ
#include "connection/topgrows.h"
#include <libpq-fe.h>
#endif

#include <QtCore/QCoreApplication>

namespace
{
    // Without libpq the values are what Qt's driver makes of them. The smoke
    // test has a build with libpq read them the same way.
    bool asQtGives()
    {
#ifdef TORA_HAVE_LIBPQ
        static const bool smoke = QCoreApplication::arguments().contains(QStringLiteral("--smoke-test"));
        return smoke && qEnvironmentVariableIsSet("TORA_TEST_PG_WITHOUT_LIBPQ");
#else
        return true;
#endif
    }
}


// Only attempt to cancel a query using a secondary connection if we
// didn't build with the postgres api.
// Opening a second connection has drawbacks and can fail to
// successfully cancel queries if there is any problem getting a
// second connection, causing crashes.
static toSQL SQLCancelPg("toQSqlConnection:Cancel",
                         "SELECT pg_cancel_backend(:pid)",
                         "",
                         "0800",
                         "QPSQL");

QSqlQuery* psqlQuery::createQuery(const QString &sql, bool bound)
{
    LockingPtr<QSqlDatabase> ptr(Connection->Connection, Connection->Lock);

    // BEGIN or a savepoint first, as toQPSqlConnectionSub says
    Connection->beforeStatement(*ptr, sql);
    if (bound && query()->oneStatement())
        if (const QString why = notOne(sql); !why.isEmpty())
        {
            Connection->afterStatement(*ptr, true, sql);
            throw toConnection::exception(why);
        }
    QSqlQuery *ret = new QSqlQuery(*ptr);
    ret->setForwardOnly(true);
    // numeric as the text of its digits: as a double it lost them
    ret->setNumericalPrecisionPolicy(QSql::HighPrecision);
    bool executed;
    if (bound && !query()->params().empty())
    {
        QString s = stripBinds(sql);
        executed = ret->prepare(s);
        bindParam(ret, query()->params());
        executed = executed && ret->exec();
    }
    else
    {
        executed = ret->exec(sql);
    }
    // the error is kept by the query: what afterStatement runs does not touch it
    const QString said = Connection->afterStatement(*ptr, !executed, sql);
    Statement = Connection->statement();
    if (!said.isEmpty())
    {
        delete ret;
        throw said;
    }
    return ret;
}

// Qt's driver has the server run all statements of a text. Parsed for a
// prepared statement, a text is one statement or an error (42601), and nothing
// of it runs.
QString psqlQuery::notOne(const QString &sql)
{
    if (!sql.contains(QLatin1Char(';')))
        return QString();   // nothing that could end a first one
#ifdef TORA_HAVE_LIBPQ
    if (PGconn *session = Connection->handle())
    {
        PGresult *parsed = PQprepare(session, "", sql.toUtf8().constData(), 0, nullptr);
        QString why;
        if (PQresultStatus(parsed) != PGRES_COMMAND_OK)
        {
            const QString message = QString::fromUtf8(parsed ? PQresultErrorMessage(parsed) : PQerrorMessage(session)).trimmed();
            why = said(QSqlError(QString(), message.isEmpty() ? QStringLiteral("The statement could not be sent.") : message,
                                 QSqlError::StatementError, QString::fromLatin1(PQresultErrorField(parsed, PG_DIAG_SQLSTATE))));
        }
        PQclear(parsed);
        return why;
    }
#else
    Q_UNUSED(sql);
#endif
    return QObject::tr("Not run: this TOra was built without PostgreSQL's library, and cannot have the server make sure that this is one statement.");
}

psqlQuery::psqlQuery(toQueryAbstr *query, toQPSqlConnectionSub *conn)
    : queryImpl(query)
    , Query(NULL)
    , Connection(conn)
    , CurrentColumn(0)
    , EOQ(true)

{
}

psqlQuery::~psqlQuery()
{
#ifdef TORA_HAVE_LIBPQ
    if (Pg)
    {
        if (!EOQ && Failed.isEmpty())
        {
            try
            {
                Connection->cancel();
            }
            catch (...)
            {
            }
        }
        LockingPtr<QSqlDatabase> ptr(Connection->Connection, Connection->Lock);
        const bool unread = !EOQ && Failed.isEmpty();
        // after the cancel the server ends the rows at once
        Pg->finish();
        Pg.reset();
        if (unread)
            Connection->afterRows(*ptr, Statement, false);
        Connection->afterRead(*ptr, Statement);
        return;
    }
#endif
    if (!Query)
        return;
    // Rows come as the server sends them: with some unread the driver reads
    // all that is left before the session can go on. The server is told to
    // stop sending first.
    if (!EOQ)
    {
        try
        {
            Connection->cancel();
        }
        catch (...)
        {
        }
    }
    // the session's next statement may start on another thread meanwhile
    LockingPtr<QSqlDatabase> ptr(Connection->Connection, Connection->Lock);
    const bool unread = !EOQ;
    delete Query;
    if (unread)
        Connection->afterRows(*ptr, Statement, false);
    Connection->afterRead(*ptr, Statement);
}

void psqlQuery::execute(void)
{
#ifdef TORA_HAVE_LIBPQ
    if (query()->kept() && Connection->handle() && !asQtGives())
    {
        keptExecute(query()->sql());
        return;
    }
#endif
    Query = createQuery(query()->sql());
    checkQuery();
}

bool psqlQuery::streams()
{
    return Pg != nullptr;
}

QString psqlQuery::mayHaveWritten()
{
    return Connection->mayHaveWritten(query()->sql());
}

bool psqlQuery::undo(QString &why)
{
#ifdef TORA_HAVE_LIBPQ
    if (Pg)
    {
        // rows still to come: the server is told to stop sending first
        if (!EOQ && Failed.isEmpty())
        {
            try
            {
                Connection->cancel();
            }
            catch (...)
            {
            }
        }
        LockingPtr<QSqlDatabase> ptr(Connection->Connection, Connection->Lock);
        Pg->finish();
        Pg.reset();
        EOQ = true;
        Failed.clear();
        // at the last row the statement has ended on the server too: it is
        // undone all the same
        return Connection->undoStatement(*ptr, Statement, why);
    }
#endif
    why = QObject::tr("the statement's rows are not read in the background");
    return false;
}

void psqlQuery::keptExecute(const QString &sql)
{
#ifdef TORA_HAVE_LIBPQ
    LockingPtr<QSqlDatabase> ptr(Connection->Connection, Connection->Lock);
    Connection->beforeStatement(*ptr, sql);
    Statement = Connection->statement();
    // (with bind values the text goes in a form that takes one only)
    if (query()->oneStatement() && query()->params().empty())
        if (const QString why = notOne(sql); !why.isEmpty())
        {
            Connection->afterStatement(*ptr, true, sql);
            throw toConnection::exception(why);
        }
    QString text = sql;
    QVector<QByteArray> values;
    if (!query()->params().empty())
    {
        // bound by name as bindParam() binds them: a name given twice takes
        // the later value
        QStringList names;
        text = toPgRows::positional(stripBinds(sql), &names);
        for (const QString &name : std::as_const(names))
        {
            const qsizetype at = BindParams.lastIndexOf(name);
            if (at < 0 || at >= qsizetype(query()->params().size()))
            {
                Connection->afterStatement(*ptr, true, sql);
                throw toConnection::exception(QString::fromLatin1("No value is given for the bind variable %1.").arg(name));
            }
            values.append(query()->params().at(int(at)).displayData().toUtf8());
        }
    }
    Pg = std::make_unique<toPgRows>(Connection->handle());
    QString problem;
    bool refused = false;
    if (!Pg->send(text, values, &problem, &refused))
    {
        if (refused)
        {
            // reading on would bring the whole result into memory: the
            // session is given up unread
            Pg->abandon();
            Pg.reset();
            Connection->setBroken();
            throw toConnection::exception(QObject::tr(
                "The session was lost: its rows could not be read within the memory limit. The uncommitted work of its transaction "
                "is rolled back by the server. Whether the statement ran to its end is not known, and what a rollback does not undo "
                "(a sequence's values, a notification already delivered, changes outside the database) may have happened."));
        }
        Pg.reset();
        Connection->afterStatement(*ptr, true, sql);
        throw toConnection::exception(problem);
    }
    const toPgRows::Next first = Pg->next();
    const bool failed = first == toPgRows::Error;
    const QString said = Connection->afterStatement(*ptr, failed, sql);
    if (failed)
    {
        const QString message = saidKept();
        Pg.reset();
        throw refusal(message);
    }
    if (!said.isEmpty())
    {
        Pg.reset();
        throw toConnection::exception(said);
    }
    CurrentColumn = 0;
    EOQ = first != toPgRows::Row;
    if (EOQ)
        Connection->afterRead(*ptr, Statement);
#else
    Q_UNUSED(sql);
#endif
}

QString psqlQuery::saidKept()
{
#ifdef TORA_HAVE_LIBPQ
    return said(QSqlError(QString(), Pg->message(), QSqlError::StatementError, Pg->sqlState()));
#else
    return QString();
#endif
}

void psqlQuery::execute(QString const& sql)
{
    Query = createQuery(sql, false);
    checkQuery();
}

void psqlQuery::cancel(void)
{
    if (!Connection->ConnectionID.isEmpty())
    {
        try
        {
            toConnection const &conn = query()->connection();
            const QString &sql = toSQL::sql(SQLCancelPg, conn);
            if (!sql.isEmpty() && sql != "native")
            {
                toConnectionSubLoan c(const_cast<toConnection&>(conn));
                toQuery(c, sql, toQueryParams() << Connection->ConnectionID);
            }
            else
            {
                // don't lock here or deadlock while waiting
                // for query to finish
                QSqlDatabase *c = const_cast<QSqlDatabase *>(&(Connection->Connection));
                //TODO PgSQL only? native_cancel(c->driver());
            }
        }
        catch (...)
        {
            TLOG(1, toDecorator, __HERE__) << "	Ignored exception." << std::endl;
        }
    }
}

toQValue psqlQuery::readValue(void)
{
    if (!Failed.isEmpty())
    {
        const QString failed = Failed;
        Failed.clear();
        EOQ = true;
        throw refusal(failed);
    }
    if (!Query && !Pg)
        throw toConnection::exception(QString::fromLatin1("Fetching from not executed query"));
    if (EOQ)
        throw toConnection::exception(QString::fromLatin1("Tried to read past end of query"));

    LockingPtr<QSqlDatabase> ptr(Connection->Connection, Connection->Lock);
#ifdef TORA_HAVE_LIBPQ
    if (Pg)
    {
        const QVariant value = Pg->value(int(CurrentColumn));
        if (++CurrentColumn == unsigned(Pg->columns()))
        {
            CurrentColumn = 0;
            const toPgRows::Next next = Pg->next();
            if (next == toPgRows::Error)
            {
                // the row just read is given, the error when the next is asked for
                Failed = saidKept();
                Connection->afterRows(*ptr, Statement, true);
            }
            else if (next == toPgRows::End)
            {
                EOQ = true;
                Connection->afterRead(*ptr, Statement);
            }
        }
        return toQValue::fromVariant(value);
    }
#endif
    QVariant retval;
    {
        retval = Query->value(CurrentColumn);
        if (Query->isNull(CurrentColumn))
            retval.clear();
        else
            asSent(retval);
    }

    CurrentColumn++;
    if (CurrentColumn == (unsigned int) Record.count())
    {
        CurrentColumn = 0;
        EOQ = !Query->next();
        // no more rows, or the server ended them with an error (a row that
        // could not be worked out, a session closed, a cancel): the row just
        // read is given, the error is said when the next one is asked for
        if (EOQ && Query->lastError().isValid())
        {
            Failed = said(Query->lastError());
            EOQ = false;
            delete Query;
            Query = NULL;
            Connection->afterRows(*ptr, Statement, true);
        }
    }
    if (EOQ)
    {
        delete Query;
        Query = NULL;
        Connection->afterRead(*ptr, Statement);
    }

    return toQValue::fromVariant(retval);
}

void psqlQuery::asSent(QVariant &value)
{
#ifdef TORA_HAVE_LIBPQ
    // Qt makes a QDateTime of a timestamp (to the millisecond, in the
    // computer's zone), a QDate of a date (none of 'infinity', and a year
    // BC without its era) and a QUuid of a uuid: these are shown as the
    // server sent them, as psql shows them
    if (asQtGives())
        return;
    switch (Record.field(CurrentColumn).metaType().id())
    {
        case QMetaType::QDate:
        case QMetaType::QDateTime:
        case QMetaType::QTime:
        case QMetaType::QUuid:
            break;
        default:
            return;
    }
    const QVariant handle = Query->result()->handle();
    // Qt names the type by libpq's struct: pg_result*
    if (!handle.isValid() || (QByteArray(handle.typeName()) != "pg_result*" && QByteArray(handle.typeName()) != "PGresult*"))
        return;
    const PGresult *result = *static_cast<PGresult * const *>(handle.constData());
    if (!result)
        return;
    // one row a result while rows are read one at a time, else all of them
    const int row = PQntuples(result) == 1 ? 0 : Query->at();
    if (row < 0 || row >= PQntuples(result) || PQgetisnull(result, row, CurrentColumn))
        return;
    value = QString::fromUtf8(PQgetvalue(result, row, CurrentColumn));
#else
    Q_UNUSED(value);
#endif
}

bool psqlQuery::eof(void)
{
    return EOQ;
}

unsigned long psqlQuery::rowsProcessed(void)
{
    try
    {
        LockingPtr<QSqlDatabase> ptr(Connection->Connection, Connection->Lock, true);
#ifdef TORA_HAVE_LIBPQ
        // the rows a change touched, also one that returns them (RETURNING);
        // nothing for a query, as Qt's driver
        if (Pg)
            return Pg->columns() && !Pg->changedRows() ? 0L : (unsigned long)Pg->affected();
#endif
        if (!Query)
            return 0L;
        return Query->numRowsAffected();
    }
    catch (...)
    {
        return 0L;
    }
}

unsigned psqlQuery::columns(void)
{
    LockingPtr<QSqlDatabase> ptr(Connection->Connection, Connection->Lock);
#ifdef TORA_HAVE_LIBPQ
    if (Pg)
        return unsigned(Pg->columns());
#endif
    return Record.count();
}

toQColumnDescriptionList psqlQuery::describe(void)
{
    LockingPtr<QSqlDatabase> ptr(Connection->Connection, Connection->Lock);
    toQColumnDescriptionList ret;
#ifdef TORA_HAVE_LIBPQ
    if (Pg)
    {
        if (Pg->columns() == 0)
            return ret;
        // the fields as Qt's driver would describe them
        QSqlRecord record;
        QVector<int> types;
        for (int i = 0; i < Pg->columns(); ++i)
        {
            QSqlField field(Pg->names().at(i));
            field.setLength(Pg->lengthOf(i));
            field.setPrecision(Pg->precisionOf(i));
            record.append(field);
            types.append(int(Pg->typeOf(i)));
        }
        return describe(record, &types);
    }
#endif
    if (Query && Query->isSelect())
    {
        ret = describe(Query->record());
    }
    return ret;
}

toConnection::exception psqlQuery::refusal(const QString &message) const
{
    // 55P03: the wait for a lock another session holds is over (lock_timeout)
    return toConnection::exception(message).state(State).lockWaitEnded(State == QLatin1String("55P03"));
}

QString psqlQuery::said(const QSqlError &error)
{
    State = error.nativeErrorCode();
    if (error.nativeErrorCode() == QLatin1String("57014"))
        return QString::fromLatin1("Cancelled.");
    QString msg = toQPSqlConnectionSub::ErrorString(error).trimmed();
    if (!error.nativeErrorCode().isEmpty() && !msg.contains(error.nativeErrorCode()))
        msg += QString::fromLatin1(" (SQLSTATE %1)").arg(error.nativeErrorCode());
    if (Connection->gone(error))
        msg = toQSqlConnectionSub::sessionGone() + QString::fromLatin1("\n\n") + msg;
    return msg;
}

void psqlQuery::checkQuery(void) // Must *not* call while locked
{
    LockingPtr<QSqlDatabase> ptr(Connection->Connection, Connection->Lock);
    if (!Query->isActive())
    {
        // as psql says it: ERROR:  relation "x" does not exist, with the
        // SQLSTATE. 57014: stopped by a cancel request - the Stop button,
        // or pg_cancel_backend() from elsewhere
        throw refusal(said(Query->lastError()));
    }

    if (Query->isSelect())
    {
        Record = Query->record();
        EOQ = !Query->next();
        CurrentColumn = 0;
        if (EOQ && Query->lastError().isValid())
            throw refusal(said(Query->lastError()));
    }
    else
    {
        EOQ = true;
    }
    // no rows to read, or none at all
    if (EOQ)
        Connection->afterRead(*ptr, Statement);
}

toQColumnDescriptionList psqlQuery::describe(QSqlRecord record, const QVector<int> *types)
{
    ColumnDescriptions.clear();
    // The number of each column's type is asked of libpq: Qt gave it as
    // QSqlField::typeID() and no longer does (6.8, where it reads -1), so
    // every type was "UNKNOWN(-1)"
#ifdef TORA_HAVE_LIBPQ
    const PGresult *result = nullptr;
    if (Query && Query->result())
    {
        const QVariant handle = Query->result()->handle();
        if (handle.isValid() && (QByteArray(handle.typeName()) == "pg_result*" || QByteArray(handle.typeName()) == "PGresult*"))
            result = *static_cast<PGresult * const *>(handle.constData());
    }
#endif
    for (unsigned int i = 0; i < record.count(); i++)
    {
        toCache::ColumnDescription desc;
        desc.Name = record.fieldName(i);
        desc.AlignRight = false;
        int size = 1;

        QSqlField info = record.field(desc.Name);
        desc.Datatype = QString::fromLatin1("TBD(DATATYPE)");
        int type = -1;
#ifdef TORA_HAVE_LIBPQ
        if (types)
            type = types->value(int(i), -1);
        else if (result && int(i) < PQnfields(result))
            type = int(PQftype(result, int(i)));
#else
        Q_UNUSED(types);
        QT_WARNING_PUSH
        QT_WARNING_DISABLE_DEPRECATED
        type = info.typeID();   // what a Qt before 6.8 knows
        QT_WARNING_POP
#endif
        switch (type)
        {
            case BOOLOID:
                desc.Datatype = QString::fromLatin1("BOOLOID");
                break;
            case BYTEAOID:
                desc.Datatype = QString::fromLatin1("BYTEAOID");
                break;
            case CHAROID:
                desc.Datatype = QString::fromLatin1("CHAROID");
                break;
            case NAMEOID:
                desc.Datatype = QString::fromLatin1("NAMEOID");
                break;
            case INT8OID:
                desc.Datatype = QString::fromLatin1("INT8OID");
                desc.AlignRight = true;   // numbers stand on the right, as with the other databases
                break;
            case INT2OID:
                desc.Datatype = QString::fromLatin1("INT2OID");
                desc.AlignRight = true;   // numbers stand on the right, as with the other databases
                break;
            case INT2VECTOROID:
                desc.Datatype = QString::fromLatin1("INT2VECTOROID");
                break;
            case INT4OID:
                desc.Datatype = QString::fromLatin1("INT4OID");
                desc.AlignRight = true;   // numbers stand on the right, as with the other databases
                break;
            case REGPROCOID:
                desc.Datatype = QString::fromLatin1("REGPROCOID");
                break;
            case TEXTOID:
                desc.Datatype = QString::fromLatin1("TEXTOID");
                break;
            case OIDOID:
                desc.Datatype = QString::fromLatin1("OIDOID");
                break;
            case TIDOID:
                desc.Datatype = QString::fromLatin1("TIDOID");
                break;
            case XIDOID:
                desc.Datatype = QString::fromLatin1("XIDOID");
                break;
            case CIDOID:
                desc.Datatype = QString::fromLatin1("CIDOID");
                break;
            case OIDVECTOROID:
                desc.Datatype = QString::fromLatin1("OIDVECTOROID");
                break;
            case POINTOID:
                desc.Datatype = QString::fromLatin1("POINTOID");
                break;
            case LSEGOID:
                desc.Datatype = QString::fromLatin1("LSEGOID");
                break;
            case PATHOID:
                desc.Datatype = QString::fromLatin1("PATHOID");
                break;
            case BOXOID:
                desc.Datatype = QString::fromLatin1("BOXOID");
                break;
            case POLYGONOID:
                desc.Datatype = QString::fromLatin1("POLYGONOID");
                break;
            case LINEOID:
                desc.Datatype = QString::fromLatin1("LINEOID");
                break;
            case FLOAT4OID:
                desc.Datatype = QString::fromLatin1("FLOAT4OID");
                desc.AlignRight = true;   // numbers stand on the right, as with the other databases
                break;
            case FLOAT8OID:
                desc.Datatype = QString::fromLatin1("FLOAT8OID");
                desc.AlignRight = true;   // numbers stand on the right, as with the other databases
                break;
            case ABSTIMEOID:
                desc.Datatype = QString::fromLatin1("ABSTIMEOID");
                break;
            case RELTIMEOID:
                desc.Datatype = QString::fromLatin1("RELTIMEOID");
                break;
            case TINTERVALOID:
                desc.Datatype = QString::fromLatin1("TINTERVALOID");
                break;
            case UNKNOWNOID:
                desc.Datatype = QString::fromLatin1("UNKNOWNOID");
                break;
            case CIRCLEOID:
                desc.Datatype = QString::fromLatin1("CIRCLEOID");
                break;
            case CASHOID:
                desc.Datatype = QString::fromLatin1("CASHOID");
                break;
            case MACADDROID:
                desc.Datatype = QString::fromLatin1("MACADDROID");
                break;
            case INETOID:
                desc.Datatype = QString::fromLatin1("INETOID");
                break;
            case CIDROID:
                desc.Datatype = QString::fromLatin1("CIDROID");
                break;
            case BPCHAROID:
                desc.Datatype = QString::fromLatin1("BPCHAROID");
                break;
            case VARCHAROID:
                desc.Datatype = QString::fromLatin1("VARCHAROID");
                break;
            case DATEOID:
                desc.Datatype = QString::fromLatin1("DATEOID");
                break;
            case TIMEOID:
                desc.Datatype = QString::fromLatin1("TIMEOID");
                break;
            case TIMESTAMPOID:
                desc.Datatype = QString::fromLatin1("TIMESTAMPOID");
                break;
            case TIMESTAMPTZOID:
                desc.Datatype = QString::fromLatin1("TIMESTAMPTZOID");
                break;
            case INTERVALOID:
                desc.Datatype = QString::fromLatin1("INTERVALOID");
                break;
            case TIMETZOID:
                desc.Datatype = QString::fromLatin1("TIMETZOID");
                break;
            case BITOID:
                desc.Datatype = QString::fromLatin1("BITOID");
                break;
            case VARBITOID:
                desc.Datatype = QString::fromLatin1("VARBITOID");
                break;
            case NUMERICOID:
                desc.Datatype = QString::fromLatin1("NUMERICOID");
                desc.AlignRight = true;   // numbers stand on the right, as with the other databases
                break;
            case REFCURSOROID:
                desc.Datatype = QString::fromLatin1("REFCURSOROID");
                break;
            default:
                desc.Datatype = QString::fromLatin1("UNKNOWN(%1)").arg(type);
                break;
        }

        if (info.length() > size)
        {
            desc.Datatype += QString::fromLatin1(" (");
            if (info.length() % size == 0)
                desc.Datatype += QString::number(info.length() / size);
            else
                desc.Datatype += QString::number(info.length());
            if (info.precision() > 0)
            {
                desc.Datatype += QString::fromLatin1(",");
                desc.Datatype += QString::number(info.precision());
            }
            desc.Datatype += QString::fromLatin1(")");
        }
        // the driver does not know this of a query's column: unknown is not "refuses NULL"
        desc.Null = info.requiredStatus() != QSqlField::Required;
        // a time as Qt made it is held to the millisecond; the column may hold six digits
        desc.Rounded = asQtGives() && (info.metaType().id() == QMetaType::QDateTime || info.metaType().id() == QMetaType::QTime);
        ColumnDescriptions.append(desc);
    }
    return ColumnDescriptions;
}

QString psqlQuery::stripBinds(const QString &in)
{
    BindParams.clear();
    QString retval;
    // TODO: no PostgreSQL Lexer ATM
    std::unique_ptr <SQLLexer::Lexer> lexer = LexerFactTwoParmSing::Instance().create("MySQLGuiLexer", "", "toCustomLexer");
    lexer->setStatement(in);

    SQLLexer::Lexer::token_const_iterator start = lexer->begin();
    while (start->getTokenType() != SQLLexer::Token::X_EOF)
    {
        switch (start->getTokenType())
        {
            case SQLLexer::Token::L_BIND_VAR:
                retval += start->getText();
                BindParams << start->getText();
                break;
            case SQLLexer::Token::L_BIND_VAR_WITH_PARAMS:
                {
                    QString l1 = start->getText();
                    QString l2 = l1.left( l1.indexOf('<'));
                    QString l3 = l2.leftJustified( l1.length(), ' ');
                    BindParams << l2;
                    retval += l3;
                }
                break;
            default:
                retval += start->getText();
                //no break here
        }
        start++;
    }
    return retval;
}

void psqlQuery::bindParam(QSqlQuery *q, toQueryParams const &params)
{
    Q_ASSERT_X(BindParams.size() <= params.size()
               , qPrintable(__QHERE__)
               , qPrintable(QString("Bind variables mismatch: %1 vs. %2").arg(BindParams.size()).arg(params.size())));
    if (BindParams.size() > params.size())
        throw QString("The statement has %1 bind variables and %2 values were given").arg(BindParams.size()).arg(params.size());
    for (int i = 0; i < BindParams.size(); i++)
    {
        q->bindValue(BindParams.at(i), params.at(i).displayData());
        TLOG(6, toDecorator, __HERE__) << "	Binding " << BindParams.at(i) << " <= " << params.at(i).displayData() << std::endl;
    }
}

