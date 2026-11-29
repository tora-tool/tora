// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/tora_export.h"

#include <QtCore/QString>
#include <QtCore/QStringList>

/** Where the Oracle client's network configuration is: the folder with
 * tnsnames.ora (and sqlnet.ora), which the client is told by TNS_ADMIN.
 *
 * A program started from a desktop does not have the variables of the
 * user's shell (on macOS never), and a client that comes inside TOra has no
 * network/admin of the user's. So the folder is looked for, in this order:
 *
 *   1. the folder set in Preferences
 *   2. TNS_ADMIN, if it is set
 *   3. network/admin of the client that was loaded
 *   4. network/admin of the user's own clients (~/oracle/instantclient*,
 *      ~/instantclient*, /opt/oracle/instantclient*), the newest first
 *   5. ~/oracle/network/admin
 *   6. ~/.oracle
 *
 * The first two are taken as they are; of the others the first that holds
 * a tnsnames.ora.
 */
namespace toOracleTns
{
    struct Found
    {
        QString folder;   // empty: none found
        QString file;     // the tnsnames.ora in it; empty if the folder has none
        QString from;     // how it was found, in words for the user
        QStringList looked;   // the folders looked into, for "none found"
    };

    /** The search itself, given all it depends on */
    TORA_EXPORT Found find(const QString &preference, const QString &environment, const QString &clientHome, const QString &home,
                           const QStringList &otherClients = QStringList());

    /** For this run: the preference, the environment as TOra was started with, the client that is loaded */
    TORA_EXPORT Found current();

    /** Tell the client: set TNS_ADMIN to the folder found. To be called before the first connection, and after the preference changed. */
    TORA_EXPORT Found apply();
}
