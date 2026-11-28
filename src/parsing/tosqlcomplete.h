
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

#include "parsing/tosqlformat.h"

#include <QtCore/QList>
#include <QtCore/QString>
#include <QtCore/QStringList>

/** What code completion has to know of the database. The editor answers from
 * the cache of the connection, the tests from a description in text.
 *
 * Names are given and expected as the database stores them: in upper case
 * unless they were created in double quotes.
 */
class toCompletionSchema
{
    public:
        virtual ~toCompletionSchema() {}

        virtual bool hasSchema(const QString &schema) const = 0;

        /** The tables, views and other objects of a schema that can stand in a FROM clause */
        virtual QStringList objects(const QString &schema) const = 0;

        /** The columns of a table or view, in their order; empty if there is no such object */
        virtual QStringList columns(const QString &schema, const QString &object) const = 0;

        /** A foreign key of a table: its columns and what they refer to */
        struct ForeignKey
        {
            QStringList columns;
            QString schema, table;
            QStringList referenced;
        };

        /** The foreign keys of a table. Not every source knows them; without
         * them join conditions are offered for columns of the same name.
         */
        virtual QList<ForeignKey> foreignKeys(const QString &schema, const QString &table) const
        {
            Q_UNUSED(schema);
            Q_UNUSED(table);
            return QList<ForeignKey>();
        }
};

struct toCompletionOptions
{
    /** The schema that names without one are looked up in */
    QString currentSchema;
    /** How names are written, the same option as the formatter's. Unchanged:
     * in the case of what was typed so far. A name that needs double quotes
     * is always written as it is stored, in quotes.
     */
    toSqlFormatOptions::Case identifierCase = toSqlFormatOptions::Unchanged;
};

struct toCompletion
{
    enum Kind
    {
        None,
        Columns, // of one table, after "alias." or "table."
        Objects, // tables and views
        Names,   // columns of the tables of the statement, and their aliases
        Conditions // of a join, behind ON: "d.deptno = e.deptno"
    };

    Kind kind = None;
    /** What can be inserted, ready to insert: in the wanted case, quoted where needed */
    QStringList items;
    /** The part of the text that an item replaces: the word typed so far, empty at the cursor */
    int replaceFrom = 0;
    int replaceTo = 0;
};

/** What can be completed at a position of a text.
 *
 * The text is one statement, or several. It does not have to be complete or
 * even correct: only its words are read, not its grammar.
 *
 * @param cursor the position in text, counted in QChars
 */
toCompletion toSqlComplete(const QString &text, int cursor, const toCompletionSchema &schema, const toCompletionOptions &options);
