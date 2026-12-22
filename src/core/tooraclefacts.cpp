// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "core/tooraclefacts.h"
#include "core/utils.h"

#include "core/toconnection.h"
#include "core/toconnectionsubloan.h"
#include "core/todbaviews.h"
#include "core/tolog.h"
#include "core/toquery.h"

#include <QtCore/QAtomicInt>
#include <QtCore/QCoreApplication>
#include <QtCore/QHash>
#include <QtCore/QMutex>
#include <QtCore/QThread>
#include <QtCore/QThreadPool>
#include <QtCore/QWaitCondition>

namespace
{
    struct State
    {
        bool Done = false;
        bool Told = false;      // the interface's thread was told "not yet" once (logged once)
        toOracleFacts::Facts Facts;
    };

    QMutex Lock;
    QWaitCondition Changed;
    QHash<const toConnection*, State> Known;
    QAtomicInt OnInterface;

    bool onInterfaceThread()
    {
        return QCoreApplication::instance() && QThread::currentThread() == QCoreApplication::instance()->thread();
    }

    // One statement, its first value; the database's answer in error when it fails
    bool ask(toConnection &connection, const QString &sql, QStringList *values, QString *error)
    {
        if (onInterfaceThread())
            OnInterface.fetchAndAddRelaxed(1);
        try
        {
            toConnectionSubLoan loan(connection);
            toQuery query(loan, sql, toQueryParams());
            const int columns = qMax(1, int(query.columns()));
            if (!query.eof())
                for (int c = 0; c < columns; ++c)
                {
                    const QString value = (QString) query.readValue();
                    if (values)
                        *values << value;
                }
            return true;
        }
        catch (const QString &thrown)
        {
            if (error)
                *error = thrown.simplified().left(200);
        }
        catch (...)
        {
            if (error)
                *error = QString::fromLatin1("unknown error");
        }
        return false;
    }

    // Whether the views can be read: no row is read from any of them
    bool readable(toConnection &connection, const QString &prefix, const QStringList &names, QString *error = nullptr)
    {
        QStringList parts;
        for (const QString &name : names)
            parts << QString::fromLatin1("SELECT 1 FROM %1%2 WHERE 1 = 0").arg(prefix, name.toLower());
        return ask(connection, QString::fromLatin1("SELECT COUNT(*) FROM (%1)").arg(parts.join(" UNION ALL ")), nullptr, error);
    }

    toOracleFacts::Facts questions(toConnection &connection)
    {
        toOracleFacts::Facts facts;
        // the DBA_ views: all of them in one question, the usual case; else,
        // for a login with some of them granted one by one, each
        const QStringList &views = toDbaViews::views();
        if (readable(connection, "sys.dba_", views))
            facts.DbaViews = views;
        else if (readable(connection, "sys.dba_", QStringList() << "OBJECTS"))
            for (const QString &name : views)
                if (readable(connection, "sys.dba_", QStringList() << name))
                    facts.DbaViews << name;
        // the instances
        QStringList values;
        if (ask(connection, QString::fromLatin1("SELECT (SELECT COUNT(*) FROM gv$instance), SYS_CONTEXT('USERENV', 'INSTANCE') FROM dual"), &values, nullptr)
                && values.size() >= 2)
        {
            facts.Instances = values.at(0).toInt();
            facts.OwnInstance = values.at(1).trimmed();
        }
        // what the database can store: TOra speaks UTF-8 to the client, which converts
        QStringList set;
        if (ask(connection, QString::fromLatin1("SELECT value FROM nls_database_parameters WHERE parameter = 'NLS_CHARACTERSET'"), &set, nullptr)
                && !set.isEmpty())
            facts.CharacterSet = set.at(0).trimmed().toUpper();
        // the GV$ views, where they will be read: a cluster (and the smoke
        // test's run of the cluster statements against one instance)
        const bool forced = QCoreApplication::arguments().contains("--smoke-test") && qEnvironmentVariableIsSet("TORA_TEST_FORCE_CLUSTER");
        if (facts.Instances > 1 || (forced && !facts.OwnInstance.isEmpty()))
        {
            QStringList names;
            for (const QString &name : toOracleFacts::globalViews())
                names << name.mid(3);       // without "gv$"
            facts.GlobalViews = readable(connection, "gv$", names, &facts.GlobalViewsError);
            if (QCoreApplication::arguments().contains("--smoke-test") && qEnvironmentVariableIsSet("TORA_TEST_GV_UNREADABLE"))
            {
                facts.GlobalViews = false;
                facts.GlobalViewsError = QString::fromLatin1("ORA-00942: table or view does not exist (the smoke test's)");
            }
        }
        return facts;
    }
}

const QStringList &toOracleFacts::globalViews()
{
    static const QStringList list =
    {
        "gv$session", "gv$process", "gv$session_wait", "gv$session_connect_info", "gv$transaction", "gv$locked_object",
        "gv$access", "gv$open_cursor", "gv$sql", "gv$sql_plan", "gv$sql_plan_statistics_all", "gv$sqltext_with_newlines"
    };
    return list;
}

void toOracleFacts::start(toConnection &connection)
{
    if (!connection.providerIs("Oracle"))
        return;
    {
        QMutexLocker locker(&Lock);
        if (Known.contains(&connection))
            return;
        Known.insert(&connection, State());
    }
    toConnection *asked = &connection;
    // the connection stays until this has ended
    const toConnectionUse use = toConnectionUse::ifOpen(connection);
    if (!use.held())
    {
        QMutexLocker locker(&Lock);
        Known.remove(&connection);
        Changed.wakeAll();
        return;
    }
    QThreadPool::globalInstance()->start([asked, use]
    {
        toTestBarrier::at("facts.start");
        Facts facts;
        try
        {
            facts = questions(*asked);
        }
        catch (...)
        {
        }
        QMutexLocker locker(&Lock);
        const auto state = Known.find(asked);
        if (state != Known.end())
        {
            state->Facts = facts;
            state->Done = true;
        }
        Changed.wakeAll();
        locker.unlock();
        // A database that is not Unicode keeps only the characters of its own
        // set; the others it stores as "?" without a word. Said once, on connecting.
        static const QStringList whole = { "AL32UTF8", "UTF8", "UTFE" };
        if (!facts.CharacterSet.isEmpty() && !whole.contains(facts.CharacterSet))
        {
            const QString set = facts.CharacterSet;
            QMetaObject::invokeMethod(qApp, [set]
            {
                Utils::toStatusMessage(QCoreApplication::translate("toOracleFacts",
                                       "This database stores text in the character set %1: a character that set does not have is stored as \"?\".").arg(set),
                                       false, false);
            }, Qt::QueuedConnection);
        }
    });
}

bool toOracleFacts::get(const toConnection &connection, Facts *facts)
{
    if (!connection.providerIs("Oracle"))
        return false;
    QMutexLocker locker(&Lock);
    auto state = Known.find(&connection);
    if (state == Known.end())
    {
        // a connection made in a way that did not start them
        locker.unlock();
        start(const_cast<toConnection&>(connection));
        locker.relock();
        state = Known.find(&connection);
        if (state == Known.end())
            return false;
    }
    if (!state->Done && onInterfaceThread())
    {
        if (!state->Told)
        {
            state->Told = true;
            toLog::instance().append(QString::fromLatin1("%1: what the login can read is not known yet; this list is read as for a login without the DBA_ views")
                                     .arg(connection.description(false)));
        }
        return false;
    }
    while (!state->Done)
    {
        Changed.wait(&Lock);
        state = Known.find(&connection);
        if (state == Known.end())
            return false;
    }
    if (facts)
        *facts = state->Facts;
    return true;
}

bool toOracleFacts::known(const toConnection &connection)
{
    if (!connection.providerIs("Oracle"))
        return true;
    QMutexLocker locker(&Lock);
    const auto state = Known.constFind(&connection);
    return state != Known.constEnd() && state->Done;
}

void toOracleFacts::forget(const toConnection &connection)
{
    // not waited for: the lookup holds a use of the connection and finds
    // its entry gone
    QMutexLocker locker(&Lock);
    Known.remove(&connection);
    Changed.wakeAll();
}

int toOracleFacts::askedOnInterfaceThread()
{
    return OnInterface.loadRelaxed();
}
