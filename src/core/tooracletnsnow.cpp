// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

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
