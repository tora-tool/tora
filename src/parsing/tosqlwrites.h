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

// Whether a statement that begins with WITH changes rows, which decides
// whether "auto commit" commits after it. The text is cut into tokens by
// the database's own grammar, so a comment, a text and a quoted name are
// what that database takes them for.
namespace toSqlWrites
{
    enum Dialect { Postgres, MySql, Oracle };

    /** The statement's tokens, comments left out: a keyword in upper case,
     *  "(", ")" and ",", and "?" for everything else (a name that is no
     *  keyword, a text, a number, an operator).
     *  @param mysqlVersion as MySQL counts, 80400 for 8.4.0; 0 for the newest the grammar knows
     *  @param ansiQuotes MySQL: a text in double quotes is a name
     *  @param noBackslashEscapes MySQL: a backslash in a string escapes nothing */
    QStringList tokens(const QString &sql, Dialect dialect, int mysqlVersion = 0, bool ansiQuotes = false,
                       bool noBackslashEscapes = false);

    /** A PostgreSQL statement's words, for toPgStatement: its keywords as
     *  the grammar cuts them, and as toPgStatement::tokens() does for a text
     *  the grammar cannot cut. One reading for the session, the worksheet
     *  and the assistant. */
    QStringList postgresWords(const QString &sql);

    /** True when the statement after the WITH's queries writes (INSERT,
     *  UPDATE, DELETE, MERGE INTO) or one of the queries is itself a
     *  statement that writes, at any depth. Read by place, so a column or
     *  query called MERGE is a name. A WITH that cannot be read is a read.
     *  On Oracle no WITH writes. */
    bool with(const QString &sql, Dialect dialect, int mysqlVersion = 0, bool ansiQuotes = false,
              bool noBackslashEscapes = false);

    /** MySQL, when the session's sql_mode is not known: true only when the
     *  WITH writes however the session reads quotes and backslashes. Where
     *  the readings differ it is taken for a read, which commits nothing. */
    bool withInEveryMode(const QString &sql, int mysqlVersion = 0);
}
