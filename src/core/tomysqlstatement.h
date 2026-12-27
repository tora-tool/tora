// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QString>
#include <QtCore/QStringList>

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
        bool AutoCommit = false; // the session's autocommit is on: given, as the server says it
        bool Explicit = false;  // START TRANSACTION, BEGIN or XA START opened the transaction
        bool MariaDb = false;   // the server is MariaDB: given
        // What the statement calls that can be a stored function, when it
        // is one that only reads by its text (SELECT, SET, DO, WITH, VALUES,
        // TABLE): the names in upper case, an empty one for a name written in
        // quotes. Left out: the server's own functions, called without a
        // schema's name. A stored function among them may have changed data.
        QStringList Called;
        bool Functions = false; // it creates, drops or alters a function
    };

    /** The state after the statement, given the state before it.
     *  @param textModes toScriptSplit::TextMode flags of the session as the
     *  statement is sent */
    State note(const QString &sql, State state, int textModes = 0);
}
