// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QString>

/** How toSqlFormat lays out SQL and PL/SQL */
struct toSqlFormatOptions
{
    enum Style
    {
        /** As Toad does: the keywords of the clauses end in one column and
         * what they govern starts behind it.
         *      SELECT a,
         *             b
         *        FROM t
         *       WHERE     x = 1
         *             AND y = 2
         *    ORDER BY a
         */
        Toad,
        /** Clauses start at the left. A clause that does not fit on its
         * line has what it governs below its keyword, indented.
         *    SELECT
         *        a,
         *        b
         *    FROM t
         *    WHERE
         *        x = 1
         *        AND y = 2
         *    ORDER BY a
         */
        Modern
    };
    enum Case { Upper, Lower, Unchanged };

    Style style = Toad;
    /** Lines are broken so as not to be longer than this, where that is possible */
    int lineWidth = 100;
    /** Spaces for a level of indentation */
    int indentWidth = 4;
    Case keywordCase = Upper;
    /** Of names that are not in double quotes. Oracle and PostgreSQL:
     * MySQL keeps names as written, since the names of its tables and
     * schemas may depend on their case. PostgreSQL changes ASCII letters
     * only, the ones its server folds. */
    Case identifierCase = Unchanged;

    /** The SQL of which database: the grammar it is read with */
    enum Dialect { Oracle, MySql, Postgres };
    Dialect dialect = Oracle;
    /** MySQL: the version of the server, as 80400 for 8.4.0; 0 for the newest the grammar knows */
    int serverVersion = 0;
    /** MySQL: the session has the SQL mode ANSI_QUOTES, so that a text in double quotes is a name */
    bool ansiQuotes = false;
};

struct toSqlFormatResult
{
    /** False if the text was left alone; error says why */
    bool ok = false;
    QString text;
    QString error;
};

/** Lays out SQL: one statement or a script of several.
 *
 * Only white space changes, and the case of keywords and of names if the
 * options ask for it. Comments stay with the code they stand next to. This is checked: the
 * result is read again and compared with the input token by token, and
 * if anything else differs the text is refused instead of returned.
 *
 * Text that the parser does not understand is refused as well.
 */
toSqlFormatResult toSqlFormat(const QString &sql, const toSqlFormatOptions &options = toSqlFormatOptions());

/** The same for MySQL; toSqlFormat calls it when the options say MySql */
toSqlFormatResult toSqlFormatMySql(const QString &sql, const toSqlFormatOptions &options);

/** The same for PostgreSQL; toSqlFormat calls it when the options say Postgres */
toSqlFormatResult toSqlFormatPostgres(const QString &sql, const toSqlFormatOptions &options);
