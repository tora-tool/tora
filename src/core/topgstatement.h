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

// Classify PostgreSQL transaction control and whether a statement requires or
// forbids a transaction. Ignore comments, quoted identifiers and string
// contents, including dollar quotes.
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

    /** Whether a statement that begins with WITH changes rows: the statement
     *  after its queries writes, or one of the queries is itself a statement
     *  that writes. Read by place, so a column or query called MERGE is a
     *  name. `backticks`: MySQL's quoting of names and backslashes in texts. */
    bool withWrites(const QString &sql, bool backticks = false);
}
