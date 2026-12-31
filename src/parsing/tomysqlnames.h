// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QString>

/** Names in MySQL's SQL: when one has to be written between backticks */
namespace toMySqlNames
{
    /** A reserved word of MySQL 8.4 (information_schema.KEYWORDS, RESERVED = 1), in any case */
    bool reserved(const QString &word);

    /** Whether a name is a name only between backticks: it has other
     * characters than letters, digits, _ and $, it is all digits, or it is
     * a reserved word */
    bool needsQuotes(const QString &name);

    /** The name as SQL text: bare where MySQL takes it so, else between
     * backticks with a backtick in it doubled. A name already between
     * backticks stays as it is. */
    QString quote(const QString &name);

    /** A name that is known to be the stored one (a column as the server
     * names it in a result, a row of the catalog): always between
     * backticks, so that no word of the language and no name that begins
     * and ends with a backtick is read as something else. */
    QString exact(const QString &name);
}
