// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "tools/tooraclecluster.h"

#include "core/toconnection.h"
#include "core/toconnectionsubloan.h"
#include "core/toquery.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QRegularExpression>
#include <QtCore/QVariant>

namespace
{
    const char *const Known = "toOracleClusterKnown";
    const char *const Cluster = "toOracleCluster";
    const char *const Own = "toOracleClusterOwn";

    // One question for a connection: how many instances are open, and which is ours
    void ask(toConnection &connection)
    {
        if (connection.property(Known).toBool())
            return;
        connection.setProperty(Known, true);
        connection.setProperty(Cluster, false);
        connection.setProperty(Own, QString());
        if (!connection.providerIs("Oracle"))
            return;
        try
        {
            toConnectionSubLoan loan(connection);
            toQuery query(loan, QString::fromLatin1("SELECT (SELECT COUNT(*) FROM gv$instance), SYS_CONTEXT('USERENV', 'INSTANCE') FROM dual"), toQueryParams());
            if (!query.eof())
            {
                const int instances = ((QString) query.readValue()).toInt();
                const QString own = ((QString) query.readValue()).trimmed();
                connection.setProperty(Cluster, instances > 1);
                connection.setProperty(Own, own);
            }
        }
        catch (...)
        {
            // GV$INSTANCE not readable: the V$ statements, as on one instance
        }
        // The smoke test runs the cluster statements against the GV$ views of
        // a database of one instance. Only together with --smoke-test.
        if (QCoreApplication::arguments().contains("--smoke-test") && qEnvironmentVariableIsSet("TORA_TEST_FORCE_CLUSTER")
                && !connection.property(Own).toString().isEmpty())
            connection.setProperty(Cluster, true);
    }
}

bool toOracleCluster::is(toConnection &connection)
{
    ask(connection);
    return connection.property(Cluster).toBool();
}

QString toOracleCluster::own(toConnection &connection)
{
    ask(connection);
    return connection.property(Own).toString();
}

QString toOracleCluster::sql(const QString &written, bool cluster)
{
    QString text = written;
    static const QRegularExpression view("(?<![A-Za-z0-9_$#])(v_?\\$[A-Za-z0-9_$#]+)\\s*/\\*g\\*/", QRegularExpression::CaseInsensitiveOption);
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
    // v$name /*g*/  ->  gv$name          sys.v_$name /*g*/  ->  sys.gv_$name
    text.replace(view, "g\\1");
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
    text.replace(name, "g" + view);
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
