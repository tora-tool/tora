// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program
// with the Oracle Client libraries and distribute executables, as long
// as you follow the requirements of the GNU GPL in regard to all of the
// software in the executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QString>

/** An Oracle error that only says a login may not read a view of the data
 * dictionary, as one plain sentence. The tools for administrators read such
 * views throughout; a login without the rights gets the sentence in the
 * status line, not the statement and its error in a window for every page. */
namespace toMissingRights
{
    /** The sentence for @a message, or nothing when the message is about
     * something else (a table of the user's own that is missing, say). */
    QString said(const QString &message);
}
