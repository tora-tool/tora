
/* BEGIN_COMMON_COPYRIGHT_HEADER
 *
 * TOra - An Oracle Toolkit for DBA's and developers
 *
 * Shared/mixed copyright is held throughout files in this product
 *
 * Portions Copyright (C) 2000-2001 Underscore AB
 * Portions Copyright (C) 2003-2005 Quest Software, Inc.
 * Portions Copyright (C) 2004-2013 Numerous Other Contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation;  only version 2 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.txt.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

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
    /** Of names that are not in double quotes */
    Case identifierCase = Unchanged;
    /** Refuse text that holds anything but queries and statements that change
     * data. There are no layout rules for PL/SQL and DDL yet; laid out with
     * the general ones they would only be filled into lines.
     */
    bool queriesAndDmlOnly = true;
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
