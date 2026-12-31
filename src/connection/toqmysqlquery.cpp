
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

#include "connection/toqmysqlquery.h"
#include "core/tosqlliteral.h"
#include "connection/toqmysqlprovider.h"
#include "connection/toqmysqltraits.h"
#include "connection/toqmysqlsetting.h"
#include "core/toconfiguration.h"
#include "core/tosql.h"
#include "core/tocache.h"
#include "core/utils.h"
#include "parsing/toscriptsplit.h"
#include "parsing/tsqllexer.h"

#include <QtSql/QSqlQuery>
#include <QtCore/QStringDecoder>
#include <QtCore/QDateTime>
#include <QtCore/QRegularExpression>
#include <QtSql/QSqlField>
#include <QtSql/QSqlError>

#include <algorithm>

static toSQL SQLCancel("toQSqlConnection:Cancel",
                       "KILL :f1",
                       "Cancel a connection given it's connection ID",
                       "0323",
                       "QMYSQL");

static toSQL SQLCancelM5("toQSqlConnection:Cancel",
                         "KILL QUERY :f1",
                         "",
                         "0500",
                         "QMYSQL");

using namespace ToConfiguration;

QSqlQuery* mysqlQuery::createQuery(const QString &sql)
{
    return createQuery(sql, true);
}

QSqlQuery* mysqlQuery::createQuery(const QString &sql, bool bound)
{
    QSqlQuery *ret = new QSqlQuery(Connection->Connection);
    ret->setForwardOnly(true);
    // DECIMAL as written, not rounded through a double
    ret->setNumericalPrecisionPolicy(QSql::HighPrecision);
    // before it is noted: nothing of a refused text runs or changes anything
    // (with binds it is prepared below, which takes one statement only)
    if (QString unsure; bound && query()->oneStatement() && query()->params().empty() && !isOne(ret, sql, unsure))
    {
        if (unsure.isEmpty())
            return ret;
        delete ret;
        throw toConnection::exception(unsure);
    }
    const toQMySqlConnectionSub::Noted before = Connection->noted();
    const int openBefore = Connection->transactionBefore();
    Connection->noteStatement(sql);
    Lost = QSqlError();
    bool executed;
    if (bound && !query()->params().empty())
    {
        QString s = stripBinds(sql);
        bool prepared = ret->prepare(s);
        bindParam(ret, query()->params());
        executed = ret->exec();
    }
    else
    {
        executed = ret->exec(sql);
    }
    // before anything of TOra's own is sent
    const int warnings = executed ? qMax(0, Connection->warningsNow()) : 0;
    // The driver reads the whole result at once, and takes a result that
    // was lost on the way for a statement without one. No result and no
    // count is the library's sign for an error.
    if (executed && !ret->isSelect() && ret->numRowsAffected() == -1)
    {
        Lost = Connection->lostAnswer();
        executed = !Lost.isValid();
    }
    AtStart = executed ? warnings : 0;
    Remarked.warnings += AtStart;
    Connection->statementDone(executed);
    if (!executed)
        Ended = Connection->statementFailed(before, openBefore, Lost.isValid() ? Lost : ret->lastError());
    else if (!ret->isSelect())
        Connection->sessionAfter(sql);
    return ret;
}

// Qt's driver has the server run all statements of a text. PREPARE takes one
// only, by the server's own reading, and runs nothing. What cannot be prepared
// (code, SAVEPOINT, SHOW WARNINGS) is told from a second statement by the error.
bool mysqlQuery::isOne(QSqlQuery *asked, const QString &sql, QString &unsure)
{
    if (!sql.contains(QLatin1Char(';')))
        return true;    // nothing that could end a first one
    const bool ascii = std::all_of(sql.begin(), sql.end(), [](QChar c) { return c.unicode() < 0x80; });
    // The text is sent as UTF-8. A session that takes it for another
    // character set reads letters, and what follows them, otherwise.
    if (!ascii && (!asked->exec(QString::fromLatin1("select @@character_set_client, @@character_set_connection")) || !asked->next()
                   || !asked->value(0).toString().startsWith(QLatin1String("utf8")) || !asked->value(1).toString().startsWith(QLatin1String("utf8"))))
    {
        unsure = QObject::tr("Not run: the session's character set is not utf8mb4 (SET NAMES), and it cannot be made sure that this is one statement.");
        return false;
    }
    // as digits: sql_mode has no say in how they are read
    const bool prepared = asked->exec(QString::fromLatin1("set @tora_one = _utf8mb4 0x%1").arg(QString::fromLatin1(sql.toUtf8().toHex())))
                          && asked->exec(QString::fromLatin1("prepare tora_one from @tora_one"));
    // ER_UNSUPPORTED_PS: read to its end as one, and not for PREPARE
    if (!prepared && asked->lastError().nativeErrorCode() != QLatin1String("1295"))
        return false;
    QSqlQuery after(Connection->Connection);
    if (prepared)
        after.exec(QString::fromLatin1("deallocate prepare tora_one"));
    after.exec(QString::fromLatin1("set @tora_one = null"));
    return true;
}

mysqlQuery::mysqlQuery(toQueryAbstr *query, toQMySqlConnectionSub *conn)
    : qsqlQuery(query, conn)
    , Query(NULL)
    , Connection(conn)
    , CurrentColumn(0)
    , EOQ(true)
{
}

mysqlQuery::~mysqlQuery()
{
    LockingPtr<QSqlDatabase> ptr(Connection->Connection, Connection->Lock);
    delete Query;
}

void mysqlQuery::execute(void)
{
	LockingPtr<QSqlDatabase> ptr(Connection->Connection, Connection->Lock);
	ExtraQuery = queryParam(query()->sql(), query()->params());
	QString sql = ExtraQuery.takeFirst();
	Query = createQuery(sql);
    checkQuery();
}

void mysqlQuery::execute(QString const& sql)
{
    LockingPtr<QSqlDatabase> ptr(Connection->Connection, Connection->Lock);
    Query = createQuery(sql, false);
    checkQuery();
}
void mysqlQuery::cancel(void)
{
    LockingPtr<QSqlDatabase> ptr(Connection->Connection, Connection->Lock);
    if (!Connection->ConnectionID.isEmpty())
    {
        try
        {
            toConnection const &conn = query()->connection();
            const QString &sql = toSQL::sql(SQLCancel, conn);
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

toQValue mysqlQuery::readValue(void)
{
    LockingPtr<QSqlDatabase> ptr(Connection->Connection, Connection->Lock);

    if (!Query)
        throw toConnection::exception(QString::fromLatin1("Fetching from not executed query"));
    if (EOQ)
        throw toConnection::exception(QString::fromLatin1("Tried to read past end of query"));
    if (!Failed.isEmpty())
    {
        const QString failed = Failed;
        Failed.clear();
        EOQ = true;
        delete Query;
        Query = NULL;
        throw refusal(failed);
    }

    QVariant retval;
    {
        retval = Query->value(CurrentColumn);
        if (Query->isNull(CurrentColumn))
            retval.clear();
    }

    CurrentColumn++;
    if (CurrentColumn == (unsigned int) Record.count())
    {
        CurrentColumn = 0;
        EOQ = !Query->next();
        if (EOQ)
            rowsEnded();
        // no more rows, or the server ended them with an error (a row that
        // could not be worked out, a session closed, a cancel): the row just
        // read is given, the error is said when the next one is asked for
        if (EOQ && Query->lastError().isValid())
        {
            Failed = said(Query->lastError());
            EOQ = false;
        }
    }
    if (EOQ)
    {
        delete Query;
        Query = NULL;
        if (!ExtraQuery.isEmpty())
        {
        	QString sql = ExtraQuery.takeFirst();
        	Query = createQuery(sql);
            checkQuery();
        	EOQ = false;
        }
    }

    // Dates and times as MySQL writes them, without a zone: the driver reads
    // DATETIME as a time in UTC, and to the millisecond only
    switch (retval.metaType().id())
    {
        case QMetaType::QDateTime:
        {
            const QDateTime when = retval.toDateTime();
            retval = when.toString(when.time().msec() ? QString::fromLatin1("yyyy-MM-dd HH:mm:ss.zzz") : QString::fromLatin1("yyyy-MM-dd HH:mm:ss"));
            break;
        }
        case QMetaType::QDate:
            retval = retval.toDate().toString(QString::fromLatin1("yyyy-MM-dd"));
            break;
        case QMetaType::QTime:
        {
            const QTime time = retval.toTime();
            retval = time.toString(time.msec() ? QString::fromLatin1("HH:mm:ss.zzz") : QString::fromLatin1("HH:mm:ss"));
            break;
        }
        default:
            break;
    }

    // The driver gives text that MySQL marks as binary - names from
    // information_schema, JSON - as bytes. What reads as UTF-8 text without
    // control characters is text; anything else stays bytes, shown in hex.
    if (retval.metaType().id() == QMetaType::QByteArray)
    {
        const QByteArray bytes = retval.toByteArray();
        QStringDecoder utf8(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
        const QString text = utf8(bytes);
        // and only what the text gives back byte for byte: a byte-order mark
        // is dropped by the decoder, and the bytes with it are other bytes
        bool readable = !utf8.hasError() && text.toUtf8() == bytes;
        for (const QChar c : text)
            if (c.unicode() < 0x20 && c != QLatin1Char('\n') && c != QLatin1Char('\r') && c != QLatin1Char('\t'))
            {
                readable = false;
                break;
            }
        if (readable)
            retval = text;
    }

    return toQValue::fromVariant(retval);
}

bool mysqlQuery::eof(void)
{
    return EOQ;
}

toQueryRemarks mysqlQuery::remarks()
{
    toQueryRemarks said = Remarked;
    if (said.warnings > 0)
        said.listedBy = QString::fromLatin1("SHOW WARNINGS");
    return said;
}

void mysqlQuery::rowsEnded()
{
    const int now = Connection->warningsNow();
    if (now > AtStart)
    {
        Remarked.warnings += now - AtStart;
        AtStart = now;
    }
}

unsigned long mysqlQuery::rowsProcessed(void)
{
    try
    {
        LockingPtr<QSqlDatabase> ptr(Connection->Connection, Connection->Lock, true);

        if (!Query)
            return 0L;
        return Query->numRowsAffected();
    }
    catch (...)
    {
        return 0L;
    }
}

unsigned mysqlQuery::columns(void)
{
    LockingPtr<QSqlDatabase> ptr(Connection->Connection, Connection->Lock);
    return Record.count();
}

toQColumnDescriptionList mysqlQuery::describe(void)
{
    LockingPtr<QSqlDatabase> ptr(Connection->Connection, Connection->Lock);
    toQColumnDescriptionList ret;
    if (Query && Query->isSelect())
    {
        ret = describe(Query->record());
    }
    return ret;
}

toConnection::exception mysqlQuery::refusal(const QString &message) const
{
    // 1205: the wait for a lock another session holds is over
    return toConnection::exception(message).lockWaitEnded(Code == QLatin1String("1205"));
}

QString mysqlQuery::said(const QSqlError &error)
{
    Code = error.nativeErrorCode();
    QString msg = toQMySqlConnectionSub::ErrorString(error);
    // 1317: stopped by KILL QUERY - by the Stop button, or from the
    // Sessions screen. The statement is undone, the session stays open
    if (error.nativeErrorCode() == QLatin1String("1317"))
        msg = QString::fromLatin1("Cancelled.");
    else if (Connection->gone(error))
        msg = toQSqlConnectionSub::sessionGone() + QString::fromLatin1("\n\nERROR %1: %2").arg(error.nativeErrorCode(), msg);
    else if (!error.nativeErrorCode().isEmpty())
        msg = QString::fromLatin1("ERROR %1: %2").arg(error.nativeErrorCode(), msg);
    return msg;
}

void mysqlQuery::checkQuery(void) // Must *not* call while locked
{
    if (!Query->isActive() || Lost.isValid())
    {
        // as the mysql client says it: ERROR 1064: You have an error ...
        throw refusal(said(Lost.isValid() ? Lost : Query->lastError())).ended(Ended);
    }
    // NOTE: mysql_stmt_result_metadata() sometimes returns null for statements like "show create.."
    // See QTBUG-4008.
    if (Query->isSelect() || Query->record().count())
    {
        Record = Query->record();
        EOQ = !Query->next();
        if (EOQ)
            rowsEnded();
        CurrentColumn = 0;
        if (EOQ && Query->lastError().isValid())
            throw refusal(said(Query->lastError()));
    }
    else
    {
        EOQ = true;
    }
}

toQColumnDescriptionList mysqlQuery::describe(QSqlRecord record)
{
    ColumnDescriptions.clear();
    for (int i = 0; i < record.count(); i++)
    {
        toCache::ColumnDescription desc;
        desc.AlignRight = false;
        desc.Name = record.fieldName(i);
        const QSqlField info = record.field(i);
        // Qt 6 no longer says which MySQL type a column has, only what it
        // reads it as; with the length and the digits after the point that
        // names the kind of column well enough to show
        const int length = int(info.length()), scale = int(info.precision());
        QString type;
        switch (info.metaType().id())
        {
            case QMetaType::Int:
            case QMetaType::UInt:
            case QMetaType::LongLong:
            case QMetaType::ULongLong:
            case QMetaType::Short:
            case QMetaType::UShort:
                type = QString::fromLatin1("INTEGER");
                desc.AlignRight = true;
                break;
            case QMetaType::Double:
            case QMetaType::Float:
                type = QString::fromLatin1(scale > 0 && scale < 31 ? "DECIMAL" : "DOUBLE");
                desc.AlignRight = true;
                break;
            case QMetaType::QDate:
                type = QString::fromLatin1("DATE");
                break;
            case QMetaType::QTime:
                type = QString::fromLatin1("TIME");
                break;
            case QMetaType::QDateTime:
                type = QString::fromLatin1("DATETIME");
                // the driver holds a moment to the millisecond, rounded
                desc.Rounded = scale > 3 && scale < 31;
                break;
            case QMetaType::QByteArray:
                type = QString::fromLatin1(length < 0 || length > 65535 ? "BLOB" : "BINARY");
                break;
            default:
                // 31 is the server's "no fixed number of digits": a text made by an expression has it
                type = QString::fromLatin1(scale > 0 && scale < 31 ? "DECIMAL" : "VARCHAR");
                desc.AlignRight = scale > 0 && scale < 31;
                break;
        }
        if (length > 0 && type != QLatin1String("DATE") && type != QLatin1String("DATETIME") && type != QLatin1String("TIME"))
            type += scale > 0 && scale < 31 ? QString::fromLatin1("(%1,%2)").arg(length).arg(scale) : QString::fromLatin1("(%1)").arg(length);
        desc.Datatype = type;
        desc.Null = !info.requiredStatus();
        ColumnDescriptions.append(desc);
    }
    return ColumnDescriptions;
}

QString mysqlQuery::stripBinds(const QString &in)
{
    BindParams.clear();
    QString retval;
    std::unique_ptr <SQLLexer::Lexer> lexer = LexerFactTwoParmSing::Instance().create("MySQLLexer", "", "toCustomLexer");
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

void mysqlQuery::bindParam(QSqlQuery *q, toQueryParams const &params)
{
    Q_ASSERT_X(BindParams.size() <= params.size()
               , qPrintable(__QHERE__)
               , qPrintable(QString("Bind variables mismatch: %1 vs. %2").arg(BindParams.size()).arg(params.size())));
    for (int i = 0; i < BindParams.size(); i++)
    {
        q->bindValue(BindParams.at(i), params.at(i).displayData());
        TLOG(6, toDecorator, __HERE__) << "	Binding " << BindParams.at(i) << " <= " << params.at(i).displayData() << std::endl;
    }
}

QStringList mysqlQuery::queryParam(const QString &in, toQueryParams &params)
{
    bool useBinds = toConfigurationNewSingle::Instance().option(MySQL::UseBindsBool).toBool();
    QString sql, allDatabases;
    toQueryParams::const_iterator cpar = params.constBegin();
    toQueryParams filteredParams;

    std::unique_ptr <SQLLexer::Lexer> lexer = LexerFactTwoParmSing::Instance().create("MySQLGuiLexer", "", "toCustomLexer");
    lexer->setStatement(in);

    SQLLexer::Lexer::token_const_iterator start = lexer->begin();
    while (start->getTokenType() != SQLLexer::Token::X_EOF)
    {
    	QString str = start->getText();
        // each bind variable takes the next value, a name used twice too:
        // one value too few was read past the end of the list
        if ((start->getTokenType() == SQLLexer::Token::L_BIND_VAR
                || (start->getTokenType() == SQLLexer::Token::L_BIND_VAR_WITH_PARAMS && !str.contains("alldatabases")))
                && cpar == params.constEnd())
            throw toConnection::exception("Not all bind variables supplied");
        switch (start->getTokenType())
        {
            case SQLLexer::Token::L_BIND_VAR:
                if (useBinds)
                {
                    BindParams << str;
                    filteredParams << *cpar;
                } else {
                    str = toSqlLiteral::text(toSqlLiteral::MySql, *cpar, Connection->textModes());
                }
                cpar++;
            	break;
            case SQLLexer::Token::L_BIND_VAR_WITH_PARAMS:
            {
                QString text = start->getText();                                // ":f1<alldatabases>", ":f1<varchar,noquote>" or ":f1<int>"
                QString name = text.left(text.indexOf('<'));                    // ":f1"
                QString bindname = name.mid(1);                                 // "f1"
				QString option = text.mid(text.indexOf('<') + 1); 
				option.chop(1);                                                 //  "alldatabases" or "varchar,noquote"
				QStringList options = option.split(',');
                QString name2 = name.leftJustified(text.length(), ' ');         // ":f1             " space padded

                if (options.contains("alldatabases"))
                {
                	allDatabases = name;
                	str = name2;
                } else if (options.contains("noquote")) {
                	str = *cpar;
                	cpar++;
                } else if (options.contains("backquote")) {
                	// a backtick in the name doubled: it ended the name
                	str = '`' + QString(*cpar).replace(QChar('`'), QLatin1String("``")) + '`';
                	cpar++;
                } else if (useBinds) {
                	BindParams << name;
                	str = name2;
                	filteredParams << *cpar;
                	cpar++;
                } else {
            		if (cpar == params.end())
            			throw toConnection::exception("Not all bind variables supplied");
            		if ((*cpar).isNull())
            		{
            			str = QString::fromLatin1("NULL");
            		}
            		else if ((*cpar).isInt() || (*cpar).isDouble())
            		{
            			str = QString(*cpar);
            		} else
            			str = toSqlLiteral::text(toSqlLiteral::MySql, *cpar, Connection->textModes());
            		cpar++;
            	}

            	break;
            }
            default: // do nothing
                break;
        }
        start++;
        sql.append(str);
    }

    QStringList ret;

    if (allDatabases.isEmpty())
    {
    	ret << sql;
    } else {
    	QStringList databases = query()->connection().getCache().userList(toCache::DATABASES);
    	for (const auto databasesCopy = databases; const QString &database : databasesCopy)
    	{
    		QString new_sql(sql);
    		new_sql.replace(allDatabases, database);
    		ret << new_sql;
    	}
    }
    params = filteredParams;
    return ret;
}
