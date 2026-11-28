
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

#include <QtCore/QRegularExpression>
#include <QtCore/QString>

/** What is typed into a "filter the names" field, as a pattern.
 *
 * Words are separated by blanks or commas and a name is shown when it fits
 * any of them. A word with a wildcard (`*` or `%` for any text, `?` for one
 * character) has to fit the whole name; a word without one only has to occur
 * in it. Upper and lower case are the same. An underscore is itself: it is in
 * almost every Oracle name.
 */
namespace toNameFilter
{
    /** The pattern for the text; one that fits every name for an empty text. */
    QRegularExpression pattern(const QString &text);

    /** Whether the name is shown by the pattern. */
    inline bool shows(const QRegularExpression &pattern, const QString &name)
    {
        return pattern.pattern().isEmpty() || pattern.match(name).hasMatch();
    }
}
