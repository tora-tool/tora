// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.


#include "parsing/tosqltokens.h"
#include "parsing/tostatementends.h"
#include "parsing/toscriptsplit.h"

#include <QtCore/QRegularExpression>

#include <algorithm>

namespace
{
using toSqlTokens::Reader;
using toSqlTokens::Token;

// An argument of EXEC without the comment that ends its line: a block is made
// of it on one line, and "END" must not come to stand in the comment.
QString withoutLineComment(const QString &call)
{
    Reader reader(call, toScriptSplit::Oracle);
    for (Token token = reader.next(); token.kind != toSqlTokens::End; token = reader.next())
        if (token.kind == toSqlTokens::Comment && call.at(token.start) == '-')
            return call.left(token.start);
    return call;
}

// A MySQL statement without its comments, texts and names as they are;
// a comment the server may run stays
QString withoutComments(const QString &sql, int textModes)
{
    QString code;
    Reader reader(sql, toScriptSplit::MySql, textModes);
    qsizetype behind = 0;
    for (Token token = reader.next(); token.kind != toSqlTokens::End; token = reader.next())
    {
        code += QStringView(sql).mid(behind, token.start - behind);
        if (token.kind == toSqlTokens::Comment || token.kind == toSqlTokens::OpenComment)
            code += ' ';
        else
            code += QStringView(sql).mid(token.start, token.end - token.start);
        behind = token.end;
    }
    return code;
}

// What a comment the server may run holds: between its mark, with the
// version if it names one, and its end
QString executableText(const QString &sql, const Token &token)
{
    qsizetype from = token.start + (sql.at(token.start + 2) == '!' ? 3 : 4);
    while (from < token.end && sql.at(from).isDigit())
        ++from;
    const qsizetype to = token.kind == toSqlTokens::Executable ? token.end - 2 : token.end;
    return sql.mid(from, std::max<qsizetype>(0, to - from));
}

void bareInto(QString &bare, const QString &sql, toScriptSplit::Dialect dialect, bool executableComments, int textModes)
{
    Reader reader(sql, dialect, textModes);
    qsizetype behind = 0;
    for (Token token = reader.next(); token.kind != toSqlTokens::End; token = reader.next())
    {
        if (token.start > behind)
            bare += ' ';
        behind = token.end;
        switch (token.kind)
        {
            case toSqlTokens::Executable:
            case toSqlTokens::OpenExecutable:
                bare += ' ';
                if (executableComments)
                {
                    bareInto(bare, executableText(sql, token), dialect, true, textModes);
                    bare += ' ';
                }
                break;
            case toSqlTokens::Text:
            case toSqlTokens::Name:
            case toSqlTokens::OpenText:
                bare += QLatin1String("''");
                break;
            case toSqlTokens::Code:
                bare += QStringView(sql).mid(token.start, token.end - token.start);
                break;
            default:
                bare += ' ';
                break;
        }
    }
}
}

int toScriptSplit::textModesAfter(const QString &sql, int before)
{
    const QRegularExpression::PatternOptions any = QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption;
    // text the session holds is run: what it sets is not seen here
    static const QRegularExpression execute("^\\s*EXECUTE\\b", any);
    static const QRegularExpression set("^\\s*SET\\b", any);
    const QString code = withoutComments(sql, before);
    if (execute.match(code).hasMatch())
        return before | ModesUnknown;
    // in a comment the server runs or passes over by its version: it decides
    static const QRegularExpression conditional("/\\*M?!.*\\b(?:sql_mode|EXECUTE)\\b", any);
    if (conditional.match(code).hasMatch())
        return before | ModesUnknown;
    if (!set.match(code).hasMatch())
        return before;
    // the system variable; @sql_mode is a variable of the user's
    static const QRegularExpression variable("(?<![@\\w$])(?:@@(?:\\w+\\s*\\.\\s*)?)?`?sql_mode`?(?![\\w$])|@@`?sql_mode`?(?![\\w$])", any);
    // QString::count() counts matches that overlap
    qsizetype named = 0;
    for (QRegularExpressionMatchIterator each = variable.globalMatch(code); each.hasNext(); each.next())
        ++named;
    if (named == 0)
        return before;
    // the one form that is read: this session's mode set to a text without quotes or backslashes in it
    static const QRegularExpression session("^\\s*SET\\s+(?:(?:SESSION|LOCAL)\\s+|@@(?:(?:SESSION|LOCAL)\\s*\\.\\s*)?)?`?sql_mode`?\\s*:?=\\s*"
                                            "(?:'([^'\"\\\\]*)'|\"([^'\"\\\\]*)\")\\s*;?\\s*$", any);
    // and the one that leaves this session alone
    static const QRegularExpression later("^\\s*SET\\s+(?:(?:GLOBAL|PERSIST|PERSIST_ONLY)\\s+|@@(?:GLOBAL|PERSIST|PERSIST_ONLY)\\s*\\.\\s*)`?sql_mode`?\\s*:?=", any);
    if (named == 1 && later.match(code).hasMatch())
        return before;
    const QRegularExpressionMatch match = session.match(code);
    // in double quotes it is a text only without ANSI_QUOTES
    if (named != 1 || !match.hasMatch() || (match.hasCaptured(2) && (before & (AnsiQuotes | ModesUnknown))))
        return before | ModesUnknown;
    QStringList modes;
    for (const QString &each : (match.captured(1) + match.captured(2)).toUpper().split(',', Qt::SkipEmptyParts))
        modes << each.trimmed();
    int after = 0;
    // sets of modes that hold ANSI_QUOTES
    for (const char *each : { "ANSI_QUOTES", "ANSI", "DB2", "MAXDB", "MSSQL", "ORACLE", "POSTGRESQL" })
        if (modes.contains(QLatin1String(each)))
            after |= AnsiQuotes;
    if (modes.contains("NO_BACKSLASH_ESCAPES"))
        after |= NoBackslashEscapes;
    return after;
}

QString toScriptSplit::bare(const QString &sql, Dialect dialect, bool executableComments, int textModes)
{
    QString bare;
    bareInto(bare, sql, dialect, executableComments, textModes);
    return bare.simplified().toUpper();
}

QString toScriptSplit::withoutEnd(const QString &sql, Dialect dialect, bool semicolon, int textModes)
{
    // where the code is: a "/" or a ";" in a comment or a text is part of that
    QList<toSqlTokens::Token> code;
    {
        toSqlTokens::Reader reader(sql, dialect, textModes);
        for (toSqlTokens::Token token = reader.next(); token.kind != toSqlTokens::End; token = reader.next())
            if (token.kind == toSqlTokens::Code)
                code << token;
    }
    qsizetype end = sql.size();
    // the last sign before the end, if it is code
    const auto last = [&]() -> QChar
    {
        while (end > 0 && sql.at(end - 1).isSpace())
            --end;
        while (!code.isEmpty() && code.last().start >= end)
            code.removeLast();
        return end > 0 && !code.isEmpty() && code.last().end >= end ? sql.at(end - 1) : QChar();
    };
    if (last() == '/')
    {
        // alone on its line, as a script has it behind a unit
        qsizetype before = end - 1;
        while (before > 0 && sql.at(before - 1).isSpace() && sql.at(before - 1) != '\n')
            --before;
        if (before == 0 || sql.at(before - 1) == '\n')
            --end;
    }
    if (semicolon)
        while (last() == ';')
            --end;
    last();
    return sql.left(end);
}

namespace
{
    // Where a statement ended, and what ended statements there
    struct Mark
    {
        qsizetype line = 0, column = 0;
        QString delimiter;
    };
    // tokens read ahead to see whether a unit begins (tests count them)
    thread_local qint64 lookaheadTokens = 0;

    struct Cut
    {
        QList<toScriptSplit::Statement> statements;
        QList<Mark> marks;      // one for each statement
        bool unsure = false;    // a statement left the modes unknown
        bool canceled = false;  // given up on the way: not the statements of the text
    };
    void cut(const QString &script, toScriptSplit::Dialect dialect, int textModes, int whenUnsure, Cut &result, bool fixed = false, bool blankEnds = false,
             toScriptSplit::Judging *judging = nullptr);

    bool same(const toScriptSplit::Statement &a, const toScriptSplit::Statement &b)
    {
        return a.sql == b.sql && a.firstLine == b.firstLine && a.lastLine == b.lastLine && a.block == b.block && a.sqlplus == b.sqlplus;
    }
}

namespace
{
    QList<toScriptSplit::Statement> splitBy(const QString &script, toScriptSplit::Dialect dialect, int textModes, bool fixed, bool blankEnds = false,
                                            toScriptSplit::Judging *judging = nullptr);
}

QList<toScriptSplit::Statement> toScriptSplit::split(const QString &script, Dialect dialect, int textModes)
{
    return splitBy(script, dialect, textModes, false);
}

namespace
{
using namespace toScriptSplit;
QList<Statement> splitBy(const QString &script, Dialect dialect, int textModes, bool fixed, bool blankEnds, Judging *judging)
{
    // the mode is not known as the script starts: every reading from its first statement
    const bool fromStart = dialect == MySql && (textModes & ModesUnknown);
    Cut first;
    if (!fromStart)
    {
        cut(script, dialect, textModes, -1, first, fixed, blankEnds, judging);
        if (first.canceled)
            return QList<Statement>();
        if (!first.unsure)
            return first.statements;
    }
    // A statement leaves sql_mode at something that cannot be read ahead:
    // the rest is cut in each of the four ways the session may read it then.
    // Where they agree the cut is right whichever it is; where they stop
    // agreeing, the rest is handed on whole, to be cut when the mode is known.
    Cut each[4];
    for (int modes = 0; modes < 4; ++modes)
    {
        cut(script, dialect, fromStart ? modes : textModes, modes, each[modes], fixed, blankEnds, judging);
        if (each[modes].canceled)
            return QList<Statement>();
    }
    qsizetype agreed = 0;
    for (;; ++agreed)
    {
        bool all = true;
        for (int modes = 0; modes < 4 && all; ++modes)
            all = agreed < each[modes].statements.size() && same(each[modes].statements.at(agreed), each[0].statements.at(agreed));
        if (!all)
            break;
    }
    bool whole = true;
    for (int modes = 0; modes < 4; ++modes)
        whole = whole && each[modes].statements.size() == agreed;
    QList<Statement> statements = each[0].statements.mid(0, agreed);
    if (whole)
        return statements;
    const Mark mark = agreed > 0 ? each[0].marks.at(agreed - 1) : Mark();
    QStringList lines = script.split('\n').mid(mark.line);
    if (!lines.isEmpty())
        lines[0] = QString(mark.column, QLatin1Char(' ')) + lines[0].mid(mark.column);
    Statement rest;
    rest.undecided = true;
    // to its last line that holds something
    while (lines.size() > 1 && lines.last().trimmed().isEmpty())
        lines.removeLast();
    rest.lastLine = int(mark.line + lines.size());
    // from its first line that holds something
    while (lines.size() > 1 && lines.first().trimmed().isEmpty())
        lines.removeFirst();
    rest.sql = lines.join('\n');
    rest.firstLine = rest.lastLine - int(lines.size()) + 1;
    rest.delimiter = mark.delimiter;
    while (rest.firstColumn < lines.first().size() && lines.first().at(rest.firstColumn).isSpace())
        ++rest.firstColumn;
    rest.endColumn = int(lines.last().size());
    if (!rest.sql.trimmed().isEmpty())
        statements << rest;
    return statements;
}

}

QList<toScriptSplit::Statement> toScriptSplit::splitRest(const Statement &rest, Dialect dialect, int textModes)
{
    // DELIMITER as it stood, on a line of its own before the first
    const bool own = dialect == MySql && !rest.delimiter.isEmpty() && rest.delimiter != ";";
    const int shift = rest.firstLine - 1 - (own ? 1 : 0);
    QList<Statement> statements = split((own ? "DELIMITER " + rest.delimiter + "\n" : QString()) + rest.sql, dialect, textModes);
    for (Statement &each : statements)
    {
        each.firstLine += shift;
        each.lastLine += shift;
        if (each.unitBelow)
            each.unitBelow += shift;
    }
    return statements;
}

namespace
{
    thread_local qint64 readings = 0;
    // seen: the rests already read every way, by where they begin, what
    // ends statements there and their text; one rest is reached by many
    // readings of what stands above it
    bool unendedReading(const toScriptSplit::Statement &rest, toScriptSplit::Dialect dialect, int depth, int &budget, qsizetype &characters,
                        toScriptSplit::Unended &found, QSet<QString> &seen)
    {
        using namespace toScriptSplit;
        const QString key = QString("%1:%2:%3:%4").arg(rest.firstLine).arg(rest.firstColumn).arg(rest.delimiter).arg(qHash(rest.sql));
        if (seen.contains(key))
            return false;
        seen.insert(key);
        for (const int modes : { 0, int(AnsiQuotes), int(NoBackslashEscapes), int(AnsiQuotes | NoBackslashEscapes) })
        {
            // the work is bounded by what is read again: it runs before the
            // script, on the window's thread
            characters -= rest.sql.size();
            if (--budget < 0 || characters < 0)
            {
                budget = -1;
                return false;
            }
            ++readings;
            for (const Statement &each : splitRest(rest, dialect, modes))
            {
                if (each.unitBelow || each.bodyUnknown)
                {
                    found.line = each.firstLine;
                    found.unit = each.unitBelow;
                    found.delimiter = each.delimiterBelow;
                    found.routine = each.bodyUnknown ? each.firstLine : 0;
                    return true;
                }
                if (each.undecided)
                {
                    if (depth >= 8)
                    {
                        budget = -1;
                        return false;
                    }
                    if (unendedReading(each, dialect, depth + 1, budget, characters, found, seen))
                        return true;
                    if (budget < 0)
                        return false;
                }
            }
        }
        return false;
    }
}

qint64 toScriptSplit::readingsDone()
{
    return readings;
}

toScriptSplit::Unended toScriptSplit::unendedInAnyReading(const Statement &rest)
{
    Unended found;
    // a few changes of the mode read each way; past that nothing is known,
    // and the caller refuses the script
    int budget = 256;
    qsizetype characters = 400000;
    QSet<QString> seen;
    if (!unendedReading(rest, MySql, 0, budget, characters, found, seen))
        found.checked = budget >= 0;
    return found;
}

const toScriptSplit::Statement *toScriptSplit::at(const QList<Statement> &statements, int line, int column)
{
    const Statement *chosen = nullptr;
    for (const Statement &each : statements)
    {
        if (each.firstLine > line || each.lastLine < line)
            continue;
        if (chosen && each.firstLine == line && each.firstColumn > column)
            break;
        chosen = &each;
    }
    return chosen;
}

const toScriptSplit::Statement *toScriptSplit::after(const QList<Statement> &statements, int line, int column)
{
    for (const Statement &each : statements)
        if (each.firstLine > line || (each.firstLine == line && each.firstColumn > column))
            return &each;
    return nullptr;
}

qint64 toScriptSplit::lookaheadRead()
{
    return lookaheadTokens;
}

QList<toScriptSplit::Statement> toScriptSplit::splitUnrun(const QString &script, Dialect dialect, int textModes, bool blankEnds, Judging *judging)
{
    return splitBy(script, dialect, textModes, true, blankEnds, judging);
}

namespace
{
using namespace toScriptSplit;
// The blank lines the cutting took for ends, judged by the grammar: the
// pieces between two ends that are written out go to toStatementEnds, and
// those it does not part become one statement again.
void join(const QString &script, Dialect dialect, int textModes, Cut &result, Judging *judging)
{
    QList<Statement> &all = result.statements;
    QList<Statement> statements;
    QList<Mark> marks;
    for (qsizetype i = 0; i < all.size();)
    {
        // given up: the groups left are not judged
        if (judging && judging->canceled && judging->canceled->load(std::memory_order_relaxed))
        {
            result.canceled = true;
            return;
        }
        qsizetype last = i;
        while (all.at(last).blankEnd && last + 1 < all.size() && !all.at(last + 1).sqlplus && !all.at(last + 1).rewritten
               && !all.at(last + 1).undecided)
            ++last;
        if (last == i)
        {
            statements << all.at(i);
            marks << result.marks.at(i);
            ++i;
            continue;
        }
        QList<toStatementEnds::Piece> pieces;
        for (qsizetype k = i; k <= last; ++k)
            pieces << toStatementEnds::Piece { all.at(k).from, all.at(k).to, all.at(k).unit };
        // the semicolons a block keeps are no part of what is parsed
        while (pieces.last().end > pieces.last().start && script.at(pieces.last().end - 1) == ';')
            --pieces.last().end;
        toStatementEnds::Limits limits;
        if (judging)
        {
            limits.milliseconds = judging->milliseconds;
            limits.canceled = judging->canceled;
        }
        const toStatementEnds::Decision decision = toStatementEnds::decide(script, pieces, dialect, textModes, limits);
        if (judging)
            for (int late : decision.late)
                judging->late << Judging::Late { all.at(i + late).lastLine + 1, all.at(i + late).to - all.at(i + late).from,
                                                 all.at(i + late + 1).to - all.at(i + late + 1).from };
        for (qsizetype k = i; k <= last;)
        {
            qsizetype to = k;
            while (to < last && !decision.ends.value(to - i))
                ++to;
            Statement one = all.at(k);
            if (to > k)
            {
                const Statement &end = all.at(to);
                one.sql = script.mid(one.from, end.to - one.from);
                one.to = end.to;
                one.lastLine = end.lastLine;
                one.endColumn = end.endColumn;
                one.block = end.block;
                one.unit = end.unit;
                one.blankEnd = end.blankEnd;
                one.joined = true;
            }
            statements << one;
            marks << result.marks.at(to);
            k = to + 1;
        }
        i = last + 1;
    }
    all = statements;
    result.marks = marks;
}

void cut(const QString &script, Dialect dialect, int textModes, int whenUnsure, Cut &result, bool fixed, bool blankEnds, Judging *judging)
{
    QList<Statement> &statements = result.statements;
    // what unitAt() last answered for (a change of the modes forgets it)
    qsizetype unitLookedFrom = -1, unitLookedTo = -1;
    // A statement that begins like this is PL/SQL: its semicolons are its
    // own, and it runs to a line that holds "/" alone
    static const QRegularExpression oracleUnit(
        "^(?:BEGIN\\b|DECLARE\\b|<<|WITH (?:FUNCTION|PROCEDURE)\\b|"
        "CREATE (?:OR REPLACE )?(?:(?:NON)?EDITIONABLE )?(?:(?:NO )?FORCE )?(?:(?:NON)?EDITIONABLE )?"
        "(?:PACKAGE|PROCEDURE|FUNCTION|TRIGGER|TYPE|LIBRARY)\\b)");
    // MySQL: a stored routine, trigger or event, which may have a body of
    // statements. BEGIN alone starts a transaction there.
    static const QRegularExpression mysqlUnit(
        "^CREATE (?:OR REPLACE )?(?:DEFINER ?= ?\\S+ )?(?:SQL SECURITY \\w+ )?(?:AGGREGATE )?(?:PROCEDURE|FUNCTION|TRIGGER|EVENT)\\b|^BEGIN NOT ATOMIC\\b");
    // PostgreSQL: a routine, whose body may be written BEGIN ATOMIC
    static const QRegularExpression routine("^CREATE (?:OR REPLACE )?(?:FUNCTION|PROCEDURE)\\b");
    // Honor custom delimiters for compound bodies. Split ordinary statements at
    // semicolons so each result is read separately.
    static const QRegularExpression mysqlWhole("^(?:CREATE|BEGIN|ALTER (?:DEFINER ?= ?\\S+ )?EVENT)\\b");
    // MySQL: what ends a statement, as DELIMITER sets it
    static const QRegularExpression delimiterLine("^\\s*DELIMITER\\s+(\\S+)\\s*$", QRegularExpression::CaseInsensitiveOption);
    // Commands of SQL*Plus end with their line, or go on to the next one
    // when it ends in a hyphen (not one of a row of them, as in "prompt -----"). SET is one unless it is the SQL statement of
    // that name. REM is a comment to the end of its line: it goes on nowhere.
    static const QRegularExpression command(
        "^\\s*(?:@|(?:REM|REMARK|PROMPT|COLUMN|COL|SPOOL|STORE|DEFINE|UNDEFINE|WHENEVER|SHOW|ACCEPT|VARIABLE|VAR|PRINT|EXIT|QUIT|"
        "TTITLE|BTITLE|REPHEADER|REPFOOTER|COMPUTE|BREAK|CLEAR|PAUSE|HOST|START|CONNECT|DISCONNECT|ASSIGN)\\b|SET\\s+(?!TRANSACTION\\b|ROLE\\b|CONSTRAINTS?\\b))",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression remark("^\\s*REM(?:ARK)?\\b", QRegularExpression::CaseInsensitiveOption);
    // These have no reading as SQL; any other may be the next line of a
    // statement with a blank line in it ("update t", a blank line, "set a = 1")
    static const QRegularExpression freeText("^\\s*(?:@|(?:REM|REMARK|PROMPT)\\b)", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression blankLines("^\\s*SET\\s+SQLBL(?:ANKLINES)?\\s+(ON|OFF)\\s*;?\\s*$", QRegularExpression::CaseInsensitiveOption);
    // whether a blank line may end a statement here: SET SQLBLANKLINES ON says no
    bool blankNow = blankEnds;
    static const QRegularExpression exec("^\\s*EXEC(?:UTE)?\\s+(?!IMMEDIATE\\b)(.+?);?\\s*$",
                                         QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    // DOC[UMENT] opens text for the reader, to a line that holds "#" alone
    static const QRegularExpression document("^\\s*DOC(?:UMENT)?\\s*$", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression continued("(?<!-)-\\s*$");

    // where each line begins; a line ends before its "\n", or with the text
    QList<qsizetype> lineStart { 0 };
    for (qsizetype i = 0; i < script.size(); ++i)
        if (script.at(i) == '\n')
            lineStart << i + 1;
    const qsizetype lineCount = lineStart.size();
    const auto lineOf = [&](qsizetype at)
    {
        return qsizetype(std::upper_bound(lineStart.cbegin(), lineStart.cend(), at) - lineStart.cbegin()) - 1;
    };
    const auto lineEnd = [&](qsizetype line)
    {
        return line + 1 < lineCount ? lineStart.at(line + 1) - 1 : script.size();
    };
    const auto lineText = [&](qsizetype line)
    {
        return script.mid(lineStart.at(line), lineEnd(line) - lineStart.at(line));
    };

    Reader reader(script, dialect, textModes);
    QString delimiter = ";";
    // The statement being read: where its text begins, its first character
    // that is no blank (-1: none yet) and behind its last one
    qsizetype from = 0, first = -1, content = 0;
    // it holds code, not only comments: a command of SQL*Plus counts as
    // one only before that
    bool hasCode = false;
    // it holds something the database is to get
    bool hasContent = false;
    // with no blank line as an end: the first one in its code (Statement::blankInside)
    int blankInside = 0;
    // how it begins, as bare() gives it, to tell what kind it is
    QString head;
    int headTokens = 0;
    bool unit = false;
    qsizetype headBehind = 0;
    // PostgreSQL, as psql counts: brackets that are open, and in CREATE
    // FUNCTION or PROCEDURE the BEGIN and CASE of a body written
    // BEGIN ATOMIC that no END has closed. A semicolon inside either ends nothing.
    int brackets = 0, bodies = 0;
    // brackets open, in every dialect: only for Statement::blankInside
    int depth = 0;
    // what each open one is, B a body and C a CASE, and the last thing read
    // that is no comment: END, CASE and BEGIN behind "." or AS are names
    QByteArray kinds;
    QString above;
    // the BEGIN last read stands where a body may begin
    bool beginOpens = false;
    // Blank lines in the statement being read that may be its end. The
    // statement is read on through them, so that what it is and what is
    // open in it are known where a written end comes; the grammar judges
    // them then. Each has the first words behind it: a unit may begin there.
    struct Gap
    {
        // where the text above it ends, behind the last character of that
        // which is no blank, where the text below begins, its first token
        qsizetype end = 0, content = 0, resume = 0, next = -1;
        QString head;
        int tokens = 0, checked = -1;
    };
    QList<Gap> gaps;
    // the first of them whose first words are not all read yet, and the
    // first that may still turn out to begin a unit
    qsizetype liveGap = 0, unitFrom = 0;
    // behind the last of them: something the database is to get, and code
    bool tailContent = false, tailCode = false;
    // the line on which a statement last ended at its semicolon or delimiter
    qsizetype closedLine = -1;
    // behind what has been read
    qsizetype read = 0;
    // for the marks: the line being read and the column behind what was read of it
    qsizetype nowLine = 0, nowColumn = 0;

    const auto begins = [&]() { return head.simplified().toUpper(); };
    const auto isUnit = [&]()
    {
        if (dialect == Postgres)
            return false;
        if (!unit)
            unit = (dialect == MySql ? mysqlUnit : oracleUnit).match(begins()).hasMatch();
        return unit;
    };
    const auto staysWhole = [&]() { return mysqlWhole.match(begins()).hasMatch(); };
    // the words that tell are its first ones
    const auto toHead = [&](QStringView text)
    {
        if (headTokens < 48)
        {
            head += text;
            ++headTokens;
        }
        while (liveGap < gaps.size() && gaps.at(liveGap).tokens >= 48)
            ++liveGap;
        for (qsizetype g = liveGap; g < gaps.size(); ++g)
        {
            gaps[g].head += text;
            ++gaps[g].tokens;
        }
    };
    const auto spaceHeads = [&]()
    {
        head += ' ';
        for (qsizetype g = std::min(liveGap, gaps.size()); g < gaps.size(); ++g)
            gaps[g].head += ' ';
    };
    // the first of the blank lines behind which a unit begins
    const auto unitGap = [&]() -> qsizetype
    {
        const QRegularExpression &starts = dialect == Postgres ? routine : dialect == MySql ? mysqlUnit : oracleUnit;
        for (qsizetype g = unitFrom; g < gaps.size(); ++g)
        {
            Gap &gap = gaps[g];
            if (gap.checked != gap.tokens)
            {
                gap.checked = gap.tokens;
                if (starts.match(gap.head.simplified().toUpper()).hasMatch())
                    return g;
            }
            // its first words are all read: it is not looked at again
            if (g == unitFrom && gap.tokens >= 48)
                ++unitFrom;
        }
        return -1;
    };
    // MySQL: a routine read to the END that closes its body: a blank line
    // after it is one between statements. Each BEGIN and CASE opens what an
    // END closes. Counted as the tokens come, so that a blank line asks
    // nothing of the text above it again.
    struct Body
    {
        // What is open: B a BEGIN, C a CASE statement, E a CASE expression,
        // I an IF, L a LOOP, W a WHILE, R a REPEAT; how many compound
        // statements were opened and closed (not counting expressions)
        QByteArray kinds;
        int opened = 0, closed = 0;
        // an END that closed nothing, or not what was open; an END whose next
        // word says what it ends, and whether it stood where a statement
        // could begin
        bool broken = false, pendingEnd = false, pendingFirst = false;
        int depth = 0;
        // the body begun: before it, a statement begins anywhere outside
        // brackets but behind what reads on as an expression
        bool started = false;
        // items read since the last compound statement closed (its kind and
        // label, a semicolon)
        int sinceClose = 0;
        // the last things read: words, names (Q), texts, signs
        QString last, before, earlier;
        void open(char kind)
        {
            kinds.append(kind);
            if (kind != 'E')
                ++opened;
            started = true;
        }
        void pop()
        {
            const char kind = kinds.back();
            kinds.chop(1);
            if (kind == 'E')
                return;
            ++closed;
            sinceClose = -1;
        }
        void end()
        {
            // a CASE expression ends anywhere; a BEGIN only where a statement
            // could begin: elsewhere END is a column or its label
            if (kinds.endsWith('E'))
                pop();
            else if (pendingFirst)
            {
                if (kinds.endsWith('B'))
                    pop();
                else
                    broken = true;
            }
        }
        // A statement can begin here. No statement begins with a function,
        // so IF and REPEAT here are compound statements, elsewhere functions;
        // none stands in brackets, and in a CASE expression THEN and ELSE
        // are followed by values
        bool statementHere() const
        {
            static const QSet<QString> starts { ";", "BEGIN", "THEN", "ELSE", "DO", "LOOP", "REPEAT", ":", "ATOMIC" };
            // what an object's IF [NOT] EXISTS follows
            static const QSet<QString> objects { "PROCEDURE", "FUNCTION", "TRIGGER", "EVENT", "TABLE", "VIEW", "DATABASE", "SCHEMA", "INDEX",
                                                 "USER", "ROLE", "TABLESPACE", "SERVER", "SEQUENCE", "COLUMN", "PARTITION", "CONSTRAINT",
                                                 "KEY", "GROUP", "PACKAGE", "BODY", "SYNONYM" };
            // what a value follows, in a plain body
            static const QSet<QString> values { "RETURN", "SELECT", "SET", "WHERE", "HAVING", "ON", "AND", "OR", "NOT", "XOR", "WHEN", "BY",
                                                "LIKE", "IS", "IN", "BETWEEN", "VALUES", "VALUE", "DISTINCT", "ALL", "ANY", "SOME", "EXISTS",
                                                "DEFAULT", "INTERVAL", "DIV", "MOD", "UNTIL", "WHILE", "LIMIT", "OFFSET", ",", "=", "+", "-",
                                                "*", "/", "%", "<", ">", "<=", ">=", "<>", "!=", "<=>", "||", "&&", "|", "&", "^", "~", "!", ":=" };
            if (depth > 0 || kinds.endsWith('E'))
                return false;
            if (starts.contains(last))
                return true;
            return !started && !objects.contains(last) && !values.contains(last);
        }
        void word(const QString &now)
        {
            if (pendingEnd)
            {
                pendingEnd = false;
                static const QHash<QString, char> kindOf { { "IF", 'I' }, { "LOOP", 'L' }, { "WHILE", 'W' }, { "REPEAT", 'R' }, { "CASE", 'C' } };
                if (const auto kind = kindOf.constFind(now); kind != kindOf.cend())
                {
                    if (kinds.endsWith(kind.value()))
                        pop();
                    else
                        broken = true;
                    return;
                }
                end();
            }
            if (now == QLatin1String("("))
            {
                ++depth;
                return;
            }
            if (now == QLatin1String(")"))
            {
                depth = std::max(0, depth - 1);
                return;
            }
            if (now == QLatin1String(";") && depth == 0)
                started = true;
            // behind "." or AS it is a name, whatever it is spelled
            if (last == QLatin1String(".") || last == QLatin1String("AS"))
                return;
            if (now == QLatin1String("END"))
            {
                pendingEnd = true;
                // where a statement could begin: behind a semicolon, or
                // first in an empty body (BEGIN END, BEGIN NOT ATOMIC END)
                pendingFirst = last == QLatin1String(";") || last == QLatin1String("BEGIN")
                               || (last == QLatin1String("ATOMIC") && before == QLatin1String("NOT") && earlier == QLatin1String("BEGIN"));
                return;
            }
            static const QHash<QString, char> openers { { "BEGIN", 'B' }, { "CASE", 'C' }, { "IF", 'I' }, { "LOOP", 'L' }, { "WHILE", 'W' }, { "REPEAT", 'R' } };
            const auto opener = openers.constFind(now);
            if (opener == openers.cend())
                return;
            if (statementHere())
                open(opener.value());
            // a CASE elsewhere is a value, which a plain END closes
            else if (now == QLatin1String("CASE"))
                open('E');
        }
        void item(const QString &now)
        {
            ++sinceClose;
            earlier = before;
            before = last;
            last = now;
        }
        // Every compound statement opened is closed, and the routine ends
        // here: at a semicolon, or (at a blank line or the end of the text)
        // right behind the END of its body and the label or kind behind it
        bool over() const
        {
            Body now = *this;
            if (now.pendingEnd)
            {
                now.end();
                if (now.sinceClose < 0)
                    now.sinceClose = 0;
            }
            if (now.broken || !now.kinds.isEmpty())
                return false;
            // a plain body ends at its semicolon
            if (now.opened == 0)
                return last.endsWith(';');
            // a compound one right behind its END [kind] [label], then a
            // semicolon or (at a blank line or the end of the text) none
            static const QRegularExpression name("^[\\w$#\"`]+$");
            const bool semicolon = last.endsWith(';');
            const int behind = now.sinceClose - (semicolon ? 1 : 0);
            return now.closed > 0 && (behind <= 0 || (behind == 1 && name.match(semicolon ? before : last).hasMatch()));
        }
        // Every compound statement opened is closed, whatever follows
        bool closedAll() const
        {
            Body now = *this;
            if (now.pendingEnd)
                now.end();
            return !now.broken && now.kinds.isEmpty() && (now.closed > 0 || now.opened == 0);
        }
    } body;
    static const QRegularExpression word("[A-Z_][\\w$#]*|[;(),:]");
    const auto toBody = [&](const QString &text, bool code)
    {
        if (dialect != MySql)
            return;
        if (code)
            for (QRegularExpressionMatchIterator each = word.globalMatch(text); each.hasNext();)
                body.word(each.next().captured(0));
        body.item(text);
    };

    // the statement that ends at `end`. atLine < 0: it ends with what it
    // holds, not where the reading is
    bool atBlank = false;
    const auto close = [&](bool keepSemicolons, qsizetype end, qsizetype atLine)
    {
        // What stands between its blank lines, each for itself: the
        // grammar says which of them are one statement. A unit is whole.
        bool startsUnit = keepSemicolons || (dialect == Postgres && routine.match(begins()).hasMatch());
        if (!gaps.isEmpty() && !keepSemicolons)
        {
            for (const Gap &gap : std::as_const(gaps))
            {
                Statement piece;
                piece.blankEnd = true;
                piece.unit = startsUnit;
                startsUnit = false;
                piece.sql = script.mid(from, gap.end - from).trimmed();
                const qsizetype firstLine = lineOf(first), lastLine = lineOf(gap.content - 1);
                piece.firstLine = int(firstLine + 1);
                piece.firstColumn = int(first - lineStart.at(firstLine));
                piece.lastLine = int(lastLine + 1);
                piece.endColumn = int(gap.content - lineStart.at(lastLine));
                piece.from = from;
                while (piece.from < gap.end && script.at(piece.from).isSpace())
                    ++piece.from;
                piece.to = piece.from + piece.sql.size();
                statements << piece;
                result.marks << Mark { lastLine, qsizetype(piece.endColumn), delimiter };
                from = gap.resume;
                first = gap.next;
            }
            hasContent = tailContent;
        }
        gaps.clear();
        liveGap = unitFrom = 0;
        tailContent = tailCode = false;
        Statement statement;
        statement.blankEnd = atBlank;
        // a slash or a semicolon behind a blank line: what stands above ends there
        if (!atBlank && !hasContent && !statements.isEmpty())
            statements.last().blankEnd = false;
        atBlank = false;
        statement.sql = script.mid(from, end - from).trimmed();
        if (first >= 0 && first < end)
        {
            const qsizetype line = lineOf(first);
            statement.firstLine = int(line + 1);
            statement.firstColumn = int(first - lineStart.at(line));
        }
        if (atLine >= 0)
        {
            statement.lastLine = int(atLine + 1);
            statement.endColumn = int(nowColumn);
        }
        else if (content > 0)
        {
            const qsizetype line = lineOf(content - 1);
            statement.lastLine = int(line + 1);
            statement.endColumn = int(content - lineStart.at(line));
        }
        closedLine = atLine;
        // MySQL: a routine written without DELIMITER whose body was not seen
        // to end: how far the server reads it is not known
        statement.bodyUnknown = dialect == MySql && delimiter == ";" && isUnit() && !body.closedAll();
        statement.block = keepSemicolons && dialect == Oracle;
        statement.unit = startsUnit;
        statement.blankInside = startsUnit ? 0 : blankInside;
        blankInside = 0;
        if (!keepSemicolons)
            while (statement.sql.endsWith(';'))
                statement.sql.chop(1);
        statement.from = from;
        while (statement.from < end && script.at(statement.from).isSpace())
            ++statement.from;
        statement.to = statement.from + statement.sql.size();
        // what is left may be comments alone
        if (hasContent)
        {
            statements << statement;
            while (result.marks.size() < statements.size())
                result.marks << Mark { nowLine, nowColumn, delimiter };
        }
        // the statements after a SET of sql_mode are read as it leaves the
        // session; not where nothing of the text is run in its order
        if (dialect == MySql && !fixed)
        {
            const int after = textModesAfter(statement.sql, textModes);
            if ((after & ModesUnknown) && !(textModes & ModesUnknown))
            {
                result.unsure = true;
                textModes = whenUnsure >= 0 ? whenUnsure : after;
            }
            else
                textModes = after;
            reader.setModes(textModes);
            unitLookedFrom = unitLookedTo = -1;
        }
        from = end;
        first = -1;
        hasCode = hasContent = unit = false;
        head.clear();
        headTokens = 0;
        brackets = bodies = depth = 0;
        kinds.clear();
        above.clear();
        body = Body();
    };
    // A line that is a command of the client and no statement: nothing of
    // it is read as SQL, and what stood before it, comments, is dropped
    const auto pastCommand = [&](qsizetype lastLine)
    {
        from = read = lastLine + 1 < lineCount ? lineStart.at(lastLine + 1) : script.size();
        first = -1;
        hasContent = unit = false;
        head.clear();
        headTokens = 0;
        brackets = bodies = depth = 0;
        kinds.clear();
        above.clear();
        body = Body();
        gaps.clear();
        liveGap = unitFrom = 0;
        tailContent = tailCode = false;
        reader.seek(read);
    };
    // At the beginning of a statement, after comments if any: whether the
    // line is a command of the client. It is taken with the lines it goes on to.
    // A unit begins behind one of the blank lines of the statement being
    // read: what stands above that line is closed there, and the reading
    // goes on from it anew.
    const auto restartAtUnit = [&]()
    {
        if (gaps.isEmpty() || (dialect == Postgres ? routine.match(begins()).hasMatch() : isUnit()))
            return false;
        const qsizetype behind = unitGap();
        if (behind < 0)
            return false;
        gaps.resize(behind + 1);
        const qsizetype resume = gaps.last().resume;
        tailContent = false;
        atBlank = true;
        close(false, resume, -1);
        atBlank = false;
        read = resume;
        reader.seek(read);
        return true;
    };
    // Whether a unit (a block, a routine) begins at `at`: its first words
    // are read ahead, and the reading goes on behind `resume` after
    // The answer holds from where it was asked to the first code behind it:
    // only blanks and comments stand between, however many blank lines
    // and comments the reading meets there one by one
    bool unitThere = false;
    const auto unitAt = [&](qsizetype at, qsizetype resume)
    {
        if (at >= unitLookedFrom && at <= unitLookedTo)
            return unitThere;
        unitLookedFrom = at;
        unitLookedTo = at;
        unitThere = false;
        const QRegularExpression &starts = dialect == Postgres ? routine : dialect == MySql ? mysqlUnit : oracleUnit;
        QString words;
        reader.seek(at);
        for (int counted = 0; counted < 12;)
        {
            if (judging && judging->canceled && judging->canceled->load(std::memory_order_relaxed))
                break;
            const Token ahead = reader.next();
            ++lookaheadTokens;
            if (counted == 0)
                unitLookedTo = ahead.start;
            if (ahead.kind == toSqlTokens::End)
                break;
            // the first word tells whether a unit may begin here at all
            if (counted == 1)
            {
                static const QRegularExpression first("^(?:(?:BEGIN|DECLARE|WITH|CREATE)\\b|<)");
                if (!first.match(words.simplified().toUpper()).hasMatch())
                    break;
            }
            if (ahead.kind == toSqlTokens::Blank || ahead.kind == toSqlTokens::Comment)
                words += ' ';
            else
            {
                words += ahead.kind == toSqlTokens::Code || ahead.kind == toSqlTokens::Name
                         ? QStringView(script).mid(ahead.start, ahead.end - ahead.start).toString() : QStringLiteral("''");
                ++counted;
            }
        }
        reader.seek(resume);
        unitThere = starts.match(words.simplified().toUpper()).hasMatch();
        return unitThere;
    };
    const auto commandLine = [&](qsizetype at)
    {
        const QString line = lineText(at);
        // behind a blank line of a statement: that statement ends above it
        // (MySQL: an executable comment is code to the server)
        const bool behindGap = hasCode || (dialect == MySql && hasContent);
        const auto closeAbove = [&]()
        {
            if (behindGap)
            {
                tailContent = false;
                atBlank = true;
                close(false, lineStart.at(at), -1);
                atBlank = false;
            }
            // a command is no part of a statement: what stands above it ends there
            if (!statements.isEmpty())
                statements.last().blankEnd = false;
        };
        if (dialect == Postgres)
        {
            if (!line.trimmed().startsWith('\\'))
                return false;
            closeAbove();
            Statement statement;
            statement.firstLine = statement.lastLine = int(at + 1);
            statement.sql = line.trimmed();
            statement.sqlplus = true;
            statement.firstColumn = int(line.indexOf(statement.sql));
            statement.endColumn = int(line.size());
            statements << statement;
            pastCommand(at);
            return true;
        }
        if (dialect == MySql)
        {
            const QRegularExpressionMatch match = delimiterLine.match(line);
            if (!match.hasMatch())
                return false;
            // a statement above with no end written is ended by nothing the
            // user wrote; but where a blank line may end it and one does
            const bool unended = behindGap && !(blankNow && !gaps.isEmpty() && !tailCode);
            closeAbove();
            if (unended && !statements.isEmpty())
            {
                statements.last().unitBelow = int(at + 1);
                statements.last().delimiterBelow = true;
            }
            delimiter = match.captured(1);
            pastCommand(at);
            return true;
        }
        if (document.match(line).hasMatch())
        {
            closeAbove();
            Statement statement;
            statement.firstLine = int(at + 1);
            QStringList text { line.trimmed() };
            while (at + 1 < lineCount)
            {
                text << lineText(++at);
                if (text.last().trimmed() == "#")
                    break;
            }
            statement.lastLine = int(at + 1);
            statement.endColumn = int(lineEnd(at) - lineStart.at(at));
            statement.sql = text.join('\n');
            statement.sqlplus = true;
            statements << statement;
            pastCommand(at);
            return true;
        }
        if (!exec.match(line).hasMatch() && !command.match(line).hasMatch())
            return false;
        // Behind a blank line that may be no end: a command only when the
        // grammar does not read the line on from what stands above
        if (behindGap && !freeText.match(line).hasMatch())
        {
            QList<toStatementEnds::Piece> pieces;
            qsizetype start = first;
            for (const Gap &gap : std::as_const(gaps))
            {
                pieces << toStatementEnds::Piece { start, gap.content };
                start = gap.next;
            }
            toStatementEnds::Piece here { lineStart.at(at), lineEnd(at) };
            while (here.start < here.end && script.at(here.start).isSpace())
                ++here.start;
            while (here.end > here.start && (script.at(here.end - 1).isSpace() || script.at(here.end - 1) == ';'))
                --here.end;
            toStatementEnds::Limits limits;
            if (judging)
            {
                limits.milliseconds = judging->milliseconds;
                limits.canceled = judging->canceled;
            }
            // Only a whole statement above ends at the blank line: UPDATE t,
            // a blank line and SET a = 1 on the next is one statement. (The
            // grammar reads "UPDATE t SET a" as t with the alias SET, so that
            // the line alone does not show that it reads on.)
            if (!toStatementEnds::complete(script.mid(pieces.first().start, pieces.last().end - pieces.first().start), dialect, textModes, limits))
                return false;
            // from the beginning, and from each of the last pieces: the
            // statement the line goes on may begin behind one that has no end
            QList<qsizetype> froms { 0 };
            for (qsizetype k = std::max<qsizetype>(1, pieces.size() - 4); k < pieces.size(); ++k)
                froms << k;
            for (qsizetype k : std::as_const(froms))
            {
                QList<toStatementEnds::Piece> tried = pieces.mid(k);
                tried << here;
                bool late = false;
                if (toStatementEnds::readsOn(script, tried, dialect, textModes, limits, &late))
                    return false;
                // no answer in time: in doubt no end, as at any blank line
                if (late)
                {
                    if (judging)
                        judging->late << Judging::Late { int(at), pieces.last().end - pieces.at(k).start, here.end - here.start };
                    return false;
                }
            }
        }
        closeAbove();
        Statement statement;
        statement.firstLine = int(at + 1);
        // the lines of the command: " -" at the end goes on to the next
        QString whole = line;
        if (!remark.match(line).hasMatch())
            while (continued.match(whole).hasMatch() && at + 1 < lineCount)
            {
                QString kept = whole.left(continued.match(whole).capturedStart());
                while (!kept.isEmpty() && kept.back().isSpace())
                    kept.chop(1);
                whole = kept + ' ' + lineText(++at).trimmed();
            }
        statement.lastLine = int(at + 1);
        while (statement.firstColumn < line.size() && line[statement.firstColumn].isSpace())
            ++statement.firstColumn;
        statement.endColumn = int(lineEnd(at) - lineStart.at(at));
        const QRegularExpressionMatch called = exec.match(whole);
        if (called.hasMatch())
        {
            QString call = withoutLineComment(called.captured(1)).trimmed();
            while (call.endsWith(';'))
            {
                call.chop(1);
                call = call.trimmed();
            }
            statement.sql = "BEGIN " + call + "; END;";
            statement.block = true;
            statement.rewritten = true;
        }
        else
        {
            statement.sql = whole.trimmed();
            statement.sqlplus = true;
            const QRegularExpressionMatch switched = blankLines.match(whole);
            if (switched.hasMatch())
                blankNow = blankEnds && switched.captured(1).compare(QLatin1String("OFF"), Qt::CaseInsensitive) == 0;
        }
        statements << statement;
        pastCommand(at);
        return true;
    };

    for (;;)
    {
        // given up: what was cut so far is of no use to anyone
        if (judging && judging->canceled && judging->canceled->load(std::memory_order_relaxed))
        {
            result.canceled = true;
            return;
        }
        Token token = reader.next();
        while (token.kind == toSqlTokens::Blank)
            token = reader.next();
        // The lines that begin in the blanks before the token: blank
        // ones, and the one the token is the first thing of
        bool taken = false;
        qsizetype line = lineOf(read);
        if (lineStart.at(line) < read)
            ++line;
        for (; line < lineCount && lineStart.at(line) <= token.start; ++line)
        {
            nowLine = line;
            nowColumn = lineEnd(line) - lineStart.at(line);
            if (lineEnd(line) <= token.start)
            {
                // A unit behind a blank line ends what stands above it, whether
                // blank lines end statements or not: the semicolons below are
                // its own (SQL*Plus, too, begins a new buffer there)
                // (Where blank lines may end statements, the text above is
                // sent as it is, unmarked: the grammar need not know the
                // unit, as it does not know MariaDB's BEGIN NOT ATOMIC.)
                if (first >= 0 && hasContent && delimiter == ";" && token.kind != toSqlTokens::End
                        && bodies == 0 && depth == 0 && !isUnit() && !(dialect == Postgres && routine.match(begins()).hasMatch())
                        && unitAt(token.start, token.end))
                {
                    atBlank = true;
                    close(false, lineStart.at(line), -1);
                    atBlank = false;
                    if (!blankNow)
                        statements.last().unitBelow = int(lineOf(token.start) + 1);
                    // the unit is no part of it: never joined with it again
                    statements.last().blankEnd = false;
                }
                if (!blankEnds && !blankInside && first >= 0 && hasContent && delimiter == ";" && token.kind != toSqlTokens::End
                        && depth == 0 && bodies == 0 && !isUnit())
                    blankInside = int(line + 1);
                // a blank line between statements
                if (blankNow && first >= 0 && delimiter == ";" && token.kind != toSqlTokens::End)
                {
                    if (restartAtUnit())
                    {
                        taken = true;
                        break;
                    }
                    const qsizetype pieceFrom = gaps.isEmpty() ? from : gaps.last().resume;
                    // a unit's end is its own
                    if (isUnit())
                    {
                        if (dialect == MySql && body.over())
                            close(true, lineStart.at(line), -1);
                    }
                    // comments alone; or what follows is read as this leaves the session
                    else if (!hasContent
                             || (dialect == MySql && !fixed
                                 && textModesAfter(script.mid(pieceFrom, lineStart.at(line) - pieceFrom).trimmed(), textModes) != textModes))
                    {
                        atBlank = true;
                        close(false, lineStart.at(line), -1);
                        atBlank = false;
                    }
                    // Inside brackets or a body no blank line is an end,
                    // whether what is open is closed further down or not:
                    // the text above such a line is no complete statement.
                    else if (brackets > 0 || bodies > 0)
                        ;
                    // a possible end: the grammar is asked at the written end
                    else if (gaps.isEmpty() || gaps.last().next >= 0)
                    {
                        // comments alone since the last one: they belong to nothing
                        if (!gaps.isEmpty() && !tailContent)
                        {
                            gaps.last().resume = lineStart.at(line);
                            gaps.last().next = -1;
                            gaps.last().head.clear();
                            gaps.last().tokens = 0;
                            gaps.last().checked = -1;
                            liveGap = std::min(liveGap, gaps.size() - 1);
                            unitFrom = std::min(unitFrom, gaps.size() - 1);
                        }
                        else
                        {
                            Gap gap;
                            gap.end = gap.resume = lineStart.at(line);
                            gap.content = content;
                            gaps << gap;
                        }
                        tailContent = tailCode = false;
                    }
                }
                continue;
            }
            // MySQL: DELIMITER is the client's whatever stands above it, but in a routine
            if ((!hasCode || (!gaps.isEmpty() && !tailCode) || (dialect == MySql && !isUnit() && delimiterLine.match(lineText(line)).hasMatch()))
                    && commandLine(line))
                taken = true;
            break;
        }
        if (taken)
            continue;
        if (token.kind == toSqlTokens::End)
        {
            if (restartAtUnit())
                continue;
            break;
        }
        const qsizetype tokenLine = lineOf(token.start);
        nowLine = tokenLine;
        nowColumn = lineEnd(tokenLine) - lineStart.at(tokenLine);
        const QStringView text = QStringView(script).mid(token.start, token.end - token.start);
        // where what is a unit matters: one that began behind a blank line is read from there
        if (token.kind == toSqlTokens::Code && !gaps.isEmpty()
                && (text == QLatin1String(";") || text == QLatin1String("/") || text.compare(QLatin1String("BEGIN"), Qt::CaseInsensitive) == 0)
                && restartAtUnit())
            continue;
        read = token.end;
        // a line that holds "/" alone
        if (token.kind == toSqlTokens::Code && text == QLatin1String("/") && dialect != Postgres && lineText(tokenLine).trimmed() == "/")
        {
            close(isUnit(), lineStart.at(tokenLine), -1);
            from = read;
            continue;
        }
        const bool comment = token.kind == toSqlTokens::Comment || token.kind == toSqlTokens::OpenComment;
        // A comment behind a statement on the line it ended on is that
        // line's, not the beginning of the next statement
        if (first < 0 && closedLine == tokenLine && comment)
        {
            from = read;
            continue;
        }
        if (first < 0)
            first = token.start;
        if (!gaps.isEmpty() && gaps.last().next < 0)
            gaps.last().next = token.start;
        // MySQL's DELIMITER: it ends the statement and is not a part of
        // it. It is looked for in the text, not among the tokens: "end$$"
        if (delimiter != ";")
        {
            const qsizetype stop = token.kind == toSqlTokens::Code ? token.end : token.start + 1;
            qsizetype found = -1;
            for (qsizetype at = token.start; at < stop && found < 0; ++at)
                if (QStringView(script).mid(at, delimiter.size()) == delimiter)
                    found = at;
            if (found >= 0)
            {
                if (found > token.start)
                {
                    hasContent = tailContent = true;
                    content = found;
                }
                const qsizetype behind = found + delimiter.size();
                nowLine = lineOf(found);
                nowColumn = behind - lineStart.at(nowLine);
                close(false, found, nowLine);
                from = read = behind;
                reader.seek(read);
                continue;
            }
        }
        // behind its last character that is no blank: Oracle's line comment holds its line end
        content = token.end;
        while (content > token.start && script.at(content - 1).isSpace())
            --content;
        if (token.start > headBehind || comment)
            spaceHeads();
        headBehind = token.end;
        switch (token.kind)
        {
            case toSqlTokens::Executable:
            case toSqlTokens::OpenExecutable:
            {
                // the server may run it: what it holds counts as the statement's
                const QString holds = bare(script.mid(token.start, token.end - token.start), dialect);
                if (!holds.isEmpty())
                    hasContent = tailContent = true;
                for (const QString &each : holds.split(' ', Qt::SkipEmptyParts))
                    toBody(each, true);
                toHead(holds);
                break;
            }
            case toSqlTokens::Text:
            case toSqlTokens::Name:
            case toSqlTokens::OpenText:
                hasCode = hasContent = tailContent = tailCode = true;
                toBody(token.kind == toSqlTokens::Name ? QStringLiteral("Q") : QStringLiteral("''"), token.kind == toSqlTokens::Name);
                toHead(u"''");
                break;
            case toSqlTokens::Code:
                hasCode = tailCode = true;
                if (text == QLatin1String("("))
                    ++depth;
                else if (text == QLatin1String(")"))
                    depth = std::max(0, depth - 1);
                if (dialect == MySql)
                    toBody(text.toString().toUpper(), true);
                if (dialect == Postgres)
                {
                    if (text == QLatin1String("("))
                        ++brackets;
                    else if (text == QLatin1String(")"))
                        brackets = std::max(0, brackets - 1);
                    // behind "." or AS it is a name, whatever it is spelled
                    else if ((above == QLatin1String(".") || above == QLatin1String("AS"))
                             && (text.compare(QLatin1String("BEGIN"), Qt::CaseInsensitive) == 0 || text.compare(QLatin1String("CASE"), Qt::CaseInsensitive) == 0
                                 || text.compare(QLatin1String("END"), Qt::CaseInsensitive) == 0))
                        beginOpens = false;
                    // BEGIN ATOMIC opens a routine's body. BEGIN alone is a
                    // name there (a parameter, a function, a column).
                    else if (text.compare(QLatin1String("BEGIN"), Qt::CaseInsensitive) == 0)
                        beginOpens = brackets == 0 && (bodies > 0 || routine.match(begins()).hasMatch());
                    else if (beginOpens && above == QLatin1String("BEGIN") && text.compare(QLatin1String("ATOMIC"), Qt::CaseInsensitive) == 0)
                    {
                        // no blank line above the body was the routine's end
                        if (bodies == 0)
                        {
                            gaps.clear();
                            liveGap = unitFrom = 0;
                        }
                        ++bodies;
                        kinds.append('B');
                    }
                    else if (bodies > 0 && text.compare(QLatin1String("CASE"), Qt::CaseInsensitive) == 0)
                    {
                        ++bodies;
                        kinds.append('C');
                    }
                    // END closes a CASE; the body only where a statement
                    // could begin: anywhere else it is a column's label
                    else if (bodies > 0 && text.compare(QLatin1String("END"), Qt::CaseInsensitive) == 0
                             && (kinds.endsWith('C') || above == QLatin1String(";") || above == QLatin1String("ATOMIC")))
                    {
                        --bodies;
                        kinds.chop(1);
                    }
                    else if (text == QLatin1String(";") && (brackets > 0 || bodies > 0))
                    {
                        hasContent = tailContent = true;
                        break;
                    }
                }
                // MySQL: a routine written without DELIMITER ends at the
                // semicolon behind the END that closes its body, as the
                // server reads it: taken on, what stands below would be sent
                // with it in one text, and the driver runs each statement in it
                if (text == QLatin1String(";")
                        && (delimiter == ";" ? !isUnit() || (dialect == MySql && body.over()) : !staysWhole()))
                {
                    nowColumn = token.end - lineStart.at(tokenLine);
                    close(false, token.end, tokenLine);
                    continue;
                }
                hasContent = tailContent = true;
                toHead(text);
                break;
            default:
                break;
        }
        if (!comment)
            above = token.kind == toSqlTokens::Code ? text.toString().toUpper() : QStringLiteral("''");
    }
    nowLine = lineCount - 1;
    nowColumn = lineEnd(nowLine) - lineStart.at(nowLine);
    const bool open = fixed && judging && dialect == Oracle && hasContent && isUnit();
    close(isUnit(), script.size(), -1);
    if (open && !statements.isEmpty())
    {
        toStatementEnds::Limits limits;
        limits.milliseconds = judging->milliseconds;
        limits.canceled = judging->canceled;
        statements.last().noSlash = !toStatementEnds::complete(statements.last().sql, dialect, textModes, limits);
    }
    // every statement has its mark, the commands that are no statements of the database too
    while (result.marks.size() < statements.size())
        result.marks << Mark { nowLine, nowColumn, delimiter };
    if (blankEnds)
        join(script, dialect, textModes, result, judging);
    if (judging && judging->canceled && judging->canceled->load(std::memory_order_relaxed))
        result.canceled = true;
}
}
