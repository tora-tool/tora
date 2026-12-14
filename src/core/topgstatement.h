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

// What kind of statement a text is to PostgreSQL's transaction handling:
// whether TOra has to open a transaction before it, whether it is the
// user's own transaction control, whether the server refuses it inside a
// transaction. Read from the statement's tokens: what stands in a string, a
// dollar-quoted text, a quoted name or a comment is no word of the statement.
namespace toPgStatement
{
    /** The statement's tokens: words in upper case, and "(", ")" and ","
     *  each as a token. Strings, dollar-quoted texts and comments are left
     *  out; a quoted name comes with its quotes, so it equals no keyword. */
    QStringList tokens(const QString &sql);

    /** The words among the tokens. */
    QStringList words(const QStringList &tokens);

    /** BEGIN, COMMIT, ROLLBACK, SAVEPOINT ...: the user's own word to the transaction. */
    bool controls(const QStringList &words);

    /** Statements PostgreSQL refuses inside a transaction block. */
    bool outsideOnly(const QStringList &words);

    /** DDL: committed at once, as on Oracle. */
    bool definition(const QStringList &words);

    /** Whether EXPLAIN carries out the statement it explains (ANALYZE). */
    bool explainRuns(const QStringList &tokens);

    /** Statements that only read: they run by themselves when no transaction is open. */
    bool readsOnly(const QStringList &tokens);
}
