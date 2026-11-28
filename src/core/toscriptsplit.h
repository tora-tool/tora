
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

#include <QtCore/QList>
#include <QtCore/QString>

/** A script cut into its statements by the rules of SQL*Plus.
 *
 * A PL/SQL block or unit - it begins with BEGIN, DECLARE, or CREATE of a
 * package, procedure, function, trigger or type - runs to a line that
 * holds "/" alone, with its semicolons and its blank lines. Any other
 * statement ends at its semicolon, which is left off, or at such a line.
 * What is in quotes or in a comment ends nothing. A command of SQL*Plus
 * (SET SERVEROUTPUT ON, PROMPT ...) is its line; EXEC name(...) is the
 * block that calls name.
 *
 * Used where a whole script is run: the worksheet's Run Script, and the
 * assistant's run_script. Executing the one statement at the cursor goes
 * by blank lines instead, on purpose, and does not come through here.
 */
namespace toScriptSplit
{
    struct Statement
    {
        /** As it is to be run: a block with its last semicolon, a statement without */
        QString sql;
        /** The lines of the script it stands on, from 1 */
        int firstLine = 0, lastLine = 0;
        /** PL/SQL: a block or a unit */
        bool block = false;
        /** A command of SQL*Plus, which the database does not know: SET, PROMPT, SPOOL and their like */
        bool sqlplus = false;
    };

    QList<Statement> split(const QString &script);

    /** A statement without its comments, with what is in quotes blanked,
     * in upper case and with one blank between words: to see what it
     * begins with, and what stands in it as code */
    QString bare(const QString &sql);
}
