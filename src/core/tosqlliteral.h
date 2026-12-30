// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/tora_export.h"

#include <QtCore/QByteArray>
#include <QtCore/QString>
#include <QtCore/QVariant>

// Render a typed SQL literal that round-trips the grid value, including quotes,
// semicolons and line breaks. Callers supply all dialect settings.
namespace toSqlLiteral
{
    enum Dialect { Oracle, MySql, PostgreSql, Other };

    // Oracle shows dates and timestamps in the formats of its session; the
    // same formats read them back. timestampTz is the one for WITH TIME ZONE
    struct Formats
    {
        QString date, timestamp, timestampTz;
    };

    // a text as a string literal. textModes is how the MySQL session that
    // will read it reads a text (toConnectionSub::textModes()): with
    // NO_BACKSLASH_ESCAPES a backslash is itself there and nothing is
    // written with one. 0 is a server as it is installed, for a script
    // that no session is known for. Where the session's mode is not known
    // and the text would be written differently by it, a QString is thrown.
    TORA_EXPORT QString text(Dialect dialect, const QString &value, int textModes = 0);
    // a text too long for a string literal of Oracle (over 4,000 bytes), or
    // of a CLOB: TO_CLOB('...') || TO_CLOB('...'); elsewhere as text()
    TORA_EXPORT QString longText(Dialect dialect, const QString &value, int textModes = 0);
    // bytes: HEXTORAW('..') (Oracle, up to 2,000 bytes; more cannot be
    // written as a literal there: NULL with a comment that says so),
    // X'..' (MySQL), '\x..' (PostgreSQL)
    TORA_EXPORT QString binary(Dialect dialect, const QByteArray &bytes);
    // A statement made of these literals as a script file holds it. Oracle:
    // SQL*Plus refuses a line that is too long, so the statement is broken
    // after a "," and before a "||" outside texts, names and comments, and a
    // text too long for a line goes on as '..' || '..' on the next one. No
    // line ends in a way SQL*Plus reads as its own (";", "-") or is one ("/",
    // "."). The other dialects: as it is.
    TORA_EXPORT QString inLines(Dialect dialect, const QString &statement);
    // the most bytes of a line inLines() writes, where a text can be divided
    enum { OracleLineBytes = 2400 };
    // What an operand of a statement is for: a value to store, or one to
    // find a row by
    enum Use { Store, Find };

    // An operand (a text literal, or a bind when `bound`) for a column of the
    // declared type, as the dictionary gives it: "bit(8)", "CHAR(5 CHAR)". A
    // server reads a text by the column's own type, and for nearly every
    // type that gives the value the text shows; nothing is added then. (A
    // cast to the declared type is no substitute: it cuts a value that is
    // too long without an error.) Where the server's rule for a text gives
    // something else, the operand gets the type that reads it right:
    // - MySQL, MariaDB: BIT takes a text as its bytes. It is given a number.
    // - MySQL, MariaDB, a literal for a YEAR column: `text` with its four
    //   digits (year()), but the text 0, which is how the grid shows the
    //   year 0000. A bind is to be one already.
    // - Oracle, a bind to find a row by in a CHAR or NCHAR column: a bind is
    //   a VARCHAR2, against which the blanks the column pads with count. It
    //   is made a CHAR of the greatest length, which compares as the column
    //   does. `text` is the bind's value: one longer than any such column
    //   holds is in none, and is left as it is, to find no row; the cast
    //   would cut it to a key that may be there.
    TORA_EXPORT QString typed(Dialect dialect, const QString &declared, const QString &operand, Use use, bool bound,
                              const QString &text = QString());
    // A year as MySQL and MariaDB read it in a text, with its four digits: 98
    // is 1998, 7 and 07 are 2007, 0 and 00 are 2000, and 0000 is the year 0000.
    // (With fewer a bound text is compared as a number, and finds no row.)
    // Any other text is left as it is, for the server to refuse.
    TORA_EXPORT QString year(const QString &text);
    // whether typed() changes any operand there: whether the declared types are worth reading
    TORA_EXPORT bool readsByType(Dialect dialect, bool bound);
    // the most an Oracle CHAR holds in bytes, and an NCHAR in characters
    enum { OracleCharBytes = 2000, OracleNCharLength = 1000 };

    // Choose SQL literals using both the reported column type and runtime value.
    // Emit NULL for nulls.
    TORA_EXPORT QString value(Dialect dialect, const QString &type, const QVariant &value, const Formats &formats);
}
