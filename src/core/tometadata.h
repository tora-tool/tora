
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
#include "core/toqvalue.h"
#include "parsing/tosqlcomplete.h"

#include <QtCore/QHash>
#include <QtCore/QObject>
#include <QtCore/QVariant>

#include <functional>

class toConnection;
class toSQL;

/** What is known of the objects of a database beyond their names: columns,
 * foreign keys, the procedures and functions of packages with their
 * parameters.
 *
 * There is one for each connection. It never makes its caller wait for the
 * database: a question it cannot answer yet is answered "Loading", the
 * database is asked in the background, and arrived() says when the answer is
 * there, so that the question can be asked again. What was read is kept
 * until forget().
 *
 * The names of objects themselves are in the cache of the connection
 * (toCache), which reads them in the background as well.
 *
 * Only Oracle is asked so far; for other databases every answer is empty.
 */
class TORA_EXPORT toMetadata : public QObject
{
        Q_OBJECT;
    public:
        typedef toCompletionSchema::Routine Routine;
        typedef toCompletionSchema::Parameter Parameter;
        typedef toCompletionSchema::ForeignKey ForeignKey;

        enum State
        {
            Ready,  // the answer is given, and it is all there is
            Loading // not known yet; arrived() follows
        };

        /** The one of a connection; made when first asked for, gone with the connection */
        static toMetadata &of(toConnection &connection);

        /** The columns of a table or view, in their order. A synonym is followed. */
        State columns(const QString &schema, const QString &object, QStringList &columns);

        /** The procedures and functions of a package, or, with an empty
         * package, the one of that name that stands for itself. A synonym is
         * followed. */
        State routines(const QString &schema, const QString &package, const QString &name, QList<Routine> &routines);

        /** The foreign keys of a table */
        State foreignKeys(const QString &schema, const QString &table, QList<ForeignKey> &keys);

        /** The primary key and the unique indexes of a table: the columns of each. A synonym is followed. */
        State uniqueKeys(const QString &schema, const QString &table, QList<QStringList> &keys);

        /** The column names that more than half of the tables of the table's
         * schema have, if that schema has ten tables or more: version and
         * audit columns and their like. A synonym is followed to the schema
         * the table is really in. */
        State commonColumns(const QString &schema, const QString &table, QStringList &columns);

        /** Drop what was read, so that it is read again when next asked for */
        void forget();

        /** Whether this kind of database is asked at all */
        bool supported() const;

    signals:
        /** Something that was Loading is known now */
        void arrived();

    private:
        explicit toMetadata(toConnection &connection);

        typedef QList<QList<toQValue> > Rows;

        // Run a statement in the background and hand its rows, each of the
        // given width, to "done". On an error there are no rows.
        void fetch(const toSQL &sql, const toQueryParams &params, int width, std::function<void(const Rows &)> done);

        // Run a statement for an object; if it finds nothing and the name is
        // a synonym, run it for what the synonym stands for.
        void fetchFollowingSynonym(const QString &schema, const QString &name,
                                   std::function<void(const QString &, const QString &, std::function<void(const Rows &)>)> ask,
                                   std::function<void(const Rows &)> done);

        void store(const QString &key, const QVariant &value);

        struct Entry
        {
            bool ready = false;
            QVariant value;
        };

        toConnection &m_connection;
        QHash<QString, Entry> m_entries;
        // Counts forget(): an answer to a question from before it is dropped
        int m_generation = 0;
};
