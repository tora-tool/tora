// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#ifndef TOCONNECTIONLABEL_H
#define TOCONNECTIONLABEL_H

#include <QString>

namespace toConnectionLabel
{
    /** What tells two connections of one user and database apart on a tab:
     * the host; for a connection that keeps it inside the database,
     * "//host:port/service", the host and port from there; else the number
     * the connection was met as. Never empty.
     */
    inline QString server(const QString &host, const QString &database, int number)
    {
        if (!host.trimmed().isEmpty())
            return host.trimmed();
        if (database.startsWith(QLatin1String("//")))
        {
            const QString inside = database.mid(2).section(QLatin1Char('/'), 0, 0).trimmed();
            if (!inside.isEmpty())
                return inside;
        }
        return QString::number(number);
    }
}

#endif
