// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/tora_export.h"

#include <QtCore/QSet>
#include <QtCore/QString>
#include <QtCore/QStringList>

class toConnection;

/** The Schema Browser on Oracle reads the DBA_ dictionary views when the
 * login may, and the ALL_ views otherwise (issue #62).
 *
 * The ALL_ views list what the login has a privilege on. A login with
 * SELECT_CATALOG_ROLE or SELECT ANY DICTIONARY (or the DBA_ views granted to
 * it) but no privilege on another schema's tables saw that schema empty in
 * the browser, though it may read the whole dictionary. With the DBA_ views
 * it sees every object; what it may not query still answers with the
 * database's own error on the Data tab.
 *
 * The statements stay written with the ALL_ views. toSQL::string turns
 * ALL_X into SYS.DBA_X in the statements of the browser's families
 * (covers) for the views of the list below that the connection can read
 * (readable, asked once for a connection). The DBA_ view of each has the
 * columns of its ALL_ view; ALL_TAB_PRIVS is not in the list because
 * DBA_TAB_PRIVS names its columns differently.
 */
namespace toDbaViews
{
    /** The ALL_ views that may be read as DBA_, without the prefix ("TABLES"). */
    TORA_EXPORT const QStringList &views();

    /** Whether a statement of this name belongs to the Schema Browser's lists
     * and pages (and the code tree it shares with the PL/SQL Editor). */
    TORA_EXPORT bool covers(const QString &statement);

    /** The DBA_ views of the list this connection can read, without the
     * prefix. Asked once for a connection, by whichever thread looks up a
     * statement of the browser first; empty for other databases than Oracle. */
    TORA_EXPORT QSet<QString> readable(const toConnection &connection);

    /** The connection is going away: what was known of it is dropped. */
    TORA_EXPORT void forget(const toConnection &connection);

    /** The text with ALL_X read as SYS.DBA_X for the views given. */
    TORA_EXPORT QString rewritten(const QString &sql, const QSet<QString> &views);
}
