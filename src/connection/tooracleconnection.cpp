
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

#undef  TORA_MAKE_DLL
#ifndef TORA_DLL
#define TORA_DLL
#endif
#ifndef TROTL_DLL
#define TROTL_DLL
#endif

#include "connection/tooracleconnection.h"
#include "connection/tooraclequery.h"

#include "core/toconnectionlife.h"
#include "core/topasswordmask.h"
#include "core/toconf.h"       // TOAPPNAME
#include "core/toconfiguration.h"
#include "core/toraversion.h"
#include "core/tologger.h"
#include "main/tooraclesetting.h"

#include "trotl.h"
#include "trotl_convertor.h"
#include "trotl_describe.h"

#include <QtCore/QScopedValueRollback>
#include <QtCore/QThread>
#include <QtCore/QVariant>
#include <QInputDialog>
#include <QLineEdit>
#include <QApplication>
#include <iomanip>

_Noreturn void ReThrowException(const ::trotl::OciException &exc)
{
    TLOG(5, toDecorator, __HERE__)
            << "Exception thrown, what:" << exc.what() << std::endl
            << toPasswordMask::mask(QString::fromUtf8(exc.get_sql())) << std::endl
            << "--------------------------------------------------------------------------------"
            << std::endl;

    toConnection::exception ret(QString::fromUtf8(exc.get_mesg()), exc.parse_offset(), exc.line(), exc.column());
    // ORA-30006: the time of a FOR UPDATE WAIT is over
    ret.lockWaitEnded(exc.get_code() == 30006);
    throw ret;
}

_Noreturn void ReThrowInSession(const ::trotl::OciException &exc)
{
    // The session is gone: what helps is what to do next. The server's own
    // line stays, the statement that happened to meet it does not.
    switch (exc.get_code())
    {
        case 28: case 1012: case 2396: case 2399: case 3113: case 3114: case 3135:
        {
            TLOG(5, toDecorator, __HERE__) << "Session lost, what:" << exc.what() << std::endl;
            const QString server = QString::fromUtf8(exc.get_mesg()).split('\n', Qt::SkipEmptyParts).value(0).trimmed();
            throw toConnection::exception(QObject::tr("The server closed this session: it was ended, it was idle for longer than "
                                                      "the server allows, or the server restarted. What it had not committed is lost. "
                                                      "Run the statement again: TOra opens a new session.")
                                          + QString::fromLatin1("\n\n") + server);
        }
        default:
            ReThrowException(exc);
    }
}

toOracleConnectionImpl::toOracleConnectionImpl(toConnection &conn, ::trotl::OciEnv &env)
    : toConnection::connectionImpl(conn)
    , _env(env)
{
}

namespace
{
    // Without SQL*Net the login finds its database by ORACLE_SID
    class toOracleSid
    {
        public:
            explicit toOracleSid(const toConnection &connection)
                : _set(!connection.options().contains("SQL*Net"))
            {
                if (!_set)
                    return;
                _before = qgetenv("ORACLE_SID");
                qputenv("ORACLE_SID", connection.database().toLatin1());
            }
            ~toOracleSid()
            {
                if (_set)
                    qputenv("ORACLE_SID", _before);
            }
            toOracleSid(const toOracleSid &) = delete;
            toOracleSid &operator=(const toOracleSid &) = delete;
        private:
            bool _set;
            QByteArray _before;
    };
}

bool toOracleConnectionImpl::changeExpiredPassword(const QString &expired, unsigned mode)
{
    Q_ASSERT(QThread::currentThread() == qApp->thread());
    // a statement started while the question is open
    if (_asks)
        throw qApp->translate("toOracleConnection", "The password of %1 has expired. Answer TOra's question for a new one, then do this again.")
        .arg(parentConnection().user());
    const QScopedValueRollback<bool> asks(_asks, true);

    bool ok = false;
    const QString newpass = QInputDialog::getText(
                                Utils::toQMainWindow(),
                                qApp->translate("toOracleConnection", "Password expired"),
                                qApp->translate("toOracleConnection", "Enter new password"),
                                QLineEdit::Password,
                                QString(),
                                &ok);
    if (!ok)
        return false;

    const QString newpass2 = QInputDialog::getText(
                                 Utils::toQMainWindow(),
                                 qApp->translate("toOracleConnection", "Password expired"),
                                 qApp->translate("toOracleConnection", "Enter password again for confirmation"),
                                 QLineEdit::Password,
                                 QString(),
                                 &ok);
    if (!ok)
        return false;

    if (newpass2 != newpass)
        throw qApp->translate("toOracleConnection", "The two passwords doesn't match");

    // this login only changes the password: the version is not read in it
    const toOracleSid sid(parentConnection());
    delete new ::trotl::OciLogin(_env,
                                 ::trotl::LoginAndPChangePara(
                                     parentConnection().user().toUtf8().constData(),
                                     expired.toUtf8().constData(),
                                     newpass.toUtf8().constData(),
                                     parentConnection().database().toUtf8().constData()
                                 ),
                                 (ub4) mode);
    parentConnection().passwordChanged(newpass);
    return true;
}

void toOracleConnectionImpl::askLater(const QString &expired, unsigned mode)
{
    const toConnectionUse use = toConnectionUse::ifOpen(parentConnection());
    if (!use.held())
        return;
    // (use: this belongs to the connection)
    toConnectionDispatch::post([this, use, expired, mode]
    {
        // open already, or answered since that session failed
        if (_asks || parentConnection().password() != expired)
            return;
        QString problem;
        try
        {
            if (changeExpiredPassword(expired, mode))
                Utils::toStatusMessage(qApp->translate("toOracleConnection", "The password was changed. What needed it can be done again."), false, false);
        }
        catch (const ::trotl::OciException &exc)
        {
            problem = QString::fromUtf8(exc.get_mesg());
        }
        catch (const QString &text)
        {
            problem = text;
        }
        if (!problem.isEmpty())
            TOMessageBox::information(Utils::toQMainWindow(), qApp->translate("toOracleConnection", "Password expired"),
                                      qApp->translate("toOracleConnection", "The password was not changed.") + "\n" + problem);
    });
}

toOracleEnvironment::toOracleEnvironment()
    : alloc(new ::trotl::OciEnvAlloc)
    , env(nullptr)
{
    try
    {
        env = new ::trotl::OciEnv(*alloc);
    }
    catch (...)
    {
        delete alloc;
        throw;
    }
}

toOracleEnvironment::~toOracleEnvironment()
{
    // its error handle, then the environment with all that is left in it
    try
    {
        delete env;
    }
    catch (...)
    {
    }
    try
    {
        delete alloc;
    }
    catch (...)
    {
    }
}

toConnectionSub* toOracleConnectionImpl::createConnection(void)
{
    std::unique_ptr<toOracleEnvironment> environment;
    ::trotl::OciConnection *conn = NULL;
    ::trotl::OciLogin *login = NULL;

    QSet<QString> options = parentConnection().options();

    const toOracleSid sid(parentConnection());
    try
    {
        environment.reset(new toOracleEnvironment);
        int session_mode = OCI_DEFAULT;
        if (options.find("SYS_OPER") != options.end())
            session_mode = OCI_SYSOPER;
        else if (options.find("SYS_DBA") != options.end())
            session_mode = OCI_SYSDBA;
#ifdef OCI_SYSASM
        else if (options.find("SYS_ASM") != options.end())
            session_mode = OCI_SYSASM;
#endif

        do
        {
            /* TODO
               if (!sqlNet)
               conn->server_attach();
               else
            */
            QString user = parentConnection().user();
            QString pass = parentConnection().password();

            try
            {
                // TODO what does _login destructor? and where is it?
                /*::trotl::OciLogin */ login = new ::trotl::OciLogin(*environment->env,
                        ::trotl::LoginPara(
                            user.isEmpty() ? "" : user.toUtf8().constData(),
                            pass.isEmpty() ? "" : pass.toUtf8().constData(),
                            parentConnection().database().toUtf8().constData()
                        ),
                        (ub4) session_mode);
                conn = new ::trotl::OciConnection(*environment->env, *login);

                TLOG(5, toDecorator, __HERE__) << "Oracle database version: "
                                               << ::std::hex << ::std::showbase << ::std::setw(10)
                                               << ::std::setfill('0') << ::std::internal
                                               << login->_server._version << ::std::endl
                                               << login->_server._version_string << ::std::endl
                                               << login->_server.versionNumber() << "."
                                               << login->_server.releaseNumber() << "."
                                               << login->_server.updateNumber() << "."
                                               << login->_server.portReleaseNumber() << "."
                                               << login->_server.portUpdateNumber()
                                               << ::std::dec << ::std::endl;
            }
            catch (const ::trotl::OciException &exc)
            {
                TLOG(5, toDecorator, __HERE__) << "TODO: catch" << std::endl << __HERE__ << std::endl;

                if (exc.get_code() != 28001)
                    throw exc;
                if (QThread::currentThread() != qApp->thread())
                {
                    askLater(pass, session_mode);
                    throw qApp->translate("toOracleConnection", "The password of %1 has expired, and this needed a new session. Nothing was done. "
                                          "Give TOra a new password when it asks, then do this again.").arg(user);
                }
                if (!changeExpiredPassword(pass, session_mode))
                    throw exc;
                // the next turn logs in with the new one
            } // catch (const ::trotl::OciException &exc)
        }
        while (!conn);
    }
    catch (const ::trotl::OciException &exc)
    {
        delete conn;
        // (a session that was begun ends before its environment goes)
        try
        {
            delete login;
        }
        catch (...)
        {
        }
        ReThrowException(exc);
    }

    try
    {
        QString alterSessionSQL = QString::fromLatin1("ALTER SESSION SET NLS_DATE_FORMAT = '");
        alterSessionSQL += toConfigurationNewSingle::Instance().option(ToConfiguration::Oracle::ConfDateFormat).toString();
        alterSessionSQL += QString::fromLatin1("'");
        oracleQuery::trotlQuery date(*conn, qPrintable(alterSessionSQL));
    }
    catch (...)
    {
        TLOG(5, toDecorator, __HERE__)
                << "Failed to set new default date format for session: "
                << toConfigurationNewSingle::Instance().option(ToConfiguration::Oracle::ConfDateFormat).toString()
                << std::endl;
        Utils::toStatusMessage(QObject::tr("Failed to set new default date format for session: %1")
                               .arg(toConfigurationNewSingle::Instance().option(ToConfiguration::Oracle::ConfDateFormat).toString()));
    }

    try
    {
        QString alterSessionSQL = QString::fromLatin1("ALTER SESSION SET NLS_TIMESTAMP_FORMAT = '");
        alterSessionSQL += toConfigurationNewSingle::Instance().option(ToConfiguration::Oracle::ConfTimestampFormat).toString();
        alterSessionSQL += QString::fromLatin1("'");
        oracleQuery::trotlQuery timestmp(*conn, qPrintable(alterSessionSQL));
        // a timestamp with a time zone: the same, and its offset, so that it is the instant it was
        const QString withZone = QString::fromLatin1("ALTER SESSION SET NLS_TIMESTAMP_TZ_FORMAT = '%1 TZH:TZM'")
                                 .arg(toConfigurationNewSingle::Instance().option(ToConfiguration::Oracle::ConfTimestampFormat).toString());
        oracleQuery::trotlQuery timestmpTz(*conn, qPrintable(withZone));
    }
    catch (::trotl::OciException const& e)
    {
        TLOG(5, toDecorator, __HERE__)
                << "Failed to set new default timestmp format for session: "
                << toConfigurationNewSingle::Instance().option(ToConfiguration::Oracle::ConfTimestampFormat).toString()
                << std::endl
                << e.what();
        Utils::toStatusMessage(QObject::tr("Failed to set new default timestamp format for session: %1")
                               .arg(toConfigurationNewSingle::Instance().option(ToConfiguration::Oracle::ConfTimestampFormat).toString()));
    }
    catch (...)
    {
        TLOG(5, toDecorator, __HERE__)
                << "Failed to set new default timestmp format for session: "
                << toConfigurationNewSingle::Instance().option(ToConfiguration::Oracle::ConfTimestampFormat).toString()
                << std::endl;
        Utils::toStatusMessage(QObject::tr("Failed to set new default timestamp format for session: %1")
                               .arg(toConfigurationNewSingle::Instance().option(ToConfiguration::Oracle::ConfTimestampFormat).toString()));
    }

    try
    {
        oracleQuery::trotlQuery info(*conn,
                                     "BEGIN\n"
                                     "  SYS.DBMS_APPLICATION_INFO.SET_CLIENT_INFO('TOra " TORAVERSION
                                     " (http://tora.sf.net)"
                                     "');\n"
                                     "  SYS.DBMS_APPLICATION_INFO.SET_MODULE('TOra','Access Database');\n"
                                     "END;");
    }
    catch (::trotl::OciException const& e)
    {
        TLOG(5, toDecorator, __HERE__) << "Failed to set client info for session:\n" << e.what();
    }
    catch (...)
    {
        TLOG(5, toDecorator, __HERE__) << "Failed to set client info for session\n";
    }

    return new toOracleConnectionSub(conn, login, environment.release());
}

void toOracleConnectionImpl::closeConnection(toConnectionSub *)
{
}

toOraclePhysical::~toOraclePhysical()
{
    // (from a value's destructor too: nothing may leave it)
    try
    {
        delete conn;
    }
    catch (...)
    {
    }
    try
    {
        delete login;
    }
    catch (...)
    {
    }
    delete environment;
}

toOracleConnectionSub::toOracleConnectionSub(::trotl::OciConnection *conn, ::trotl::OciLogin *login, toOracleEnvironment *environment)
    : _physical(std::make_shared<toOraclePhysical>(conn, login, environment))
    , _conn(conn)
    , _hasTransactionStat(new ::trotl::SqlStatement(*_conn, "select nvl2(dbms_transaction.local_transaction_id, 1, 0) from dual"))
    , _hasTransaction(NO_TRANSACTION)
{
}

toOracleConnectionSub::~toOracleConnectionSub()
{
    delete _hasTransactionStat;
    // The session at the database ends here, unless values read through it
    // are still held: then with the last of them (toOraclePhysical)
}

void toOracleConnectionSub::cancel()
{
    try
    {
        // Send only the break here. The worker resets the session via trotl
        // after ORA-01013. An earlier reset can leave the break pending for the
        // next statement.
        _conn->cancel();
    }
    catch (const ::trotl::OciException &exc)
    {
        ReThrowException(exc);
    }

    TLOG(0, toDecorator, __HERE__) << ":oracleConn::cancel(conn=" <<_conn << ", Query=" << Query << ")" << std::endl;
}

void toOracleConnectionSub::close()
{
}

void toOracleConnectionSub::keepAlive()
{
    // OCIPing: one round trip, no statement, no transaction
    try
    {
        _conn->ping();
    }
    catch (const ::trotl::OciException &exc)
    {
        if (exc.is_critical())
            Broken = true;
    }
}

void toOracleConnectionSub::commit()
{
    try
    {
        _conn->commit();
    }
    catch (const ::trotl::OciException &exc)
    {
        if (exc.is_critical())
            Broken = true;
        // What became of the transaction is not known from here (Oracle
        // rolls back at some errors and not at others): the database is
        // asked the next time somebody wants to know
        _hasTransaction = exc.is_critical() ? NO_TRANSACTION : DIRTY_FLAG;
        ReThrowException(exc);
    }
    _hasTransaction = NO_TRANSACTION;
}

void toOracleConnectionSub::rollback()
{
    try
    {
        _conn->rollback();
    }
    catch (const ::trotl::OciException &exc)
    {
        if (exc.is_critical())
            Broken = true;
        // What became of the transaction is not known from here (Oracle
        // rolls back at some errors and not at others): the database is
        // asked the next time somebody wants to know
        _hasTransaction = exc.is_critical() ? NO_TRANSACTION : DIRTY_FLAG;
        ReThrowException(exc);
    }
    _hasTransaction = NO_TRANSACTION;
}

QString toOracleConnectionSub::version()
{
    QString ver("%1%2");
    return ver
           .arg((int)_physical->login->_server.versionNumber(), 2, 10, QChar('0'))
           .arg((int)_physical->login->_server.releaseNumber(), 2, 10, QChar('0'));
}

toQueryParams toOracleConnectionSub::sessionId()
{
    toQueryParams retval;
    return retval << _physical->login->sid() << _physical->login->serial();
}

bool toOracleConnectionSub::hasTransaction()
{
    // NOTE: do not use OCI_ATTR_TRANSACTION_IN_PROGRESS, it is Oracle 12c feature
    if (_hasTransaction != DIRTY_FLAG)
        return _hasTransaction;
    try
    {
        int i;
        *_hasTransactionStat >> i;
        _hasTransaction = i ? HAS_TRANSACTION : NO_TRANSACTION;
        return i;
    }
    catch (const ::trotl::OciException &exc)
    {
        // a session the server closed holds no transaction; the statement that found it closed has said so
        if (exc.is_critical())
        {
            Broken = true;
            _hasTransaction = NO_TRANSACTION;
            return false;
        }
        ReThrowException(exc);
    }
}

queryImpl * toOracleConnectionSub::createQuery(toQueryAbstr *query)
{
    _hasTransaction = DIRTY_FLAG;
    return new oracleQuery(query, this);
}

toQAdditionalDescriptions* toOracleConnectionSub::decribe(toCache::ObjectRef const& objectName)
{
    toQAdditionalDescriptions *retval = new toQAdditionalDescriptions();
    ::trotl::Describe *d = ::trotl::Describe::createDescription(*_conn, qPrintable(objectName.toString()));

    switch (d->whatIsThis())
    {
        case ::trotl::Describe::O_SYNONYM:
            retval->insert("TOOLTIP", QString(d->toString().c_str()));
            break;
        case ::trotl::Describe::O_PUBLIC_SYNONYM:
            retval->insert("TOOLTIP", QString(d->toString().c_str()));
            break;
        case ::trotl::Describe::O_VIEW:
        case ::trotl::Describe::O_TABLE:
            {
                retval->insert("TOOLTIP", QString(d->toString().c_str()));

                toQColumnDescriptionList targetCols;
                std::vector<trotl::DescribeColumn*> &sourceCols = (d->whatIsThis() == ::trotl::Describe::O_VIEW) ?
                        static_cast<trotl::DescribeView*>(d)->_columns :
                        static_cast<trotl::DescribeTable*>(d)->_columns;
                for (::trotl::DescribeColumn *dc : std::as_const(sourceCols))
                {
                    targetCols.append(toCache::ColumnDescription());
                    toCache::ColumnDescription &lastColumn = targetCols.last();
                    lastColumn.Name = dc->_name.c_str();
                    lastColumn.Null = dc->_is_null;
                    lastColumn.Datatype = dc->typeName().c_str();
                    lastColumn.ToolTip = dc->toString().c_str();
                }
                retval->insert("COLUMNLIST", QVariant::fromValue(targetCols));
            }
            break;
        case ::trotl::Describe::O_COLUMN:
            retval->insert("TOOLTIP", QString(d->toString().c_str()));
            break;
        case ::trotl::Describe::O_TYPE:
            retval->insert("TOOLTIP", QString(d->toString().c_str()));
            break;
        case ::trotl::Describe::O_SEQUENCE:
            retval->insert("TOOLTIP", QString(d->toString().c_str()));
            break;
        case ::trotl::Describe::O_PROCEDURE:
            retval->insert("TOOLTIP", QString(d->toString().c_str()));
            break;
        case ::trotl::Describe::O_FUNCTION:
            retval->insert("TOOLTIP", QString(d->toString().c_str()));
            break;
        case ::trotl::Describe::O_PACKAGE:
            retval->insert("TOOLTIP", QString(d->toString().c_str()));
            break;
        default:
            break;
    }

    delete d;
    return retval;
}

toCache::ObjectRef toOracleConnectionSub::resolve(toCache::ObjectRef const& objectName)
{
    toCache::ObjectRef retval;
    retval.context = objectName.context;
    try
    {
        // TODO set context as current schema
        //toQAdditionalDescriptions *descr = new toQAdditionalDescriptions();
        ::trotl::Describe *d = ::trotl::Describe::createDescription(*_conn, qPrintable(objectName.toString()));
        switch (d->whatIsThis())
        {
            case ::trotl::Describe::O_SYNONYM:
            case ::trotl::Describe::O_PUBLIC_SYNONYM:
                {
                    trotl::DescribeSynonym *s = static_cast<trotl::DescribeSynonym*>(d);
                    retval.first = s->_schema.c_str();
                    retval.second= s->_name.c_str();
                    if (!s->_link.empty())
                    {
                        retval.second += "@";
                        retval.second += s->_link.c_str();
                    }
                }
                break;
            default:
                break;
        }
        delete d;
    }
    catch (trotl::OciException const &exc)
    {
        // ignore OCI exception here (object to be described does not exist)
        if (exc.is_critical())
            Broken = true;
    }
    return retval;
}

