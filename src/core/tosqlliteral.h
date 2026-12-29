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

    // a text as a string literal
    TORA_EXPORT QString text(Dialect dialect, const QString &value);
    // a text too long for a string literal of Oracle (over 4,000 bytes), or
    // of a CLOB: TO_CLOB('...') || TO_CLOB('...'); elsewhere as text()
    TORA_EXPORT QString longText(Dialect dialect, const QString &value);
    // bytes: HEXTORAW('..') (Oracle, up to 2,000 bytes; more cannot be
    // written as a literal there: NULL with a comment that says so),
    // X'..' (MySQL), '\x..' (PostgreSQL)
    TORA_EXPORT QString binary(Dialect dialect, const QByteArray &bytes);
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
    // - MySQL, MariaDB: BIT takes a text as its bytes, and YEAR takes the
    //   text '0' for 2000. Both are given a number.
    // - Oracle, a bind to find a row by in a CHAR or NCHAR column: a bind is
    //   a VARCHAR2, against which the blanks the column pads with count. It
    //   is made a CHAR of the greatest length, which compares as the column
    //   does. `text` is the bind's value: one longer than any such column
    //   holds is in none, and is left as it is, to find no row; the cast
    //   would cut it to a key that may be there.
    TORA_EXPORT QString typed(Dialect dialect, const QString &declared, const QString &operand, Use use, bool bound,
                              const QString &text = QString());
    // whether typed() changes any operand there: whether the declared types are worth reading
    TORA_EXPORT bool readsByType(Dialect dialect, bool bound);
    // the most an Oracle CHAR holds in bytes, and an NCHAR in characters
    enum { OracleCharBytes = 2000, OracleNCharLength = 1000 };

    // Choose SQL literals using both the reported column type and runtime value.
    // Emit NULL for nulls.
    TORA_EXPORT QString value(Dialect dialect, const QString &type, const QVariant &value, const Formats &formats);
}
