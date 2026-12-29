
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

#include "core/tosyntaxanalyzer.h"
#include "core/tostyle.h"
#include "core/tologger.h"

#include <QtCore/QString>
#include <QtCore/QCoreApplication>
#include <QtCore/QRegularExpression>

#include <Qsci/qscilexer.h>
#include <Qsci/qscilexersql.h>

toSyntaxAnalyzer::statement::statement()
    : lineFrom(0)
    , lineTo(0)
    , posFrom(0)
    , posTo(0)
    , sql()
    , firstWord()
    , statementType(UNKNOWN) {};
toSyntaxAnalyzer::statement::statement(unsigned lf, unsigned lt)
    : lineFrom(lf)
    , lineTo(lt)
    , posFrom(0)
    , posTo(0)
    , sql()
    , firstWord()
    , statementType(UNKNOWN) {};
toSyntaxAnalyzer::statement& toSyntaxAnalyzer::statement::operator=(toSyntaxAnalyzer::statement const& other)
{
    lineFrom = other.lineFrom;
    lineTo = other.lineTo;
    posFrom = other.posFrom;
    posTo = other.posTo;
    firstWord = other.firstWord;
    sql = other.sql;
    statementType = other.statementType;
    none = other.none;
    refused = other.refused;
    why = other.why;
    pending = other.pending;
    columnFrom = other.columnFrom;
    columnTo = other.columnTo;
    sqlGiven = other.sqlGiven;
    unclosedTo = other.unclosedTo;
    blankInside = other.blankInside;
    one = other.one;
    notInEditor = other.notInEditor;
    return *this;
}

//toSyntaxAnalyzer::toSyntaxAnalyzer(toSqlText *parent)
toSyntaxAnalyzer::toSyntaxAnalyzer(QObject *parent)
    : QObject(parent)
{
}

QColor toSyntaxAnalyzer::getColor(toSyntaxAnalyzer::WordClassEnum type) const
{
    if (Colors.contains(type))
        return Colors[type];
    throw QString("Unknown color reference: %1").arg(type);
}

toSyntaxAnalyzer::~toSyntaxAnalyzer()
{
}

QString toSyntaxAnalyzer::unendedAbove(int line, int unitLine)
{
    return QCoreApplication::translate("toWorksheet", "Not run: nothing ends the statement at line %1, and a block or routine begins "
                                       "at line %2 below it. End the statement with ; (or remove it), then run this again.").arg(line).arg(unitLine);
}

QString toSyntaxAnalyzer::unendedAboveDelimiter(int line, int delimiterLine)
{
    return QCoreApplication::translate("toWorksheet", "Not run: nothing ends the statement at line %1, and a DELIMITER line follows "
                                       "at line %2. End the statement with ; (or remove it), then run this again.").arg(line).arg(delimiterLine);
}

QString toSyntaxAnalyzer::routineUnended(int line)
{
    return QCoreApplication::translate("toWorksheet", "Not run: where the routine that begins at line %1 ends could not be read, so what "
                                       "the server would run with it is not known. Write it between DELIMITER lines (DELIMITER //, "
                                       "the routine ended with //, then DELIMITER ;), then run this again.").arg(line);
}

QString toSyntaxAnalyzer::modeUnread()
{
    return QCoreApplication::translate("toWorksheet", "Not run: the session's sql_mode could not be read, and where a statement of this text "
                                       "ends depends on the mode. Set it (SET SESSION sql_mode = '...'), then run this again.");
}
