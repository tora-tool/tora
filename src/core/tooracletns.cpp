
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
 * as published by the Free Software Foundation;  only version 2 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.txt.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#include "core/tooracletns.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>

namespace
{
    QString tnsnamesIn(const QString &folder)
    {
        const QFileInfo file(QDir(folder), "tnsnames.ora");
        return file.isFile() ? file.absoluteFilePath() : QString();
    }
}

toOracleTns::Found toOracleTns::find(const QString &preference, const QString &environment, const QString &clientHome, const QString &home,
                                     const QStringList &otherClients)
{
    Found found;
    const auto taken = [&found](const QString &folder, const QString &from)
    {
        found.folder = QDir(folder).absolutePath();
        found.file = tnsnamesIn(folder);
        found.from = from;
        return found;
    };
    // what the user set, here or in the environment, is taken as it is
    if (!preference.trimmed().isEmpty())
        return taken(preference.trimmed(), QCoreApplication::translate("toOracleTns", "set in Preferences"));
    if (!environment.trimmed().isEmpty())
        return taken(environment.trimmed(), QCoreApplication::translate("toOracleTns", "from TNS_ADMIN"));

    QList<QPair<QString, QString> > places;
    if (!clientHome.isEmpty())
        places << qMakePair(clientHome + "/network/admin", QCoreApplication::translate("toOracleTns", "of the Oracle client in use"));
    for (const QString &client : otherClients)
        places << qMakePair(client + "/network/admin", QCoreApplication::translate("toOracleTns", "of your Oracle client in %1").arg(QDir::toNativeSeparators(client)));
    places << qMakePair(home + "/oracle/network/admin", QCoreApplication::translate("toOracleTns", "found in your oracle folder"))
           << qMakePair(home + "/.oracle", QCoreApplication::translate("toOracleTns", "found in ~/.oracle"));
    for (const auto &place : std::as_const(places))
    {
        const QString folder = QDir(place.first).absolutePath();
        if (found.looked.contains(folder))
            continue;
        found.looked << folder;
        if (!tnsnamesIn(folder).isEmpty())
        {
            const QStringList looked = found.looked;
            taken(folder, place.second);
            found.looked = looked;
            return found;
        }
    }
    return found;
}
