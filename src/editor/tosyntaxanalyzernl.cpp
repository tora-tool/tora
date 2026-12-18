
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

#include "editor/tosyntaxanalyzernl.h"
#include "core/toconfiguration.h"
#include "core/toconnection.h"
#include "parsing/toscriptsplit.h"
#include "core/toeditorconfiguration.h"
#include "core/tostyle.h"
#include "editor/tosqltext.h"
#include "parsing/toscilexersql.h"

#include <QtCore/QString>
#include <QtCore/QRegularExpression>
#include <QtCore/QtDebug>

toSyntaxAnalyzerNL::toSyntaxAnalyzerNL(toSqlText *parent)
    : toSyntaxAnalyzer(parent)
{}

toSyntaxAnalyzerNL::~toSyntaxAnalyzerNL()
{}


toSyntaxAnalyzer::statementList toSyntaxAnalyzerNL::getStatements(QString const& text)
{
    return getStatements(text, 0); // 0 => no line limit, return all statements
}

namespace
{
// The editor counts a line in characters, the text in UTF-16 units
int toUnits(const QString &of, int characters)
{
    int unit = 0;
    for (; characters > 0 && unit < of.size(); --characters)
        unit += of.at(unit).isHighSurrogate() && unit + 1 < of.size() ? 2 : 1;
    return unit;
}

int toCharacters(const QString &of, int units)
{
    int characters = 0;
    for (int unit = 0; unit < units && unit < of.size(); ++characters)
        unit += of.at(unit).isHighSurrogate() && unit + 1 < of.size() ? 2 : 1;
    return characters;
}

}

// The statements are those the editor's thread found for the text as it
// stands: cut where a script's are, at a semicolon or at "/", and at the
// blank lines the grammar takes for ends when the option says so. Nothing
// is cut here: until they are known the answer is none, and pending.
toSyntaxAnalyzer::statement toSyntaxAnalyzerNL::getStatementAt(unsigned line, unsigned linePos)
{
    toSqlText *editor = qobject_cast<toSqlText *>(parent());
    toSyntaxAnalyzer::statement nothing;
    nothing.none = true;
    if (!editor->statementsKnown())
    {
        nothing.pending = true;
        return nothing;
    }
    if (int(line) >= editor->lines())
        return nothing;

    // Two on one line are two statements: the cursor is in the last of them
    // that begins at or before it, so the space between two belongs to the
    // first; before the first of a line it is in that one.
    const int column = toUnits(editor->text(int(line)), int(linePos));
    const toScriptSplit::Statement *chosen = toScriptSplit::at(editor->statements(), int(line) + 1, column);
    if (!chosen)
        return nothing;
    // The mode not known: a statement whose end depends on it is not chosen
    if (chosen->undecided)
    {
        nothing.refused = true;
        return nothing;
    }
    // A routine whose end was not seen: the server may run more with it
    if (chosen->bodyUnknown)
    {
        nothing.refused = true;
        nothing.why = routineUnended(chosen->firstLine);
        return nothing;
    }
    // Not ended by anything written: the blank line above a block is no end
    if (chosen->unitBelow)
    {
        nothing.refused = true;
        nothing.why = chosen->delimiterBelow ? unendedAboveDelimiter(chosen->firstLine, chosen->unitBelow)
                                             : unendedAbove(chosen->firstLine, chosen->unitBelow);
        return nothing;
    }
    toSyntaxAnalyzer::statement found(chosen->firstLine - 1, chosen->lastLine - 1);
    found.columnFrom = toCharacters(editor->text(found.lineFrom), chosen->firstColumn);
    found.columnTo = toCharacters(editor->text(found.lineTo), chosen->endColumn);
    // What is sent is the statement as it was cut, without what ends it. A
    // command of the client, and EXEC, which is cut as the block it stands
    // for, are read from the editor as they are written.
    if (!chosen->sqlplus && !chosen->rewritten)
    {
        found.sql = chosen->sql;
        found.sqlGiven = true;
    }
    if (chosen->noSlash)
        found.unclosedTo = chosen->lastLine;
    found.blankInside = chosen->blankInside;
    return found;
}

bool toSyntaxAnalyzerNL::statementAfter(const statement &of, int &line, int &column)
{
    toSqlText *editor = qobject_cast<toSqlText *>(parent());
    if (!editor->statementsKnown())
        return false;
    const toScriptSplit::Statement *next = toScriptSplit::after(editor->statements(), of.lineFrom + 1,
                                                                toUnits(editor->text(of.lineFrom), of.columnFrom));
    if (!next || next->firstLine - 1 >= editor->lines())
        return false;
    line = next->firstLine - 1;
    column = toCharacters(editor->text(line), next->firstColumn);
    return true;
}

toSyntaxAnalyzer::statementList toSyntaxAnalyzerNL::getStatements(QString const& text, int lineLimit)
{
    QRegularExpression NL("\\r?\\n"); // TODO mac?, static variable can be used in both threads(can not be static)
    QRegularExpression WS(QRegularExpression::anchoredPattern("\\s*"));
    QRegularExpression SEMI(QRegularExpression::anchoredPattern(".*;\\s*(--\\s*)?"), QRegularExpression::DotMatchesEverythingOption);

    toSyntaxAnalyzer::statementList retval;

    QStringList lines = text.split(NL);
    unsigned lineStart = 0, lineEnd = 0;
    unsigned lineNumber = 1;
    bool splitOnSemi = false;
    for (const auto linesCopy = lines; QString const &line : linesCopy)
    {
        if ( WS.match(line).hasMatch())
        {
            // Empty line found
            if ( lineStart && lineEnd )
            {
                retval << statement(lineStart-1, lineEnd-1); // QScintilla lines start from 0th although reported as 1st
                lineStart = 0; // reset marker to initial value
                splitOnSemi = false; // reset this flag
            }
        }
        else
        {
            // Non-Empty line found
            if ( lineStart == 0)
            {
                // try to deduce statement type
                QStringList words = line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
                for (const auto wordsCopy = words; QString const &word : wordsCopy)
                {
                    switch (statementClass(word))
                    {
                        case SELECT:
                        case DML:
                            splitOnSemi = true;
                            goto LINE_CLASIFIED;
                        case DDL:   // CREATE
                        case PLSQL: // DECLATE/BEGIN/CALL
                        case OTHER: // ALTER SESSION ..., ANALYZE, SET ROLE, EXPLAIN (never returned from statementClass)
                            splitOnSemi = false;
                            goto LINE_CLASIFIED;
                        case SQLPLUS:
                            splitOnSemi = false;
                            // TODO this is commented out as wo do not support sqlplus commands yet
                            // retval << statement(lineNumber, lineNumber);
                            // lineStart = 0;
                            goto LINE_IGNORED;
                        case UNKNOWN:
                        case COMMENT:
                            goto LINE_IGNORED;
                        default:
                            continue;
                    }
                    break; // iterate only once unless "continue" is called
                }
LINE_CLASIFIED:
                lineStart = lineNumber;
            }
LINE_IGNORED:
            lineEnd = lineNumber;
        }

        if(splitOnSemi && SEMI.match(line).hasMatch())
        {
            if ( lineStart && lineEnd )
            {
                retval << statement(lineStart-1, lineEnd-1);
                lineStart = 0;
            }
        }

        lineNumber++;

        // if lineLimit is defined and last detected statement if beyond this limit, return what we have
        if (lineLimit && !retval.isEmpty() && retval.last().lineTo >= lineLimit)
            return retval;
    }

    // Handle the last line (if non-empty)
    if ( lineStart && lineEnd )
    {
        retval << statement(lineStart-1, lineEnd-1);
    }

    return retval;
}

QsciLexer * toSyntaxAnalyzerNL::createLexer(QObject *parent)
{
    return new toSciLexerSQL(parent);
}

void toSyntaxAnalyzerNL::sanitizeStatement(statement &stat)
{
    toSqlText *editor = qobject_cast<toSqlText *>(parent());
    stat.posFrom = stat.columnFrom >= 0 ? editor->positionFromLineIndex(stat.lineFrom, stat.columnFrom)
                   : editor->SendScintilla(QsciScintilla::SCI_POSITIONFROMLINE, stat.lineFrom);
    stat.posTo = stat.columnTo >= 0 ? editor->positionFromLineIndex(stat.lineTo, stat.columnTo)
                 : editor->SendScintilla(QsciScintilla::SCI_GETLINEENDPOSITION, stat.lineTo);
    // no text to read between positions that do not follow each other
    if (stat.posFrom < 0 || stat.posTo < stat.posFrom)
    {
        stat.none = true;
        stat.sql.clear();
        return;
    }
    // Refresh styles before reading tokens. Newly inserted text can retain stale
    // styles until the next paint.
    editor->SendScintilla(QsciScintilla::SCI_COLOURISE, 0, stat.posTo);
    if (stat.sqlGiven)
    {
        stat.firstWord = firstEditorWord(stat.posFrom, stat.posTo);
        stat.statementType = statementClass(stat.firstWord);
        if (stat.firstWord.isEmpty() || stat.statementType == UNKNOWN)
        {
            // (behind comments, when no style told them from the words)
            const QString first = toScriptSplit::bare(stat.sql, toScriptSplit::Dialect(qBound(0, editor->statementDialect(), 2))).section(' ', 0, 0);
            if (statementClass(first) != UNKNOWN || stat.firstWord.isEmpty())
            {
                stat.firstWord = first;
                stat.statementType = statementClass(first);
            }
        }
        return;
    }

    char *buf = new char[stat.posTo - stat.posFrom + 1];

    QString lastWord;
    int wordStyle, lastPos;

    qDebug() << "- 0 -----------";
    editor->SendScintilla(QsciScintilla::SCI_GETTEXTRANGE, stat.posFrom, stat.posTo, buf);
    qDebug() << buf;

    stat.firstWord = firstEditorWord(stat.posFrom, stat.posTo);
    qDebug() << stat.firstWord << "..." << lastWord;

    stat.statementType = statementClass(stat.firstWord);

    qDebug() << "- 1 -------------";

    lastWord = lastEditorWord(stat.posFrom, stat.posTo, lastPos); // lastPos is "out" variable

    qDebug() << "- 2 -------------";

    // omit the trailing semicolon (PLSQL block)
    // TODO: this fails for CREATE TRIGGER or CREATE TYPE BODY (these statements end with: "END object_name? ;"
    if ( stat.statementType != PLSQL && lastWord.endsWith(";")) // "select * from (select * from dual);" the last word is ");"
        stat.posTo = editor->SendScintilla(QsciScintilla::SCI_POSITIONBEFORE, lastPos);
    else if (lastWord == "/")
        stat.posTo = editor->SendScintilla(QsciScintilla::SCI_POSITIONBEFORE, lastPos);

    editor->SendScintilla(QsciScintilla::SCI_GETTEXTRANGE, stat.posFrom, stat.posTo, buf);
    stat.sql = editor->convertTextS2Q(buf);
    delete []buf;

    // Pre-23ai Oracle rejects trailing SQL semicolons (ORA-00933, ORA-00922).
    // Preserve CREATE terminators for PL/SQL. Fall back to the first token when
    // editor styles are unavailable or the statement ends in a number.
    QString first = stat.firstWord;
    if (first.isEmpty() || stat.statementType == UNKNOWN)
    {
        static const QRegularExpression word("^\\s*(\\w+)");
        first = word.match(stat.sql).captured(1);
    }
    const statementClassEnum kind = stat.statementType == UNKNOWN ? statementClass(first) : stat.statementType;
    // no styles to read the words by (another lexer colors the text, or
    // none): the statement is still known by its first word
    if (stat.firstWord.isEmpty())
    {
        stat.firstWord = first.isEmpty() ? stat.sql.trimmed().section(QRegularExpression("\\s"), 0, 0) : first;
        stat.statementType = kind;
    }
    if (kind == SELECT || kind == DML || (kind == DDL && first.compare(QLatin1String("CREATE"), Qt::CaseInsensitive) != 0))
    {
        int last = stat.sql.size();
        while (last > 0 && stat.sql.at(last - 1).isSpace())
            --last;
        if (last > 0 && stat.sql.at(last - 1) == QLatin1Char(';'))
            stat.sql.truncate(last - 1);
    }
}

QString toSyntaxAnalyzerNL::firstEditorWord(int posFrom, int posTo)
{
    toSqlText *editor = qobject_cast<toSqlText *>(parent());
    // the styles read below are this analyzer's lexer's: another colors the text
    if (!qobject_cast<QsciLexerSQL *>(editor->lexer()))
        return QString();
    char *buf = new char[posTo - posFrom + 1];
    QString retval;

    // iterate QScintilla word-by-word and query it's style (forward)
    // stop at the 1st interesting word, like SELECT, CREATE, ... to detect statement type
    for (int pos = posFrom; pos < posTo; )
    {
        long end_pos = editor->SendScintilla(QsciScintilla::SCI_WORDENDPOSITION, pos, (long)false);

        int style = editor->SendScintilla(QsciScintilla::SCI_GETSTYLEAT, pos) & 0x1f;
        editor->SendScintilla(QsciScintilla::SCI_GETTEXTRANGE, pos, end_pos, buf);

        qDebug() << buf << ':' << style;

        switch (style)
        {
            case QsciLexerSQL::Default: // assuming Default=0 is used for white space only
            case QsciLexerSQL::Comment:
            case QsciLexerSQL::CommentLine:
            case QsciLexerSQL::CommentDoc:
            case QsciLexerSQL::PlusComment:
                //case QsciLexerSQL::CommentLineHash: illegal for Oracle
            case  QsciLexerSQL::CommentDocKeyword:
            case  QsciLexerSQL::CommentDocKeywordError:
                pos = end_pos;
                continue;
        }

        editor->SendScintilla(QsciScintilla::SCI_GETTEXTRANGE, pos, end_pos, buf);
        retval = editor->convertTextS2Q(buf);
        break;
    }
    delete []buf;
    return retval;
}

QString toSyntaxAnalyzerNL::lastEditorWord(int posFrom, int posTo, int &lastPos)
{
    toSqlText *editor = qobject_cast<toSqlText *>(parent());
    // the styles read below are this analyzer's lexer's: another colors the text
    if (!qobject_cast<QsciLexerSQL *>(editor->lexer()))
        return QString();
    char *buf = new char[posTo - posFrom + 1];
    QString retval;

    // iterate QScintilla word-by-word and query it's style (backwards)
    // stop at the last interesting word, to exclude ';' or '/'
    for (int pos = posTo; pos > posFrom; )
    {
        long start_pos = editor->SendScintilla(QsciScintilla::SCI_WORDSTARTPOSITION, pos, (long)false);

        editor->SendScintilla(QsciScintilla::SCI_GETTEXTRANGE, start_pos, pos, buf);

        int styleX = editor->SendScintilla(QsciScintilla::SCI_GETSTYLEAT, pos) & 0x1f;
        int style = editor->SendScintilla(QsciScintilla::SCI_GETSTYLEAT, start_pos) & 0x1f;

        qDebug() << buf << ':' << style;

        switch (style)
        {
            case QsciLexerSQL::Default: // assuming Default=0 is used for white space only
            case QsciLexerSQL::Comment:
            case QsciLexerSQL::CommentLine:
            case QsciLexerSQL::CommentDoc:
            case QsciLexerSQL::PlusComment:
                //case QsciLexerSQL::CommentLineHash: illegal for Oracle
            case  QsciLexerSQL::CommentDocKeyword:
            case  QsciLexerSQL::CommentDocKeywordError:
                pos = start_pos;
                continue;
        }

        editor->SendScintilla(QsciScintilla::SCI_GETTEXTRANGE, start_pos, pos, buf);
        retval = editor->convertTextS2Q(buf);
        lastPos = pos;
        break;
    }

    delete []buf;
    return retval;
}

toSyntaxAnalyzerNL::statementClassEnum toSyntaxAnalyzerNL::statementClass(QString const& firstWord)
{
    if (SELECT_INTRODUCERS.contains(firstWord.toUpper()))
        return SELECT;
    else if (DML_INTRODUCERS.contains(firstWord.toUpper()))
        return DML;
    else if ( DDL_INTRODUCERS.contains(firstWord.toUpper()))
        return DDL;
    else if ( PLSQL_INTRODUCERS.contains(firstWord.toUpper()))
        return PLSQL;
    else if ( SQLPLUS_INTRODUCERS.contains(firstWord.toUpper()))
        return SQLPLUS;
    else  if (firstWord.startsWith("--"))
        return COMMENT;
    else  if (firstWord.startsWith("/*"))
        return COMMENT;
    return UNKNOWN;
}

QSet<QString> toSyntaxAnalyzerNL:: SELECT_INTRODUCERS = QSet<QString>()
        << "SELECT"
        << "WITH"
        << "("     // "(select * from dual)"
        << "SHOW"; // MySQL

QSet<QString> toSyntaxAnalyzerNL:: DML_INTRODUCERS = QSet<QString>()
        //<< "SELECT"
        //<< "WITH"
        << "INSERT"
        << "UPDATE"
        << "DELETE"
        << "MERGE";

QSet<QString> toSyntaxAnalyzerNL::DDL_INTRODUCERS = QSet<QString>()  // see Oracle SQL reference (CREATE ... statement)
        << "CREATE"
        << "DROP"
        << "ANALYZE"
        << "ADMINISTER"	   
        << "ALTER"
        << "COMMENT"
        << "CLUSTER"
        << "CONTEXT"
        << "DATABASE"
        << "DIMENSION"
        << "DIRECTORY"
        << "DISKGROUP"
        << "EDITION"
        << "FLASHBACK"
        << "FUNCTION"
        << "INDEX"
        << "INDEXTYPE"
        << "JAVA"
        << "LIBRARY"
        << "MATERIALIZED"
        << "OPERATOR"
        << "OUTLINE"
        << "PACKAGE"
        << "PROCEDURE"
        << "PROFILE"
        << "RESTORE"
        << "ROLE"
        << "ROLLBACK"
        << "SEQUENCE"
        << "SYNONYM"
        << "TABLE"
        << "TABLESPACE"
        << "TRIGGER"
        << "TYPE"
        << "VIEW"
        << "USER"
        << "VIEW";

QSet<QString> toSyntaxAnalyzerNL::PLSQL_INTRODUCERS = QSet<QString>()
        << "DECLARE"
        << "BEGIN"
        << "CALL";

QSet<QString> toSyntaxAnalyzerNL::SQLPLUS_INTRODUCERS = QSet<QString>()
        << "REM"
        << "ASSIGN"
        << "PROMPT"
        << "COLUMN"
        << "SPOOL"
        << "STORE"
        << "SET"
        << "DEFINE"
        << "EXEC"
        << "UNDEFINE";
