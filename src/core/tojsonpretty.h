// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QtCore/QString>

/**
 * JSON text laid out for reading: one member or element a line, indented by
 * its depth. The text is laid out, not read into values and written again:
 * every number, string, key and their order stay exactly as they are written
 * (a number of 25 digits keeps its digits, a key given twice stays twice).
 */
namespace toJsonPretty
{
    /** Lays out @p text if it is one JSON object or array.
     * @param out the text laid out
     * @param why when it is not JSON, what was found where (may be null)
     * @return false when @p text is not one JSON object or array, or is
     *         longer than the most this lays out
     */
    bool format(const QString &text, QString &out, QString *why = nullptr);

    /** A quick look, before the work of format(): the text, apart from white
     * space, begins with { or [ and ends with } or ] */
    bool looksLike(const QString &text);

    /** The most characters format() takes */
    const qsizetype Most = 32 * 1024 * 1024;
}
