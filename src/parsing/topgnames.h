// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.


#pragma once

#include <QtCore/QString>

/** Names in PostgreSQL's SQL: a name written bare is folded to lower case;
 * one that is to keep its case or has other characters goes in double quotes */
namespace toPgNames
{
    /** A reserved key word of PostgreSQL 18 that cannot name a table or a
     * column ("reserved" and "reserved, can be function or type"), in any case */
    bool reserved(const QString &word);

    /** Whether a stored name is that name only in double quotes: it has a
     * capital or another character than lower case letters, digits, _ and
     * $ (letters beyond ASCII are kept as they are and need none), starts
     * with a digit or $, or is a reserved word */
    bool needsQuotes(const QString &name);

    /** The stored name as SQL text: bare where PostgreSQL reads it back as
     * the same name, else in double quotes with a double quote in it
     * doubled. A name already in double quotes stays as it is. */
    QString quote(const QString &name);

    /** A name that is known to be the stored one (a column as the server
     * names it in a result, a row of the catalog): always in double
     * quotes, so that no word of the language and no name that begins
     * and ends with a double quote is read as something else. */
    QString exact(const QString &name);
}
