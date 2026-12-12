// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "tools/tooraclecluster.h"

#include "core/toconnection.h"
#include "core/toeventquery.h"
#include "core/tolog.h"
#include "core/tooraclefacts.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QRegularExpression>
#include <QtCore/QVariant>

namespace
{
    const char *const Known = "toOracleClusterKnown";
    const char *const Cluster = "toOracleCluster";
    const char *const Own = "toOracleClusterOwn";
    const char *const GaveUp = "toOracleClusterGaveUp";

    // A GV$ view as TOra's own cluster statements name it: with the mark kept
    const QRegularExpression &marked()
    {
        static const QRegularExpression view("(?<![A-Za-z0-9_$#])gv_?\\$[A-Za-z0-9_$#]+\\s*/\\*g\\*/", QRegularExpression::CaseInsensitiveOption);
        return view;
    }

    // A cluster statement that fails is not shown as an error: the
    // connection reads the V$ views from then on, and the log says why
    void watchErrors()
    {
        static bool watching = false;
        if (watching)
            return;
        watching = true;
        toEventQuery::setErrorFilter([](toEventQuery &query, const QString &message)
        {
            toConnection &connection = const_cast<toConnection&>(query.connection());
            // (after the way back as well: a statement may report its error
            // twice, and others were on their way when the first one failed)
            if ((!connection.property(Cluster).toBool() && !connection.property(GaveUp).toBool()) || !marked().match(query.sql()).hasMatch())
                return false;
            toOracleCluster::giveUp(connection, message);
            return true;
        });
    }

    // What was asked in the background when the connection was made
    void ask(toConnection &connection)
    {
        if (connection.property(Known).toBool())
            return;
        connection.setProperty(Cluster, false);
        connection.setProperty(Own, QString());
        if (!connection.providerIs("Oracle"))
        {
            connection.setProperty(Known, true);
            return;
        }
        toOracleFacts::Facts facts;
        if (!toOracleFacts::get(connection, &facts))
            return;     // not answered yet: one instance for now, asked again next time
        connection.setProperty(Known, true);
        connection.setProperty(Own, facts.OwnInstance);
        // The smoke test runs the cluster statements against the GV$ views of
        // a database of one instance. Only together with --smoke-test.
        const bool forced = QCoreApplication::arguments().contains("--smoke-test") && qEnvironmentVariableIsSet("TORA_TEST_FORCE_CLUSTER")
                            && !facts.OwnInstance.isEmpty();
        if (facts.Instances <= 1 && !forced)
            return;
        if (!facts.GlobalViews)
        {
            toLog::instance().append(QString::fromLatin1("%1: a cluster database of %2 instances, but its GV$ views cannot be read (%3): the V$ views of instance %4 are read")
                                     .arg(connection.description(false)).arg(facts.Instances).arg(facts.GlobalViewsError, facts.OwnInstance));
            return;
        }
        connection.setProperty(Cluster, true);
        watchErrors();
    }
}

toOracleClusterWatch &toOracleClusterWatch::instance()
{
    static toOracleClusterWatch watch;
    return watch;
}

bool toOracleCluster::is(toConnection &connection)
{
    ask(connection);
    return connection.property(Cluster).toBool() && !connection.property(GaveUp).toBool();
}

QString toOracleCluster::own(toConnection &connection)
{
    ask(connection);
    return connection.property(Own).toString();
}

void toOracleCluster::giveUp(toConnection &connection, const QString &reason)
{
    if (connection.property(GaveUp).toBool())
        return;
    connection.setProperty(GaveUp, true);
    connection.setProperty(Cluster, false);
    toLog::instance().append(QString::fromLatin1("%1: a statement on the GV$ views failed (%2): the V$ views of instance %3 are read from now on")
                             .arg(connection.description(false), reason.simplified().left(200), connection.property(Own).toString()));
    emit toOracleClusterWatch::instance().fellBack(&connection);
}

bool toOracleCluster::gaveUp(toConnection &connection)
{
    return connection.property(GaveUp).toBool();
}

QString toOracleCluster::sql(const QString &written, bool cluster)
{
    QString text = written;
    static const QRegularExpression view("(?<![A-Za-z0-9_$#])(v_?\\$[A-Za-z0-9_$#]+)(\\s*/\\*g\\*/)", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression line("^([ \\t]*)--rac", QRegularExpression::MultilineOption);
    if (!cluster)
    {
        // one instance: the text without its marks. The cluster lines are
        // taken out whole, not left as comments: they hold a bind.
        static const QRegularExpression whole("^[ \\t]*--rac[^\\n]*\\n?", QRegularExpression::MultilineOption);
        text.remove(whole);
        text.replace(view, "\\1");
        return text;
    }
    // v$name /*g*/  ->  gv$name /*g*/      sys.v_$name /*g*/  ->  sys.gv_$name /*g*/
    // (the mark stays: by it a failed statement is known as one of these)
    text.replace(view, "g\\1\\2");
    // --rac at the start of a line: the line takes part
    text.replace(line, "\\1     ");
    return text;
}

QString toOracleCluster::withInstance(const QString &written, const QString &view, const QString &condition)
{
    const QRegularExpression name("(?<![A-Za-z0-9_$#])" + QRegularExpression::escape(view) + "(?![A-Za-z0-9_$#])", QRegularExpression::CaseInsensitiveOption);
    if (!name.match(written).hasMatch())
        return QString();
    QString text = written;
    text.replace(name, "g" + view + " /*g*/");
    return text.trimmed() + "\n" + condition + "\n";
}

QString toOracleCluster::planFilter(const QString &instance, const QString &sqlId, const QString &child)
{
    static const QRegularExpression number("^[0-9]{1,10}$");
    static const QRegularExpression id("^[0-9a-z]{13}$");
    if (!number.match(instance).hasMatch() || !number.match(child).hasMatch() || !id.match(sqlId).hasMatch())
        return QString();
    return QString::fromLatin1("inst_id = %1 AND sql_id = '%2' AND child_number = %3").arg(instance, sqlId, child);
}
