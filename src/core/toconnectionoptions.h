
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
 * as published by the Free Software Foundation;  only version 3 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * https://www.gnu.org/licenses/.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#ifndef TOCONNECTION_OPTIONS_H
#define TOCONNECTION_OPTIONS_H

#include <QtCore/QMetaType>
#include <QtCore/QString>
#include <QtCore/QSet>
#include <QtCore/QMap>

class toConnection;

/**
 * Simple class for storing connection options and comparisons
 */
class toConnectionOptions
{
    public:
        // must have for qmap
        toConnectionOptions()
            : port(0)
            , enabled(true)
        {}

        toConnectionOptions(const QString &_prov,
                            const QString &_host,
                            const QString &_database,
                            const QString &_user,
                            const QString &_pass,
                            const QString &_schema,
                            const QString &_color,
                            int _port,
                            QSet<QString> _options);

        toConnectionOptions(toConnectionOptions const& other);
        toConnectionOptions& operator=(const toConnectionOptions &other);

        bool operator==(const toConnectionOptions &other) const;
        bool operator==(const toConnection &conn) const;

        QString toString() const;

        QString provider, host, database, username, password, schema, color;
        /** What the user calls the connection; shown in place of the address
         *  where there is one. Only a label: two connections are the same
         *  with or without it, and nothing is kept under it. */
        QString name;
        /** The entry of the keychain its password may be saved under; empty:
         *  not known. Holds no secret, and says nothing of what is saved. */
        QString savedAs;
        quint16 port;
        QSet<QString> options;
        bool enabled;
};

Q_DECLARE_METATYPE(toConnectionOptions)

bool operator<(const toConnectionOptions &key1, const toConnectionOptions &key2);

#endif

