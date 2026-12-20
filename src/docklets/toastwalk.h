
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

#ifndef TOASTWALK_H
#define TOASTWALK_H

namespace SQLParser
{
    class Statement;
};

///namespace KGraphViewer {
class DotGraph;
///};

#include <QtCore/QList>
#include <QtCore/QString>

/** What the walk found, in plain terms, for whoever draws it another way
 * than the graph: the tables of the query and the conditions that relate
 * two of them. Nothing in it is made up: a name, an alias and a column are
 * as the statement writes them. */
struct toQueryShape
{
    struct Table
    {
        QString id, name, alias;
        // the columns of this table that a condition relates to another table
        QStringList keys;
    };
    struct Join
    {
        // ids of the two tables, and each side as written (alias.column)
        QString from, to, left, right;
    };
    QList<Table> tables;
    QList<Join> joins;
    // it has subqueries: the tables are not one flat list
    bool nested = false;
};

void toASTWalk(SQLParser::Statement *source, DotGraph *target, toQueryShape *shape = nullptr);

#endif
