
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

#include "core/tometadataindex.h"

#include <QtCore/QMap>

/** What the statements of the indexer return, put into the index. Apart
 * from the indexer so that it can be tested without a database: a test
 * hands over rows as the dictionary would give them. */
namespace toMetadataIndexRows
{
    typedef QList<QStringList> Rows;

    /** The statements, in the order a schema is read. The columns each returns:
     * Objects:     name, type, last DDL time (YYYYMMDDHH24MISS), status
     * NumRows:     table, rows
     * TabComments: table, comment
     * Columns:     table, column, type as declared, nullable (Y or N); ordered by table and position
     * ColComments: table, column, comment
     * Keys:        table, constraint, type (P, U, R), column; ordered by table, constraint, position
     * KeyRefs:     table, constraint, schema and table pointed to, column there; ordered alike
     * Indexes:     table, index, uniqueness (UNIQUE or NONUNIQUE), column; ordered alike
     * Routines:    object, procedure in it (empty if the object is one), subprogram id, position of
     *              the argument (0: what a function returns; empty: none), its name, mode, type,
     *              has a default (Y or N); ordered by object, subprogram id, position
     * Synonyms:    name, schema and name it stands for, database link
     */
    enum Step { Objects, NumRows, TabComments, Columns, ColComments, Keys, KeyRefs, Indexes, Routines, Synonyms, StepCount };

    /** For the user: "columns", "keys" */
    QString title(Step step);

    /** Put the rows of a step into the index. To be called between begin() and commit(). */
    void apply(toMetadataIndex &index, Step step, const QString &schema, const Rows &rows);

    /** What a refresh has to do for a schema */
    struct Changes
    {
        /** Names that are new or have changed, and the steps (but Objects) to run for each */
        QMap<QString, QList<Step> > changed;
        /** Names that are gone */
        QStringList dropped;
        /** An index has changed: the indexes of the schema are read again */
        bool indexes = false;
        bool none() const { return changed.isEmpty() && dropped.isEmpty() && !indexes; }
    };
    /** Compare what the index has of a schema with the rows of the Objects step read now */
    Changes compare(const toMetadataIndex &index, const QString &schema, const Rows &objects);
}
