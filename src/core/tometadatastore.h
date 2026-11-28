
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

#include "core/tora_export.h"

#include <QtCore/QByteArray>
#include <QtCore/QDateTime>
#include <QtCore/QString>

/** What toMetadata has read of databases, kept in a SQLite file from one
 * run of the program to the next.
 *
 * An entry is what was read for one question about one connection: the
 * columns of a table, the members of a package. Beside its value it holds
 * the object that was read, a mark of that object's last change in the
 * database as it was then, and when it was read; toMetadata uses these to
 * tell whether the entry still holds.
 *
 * No password and no row of a table is ever stored: a connection is named
 * by user and database, and the values are names and types from the data
 * dictionary.
 */
class TORA_EXPORT toMetadataStore
{
    public:
        struct Entry
        {
            bool found = false;
            QString owner, object; // what was read, behind a synonym if there was one
            QString changeMark;    // of that object in the database when it was read
            QDateTime readAt;
            QByteArray value;      // JSON
        };

        /** Opens the file, creating it and its table if need be */
        explicit toMetadataStore(const QString &file);
        ~toMetadataStore();

        /** False if the file could not be opened; then nothing is stored and nothing found */
        bool isOpen() const;

        Entry get(const QString &connection, const QString &key) const;
        void put(const QString &connection, const QString &key, const Entry &entry);
        void remove(const QString &connection, const QString &key);

        /** Drop everything stored for a connection */
        void forget(const QString &connection);

    private:
        toMetadataStore(const toMetadataStore &) = delete;
        QString m_name; // of the QSqlDatabase connection
        bool m_open = false;
};
