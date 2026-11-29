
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

// The part of core/tooracletns.h that knows this run of TOra: its
// preference, its environment, the client it loaded.
#include "core/tooracletns.h"

#include "core/toconfiguration.h"
#include "core/toglobalconfiguration.h"

#include <QtCore/QDir>

namespace
{
    // what TNS_ADMIN was when TOra started: apply() changes the variable
    QString &started()
    {
        static QString value = QString::fromLocal8Bit(qgetenv("TNS_ADMIN"));
        return value;
    }
}

toOracleTns::Found toOracleTns::current()
{
    const QString home = QDir::homePath();
    // the user's own clients, the newest first: a client inside TOra has no network/admin of theirs
    QStringList clients;
    for (const QString &parent : { home + "/oracle", home, QString("/opt/oracle"), QString("/opt") })
    {
        const QDir dir(parent);
        for (const QString &name : dir.entryList({ "instantclient*" }, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed))
            clients << dir.absoluteFilePath(name);
    }
    return find(toConfigurationNewSingle::Instance().option(ToConfiguration::Global::TnsAdminDirectory).toString(), started(),
                QString::fromLocal8Bit(qgetenv("ORACLE_HOME")), home, clients);
}

toOracleTns::Found toOracleTns::apply()
{
    started();   // remembered before it is changed
    const Found found = current();
    if (!found.folder.isEmpty())
        qputenv("TNS_ADMIN", QDir::toNativeSeparators(found.folder).toLocal8Bit());
    return found;
}
