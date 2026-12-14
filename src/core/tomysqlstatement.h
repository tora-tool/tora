// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QString>

// What a statement does to the transaction of a MySQL or MariaDB session,
// as far as its text tells: the server does not say whether changes wait.
namespace toMySqlStatement
{
    struct State
    {
        bool Changed = false;   // changes wait for a commit
        bool Open = false;      // a transaction is open
        bool Locked = false;    // LOCK TABLES holds tables
        bool Unsure = false;    // a routine, block or prepared statement ran: it may have committed
    };

    /** The state after the statement, given the state before it. */
    State note(const QString &sql, State state);
}
