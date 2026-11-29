// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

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
