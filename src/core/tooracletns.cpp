// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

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
