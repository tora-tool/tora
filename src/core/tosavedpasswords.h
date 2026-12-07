// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/tora_export.h"
#include "core/topasswordstore.h"

#include <QtCore/QString>
#include <QtCore/QStringList>

#include <functional>

class QSettings;

/** The passwords of the saved connections: kept in the keychain of the
 * system through toPasswordStore, never in the settings (see
 * docs/KEYCHAIN-PLAN.md). The saved connections themselves stay where
 * they were, connections/history/<n> of the settings. */
namespace toSavedPasswords
{
    /** The entry of a saved connection, from what the history holds of it
     * (the provider as the connection dialog names it). A TNS login has no
     * host or port of its own. */
    TORA_EXPORT QString key(const QString &provider, const QString &user, const QString &host, int port, const QString &database);

    /** Whether passwords are saved here: the administrator has not
     * switched it off (core/topolicy.h) and a keychain is there.
     * @param why when not: the reason, for the user */
    TORA_EXPORT bool possible(QString *why = nullptr);

    /** What the move of the passwords of an earlier version came to */
    struct Moved
    {
        /** Now in the keychain and gone from the settings */
        int moved = 0;
        /** Still in the settings: the keychain did not take them, or there is none */
        int left = 0;
        /** Why, when some are left */
        QString problem;
    };

    /** How many saved connections still have a password in the settings */
    TORA_EXPORT int waiting(QSettings &settings);

    /** Moves the passwords an earlier version kept in the settings into the
     * keychain: each is written, read back and compared, and only then
     * removed from the settings. One that fails stays, for the next start.
     * Without a keychain nothing is touched.
     * @param done called from the event loop when all are seen to */
    TORA_EXPORT void migrate(QSettings &settings, const std::function<void(const Moved &)> &done);

    /** Removes the passwords from the settings without keeping them.
     * @return how many */
    TORA_EXPORT int discard(QSettings &settings);
}
