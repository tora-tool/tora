// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QtCore/QDir>
#include <QtCore/QList>
#include <QtCore/QMap>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QVariant>

/** The order in which the Oracle clients found on a machine are tried at the
 * start; the first that loads is the one TOra uses.
 *
 *  1. the client that comes inside TOra, when a build carries one
 *  2. the folder set in Preferences (Oracle home)
 *  3. ORACLE_HOME of the environment, a full client or an Instant Client
 *  4. full clients: on Windows the registered Oracle homes
 *  5. Instant Clients found on PATH (the loader's paths elsewhere) and in the
 *     usual places
 *
 * ORACLE_HOME goes before the registered homes as it does for Oracle's own
 * tools: set in the environment, it is what the user asked for this time.
 */
namespace toOracleClientOrder
{
    struct Choice
    {
        int Index;      // into the list given
        QString Why;    // "the folder set in Preferences", for the log
    };

    inline QList<Choice> order(const QList<QMap<QString, QVariant> > &found, const QString &oracleProvider,
                               const QString &preferences, const QString &oracleHome)
    {
        QList<Choice> result;
        QList<int> taken;
        const auto same = [](const QString &a, const QString &b)
        {
            if (a.isEmpty() || b.isEmpty())
                return false;
#ifdef Q_OS_WIN32
            return QDir(a).absolutePath().compare(QDir(b).absolutePath(), Qt::CaseInsensitive) == 0;
#else
            return QDir(a).absolutePath() == QDir(b).absolutePath();
#endif
        };
        const auto take = [&](const QString &why, const auto &wanted)
        {
            for (int i = 0; i < found.size(); ++i)
                if (found.at(i).value("PROVIDER").toString() == oracleProvider && !taken.contains(i) && wanted(found.at(i)))
                {
                    taken << i;
                    result << Choice { i, why };
                }
        };
        typedef QMap<QString, QVariant> Client;
        take("the client that comes with TOra", [](const Client &c) { return c.value("BUNDLED").toBool(); });
        take("the folder set in Preferences", [&](const Client &c) { return same(c.value("ORACLE_HOME").toString(), preferences); });
        // of one folder found as both kinds, the full client first
        take("ORACLE_HOME", [&](const Client &c) { return same(c.value("ORACLE_HOME").toString(), oracleHome) && !c.value("IS INSTANT").toBool(); });
        take("ORACLE_HOME", [&](const Client &c) { return same(c.value("ORACLE_HOME").toString(), oracleHome); });
        take("a full client", [](const Client &c) { return !c.value("IS INSTANT").toBool(); });
        take("an Instant Client", [](const Client &) { return true; });
        return result;
    }
}
