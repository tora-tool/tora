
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

        /** The types of the columns of a table or view as they are declared,
         * "VARCHAR2(10)", in the order of columns(); empty if not known */
        virtual QStringList columnTypes(const QString &schema, const QString &object) const
        {
            Q_UNUSED(schema);
            Q_UNUSED(object);
            return QStringList();
        }

        /** The columns of the primary key of a table */
        virtual QStringList primaryKey(const QString &schema, const QString &table) const
        {
            Q_UNUSED(schema);
            Q_UNUSED(table);
            return QStringList();
        }

        /** What kind of object a name is: "TABLE", "VIEW", "PACKAGE" and so on; empty if not known */
        virtual QString objectType(const QString &schema, const QString &object) const
        {
            Q_UNUSED(schema);
            Q_UNUSED(object);
            return QString();
        }

        /** A foreign key of a table: its columns and what they refer to */
        struct ForeignKey
        {
            QStringList columns;
            QString schema, table;
            QStringList referenced;
        };

        /** The foreign keys of a table. Not every source knows them; without
         * them join conditions are offered for columns of the same name,
         * those of a primary key or unique index first.
         */
        virtual QList<ForeignKey> foreignKeys(const QString &schema, const QString &table) const
        {
            Q_UNUSED(schema);
            Q_UNUSED(table);
            return QList<ForeignKey>();
        }

        /** The primary key and the unique indexes of a table: the columns of each */
        virtual QList<QStringList> uniqueKeys(const QString &schema, const QString &table) const
        {
            Q_UNUSED(schema);
            Q_UNUSED(table);
            return QList<QStringList>();
        }

        /** Column names that most tables of the table's schema have, such as
         * a version or audit column. Two tables having one says nothing
         * about how they are joined.
         */
        virtual QStringList commonColumns(const QString &schema, const QString &table) const
        {
            Q_UNUSED(schema);
            Q_UNUSED(table);
            return QStringList();
        }

        struct Parameter
        {
            QString name;
            QString mode; // IN, OUT or IN OUT
            QString type;
            bool hasDefault = false;
        };

        /** A procedure or function; one for each overload of a name */
        struct Routine
        {
            QString name;
            QList<Parameter> parameters;
            QString returns; // the type a function returns, empty for a procedure
        };

        /** The procedures and functions of a package, or, with an empty
         * package, those of a schema that stand for themselves.
         * @param name only those of this name; empty for all (of a package)
         */
        virtual QList<Routine> routines(const QString &schema, const QString &package, const QString &name) const
        {
            Q_UNUSED(schema);
            Q_UNUSED(package);
            Q_UNUSED(name);
            return QList<Routine>();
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
    /** Look up a routine that is called without a package or schema in front,
     * for its parameters. That asks the source of names for every such word
     * before a parenthesis, "nvl(" and "count(" included, so the editor sets
     * it only when completion is asked for by key.
     */
    bool unqualifiedCalls = true;
};

/** One thing that completion offers, with what a list of offers shows beside it */
struct toCompletionItem
{
    enum Kind { Other, Column, Table, View, Package, Procedure, Function, Synonym, Sequence, Type, Alias, Parameter, Condition };

    QString text; // what is inserted
    Kind kind = Other;
    /** The type of a column, what a procedure or function takes, the table an alias stands for */
    QString detail;
    /** A column of the primary key of its table */
    bool key = false;
};

struct toCompletion
{
    enum Kind
    {
        None,
        Columns, // of one table, after "alias." or "table."
        Objects, // tables and views
        Names,   // columns of the tables of the statement, and their aliases
        Conditions, // of a join, behind ON: "d.deptno = e.deptno"
        Members,    // the procedures and functions of a package
        Parameters  // of the call the cursor is in: "p_name => "
    };

    Kind kind = None;
    /** What can be inserted, ready to insert: in the wanted case, quoted where needed */
    QStringList items;
    /** The same offers in the same order, each with its kind and detail */
    QList<toCompletionItem> entries;
    /** The part of the text that an item replaces: the word typed so far, empty at the cursor */
    int replaceFrom = 0;
    int replaceTo = 0;

    /** If the cursor is in the parentheses of a call of a known procedure or
     * function: what it takes, a line for each overload. Set whatever kind is.
     */
    QStringList callTips;
    /** Where that call's opening parenthesis is */
    int callAt = -1;
};

/** What can be completed at a position of a text.
 *
 * The text is one statement, or several. It does not have to be complete or
 * even correct: only its words are read, not its grammar.
 *
 * @param cursor the position in text, counted in QChars
 */
toCompletion toSqlComplete(const QString &text, int cursor, const toCompletionSchema &schema, const toCompletionOptions &options);
