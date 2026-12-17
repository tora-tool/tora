// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "toscriptsplitreference.h"

#include <QtCore/QRegularExpression>

namespace
{
// A character that can stand in a name: $1 is a parameter, a$b a name
bool nameCharacter(const QString &text, qsizetype at)
{
    return at >= 0 && at < text.size() && (text[at].isLetterOrNumber() || text[at] == '_' || text[at] == '$');
}

// The tag of a string in dollar quotes that starts here, $$ or $name$; empty if none
QString dollarTag(const QString &text, qsizetype at)
{
    static const QRegularExpression tag("\\$(?:[A-Za-z_\\x{80}-\\x{10FFFF}][A-Za-z0-9_\\x{80}-\\x{10FFFF}]*)?\\$");
    if (nameCharacter(text, at - 1))
        return QString();
    const QRegularExpressionMatch found = tag.match(text, at, QRegularExpression::NormalMatch, QRegularExpression::AnchorAtOffsetMatchOption);
    return found.hasMatch() ? found.captured() : QString();
}

// Whether "--" here starts a comment. MySQL wants a blank or the line's end
// after the two hyphens: "5--2" is five minus minus two.
bool dashComment(const QString &text, qsizetype at, toScriptSplitReference::Dialect dialect)
{
    if (at + 1 >= text.size() || text[at] != '-' || text[at + 1] != '-')
        return false;
    if (dialect != toScriptSplitReference::MySql || at + 2 >= text.size())
        return true;
    const QChar after = text[at + 2];
    return after.isSpace() || after.unicode() < 0x20;
}

// Whether q'...' begins at `i`: q, or nq for national text, that is no end
// of a name.
bool alternativeQuote(const QString &text, qsizetype i)
{
    if (i + 2 >= text.size() || (text[i] != 'q' && text[i] != 'Q') || text[i + 1] != '\'')
        return false;
    qsizetype before = i - 1;
    if (before >= 0 && (text[before] == 'n' || text[before] == 'N'))
        --before;
    return before < 0 || !(text[before].isLetterOrNumber() || text[before] == '_' || text[before] == '$' || text[before] == '#');
}

// An argument of EXEC without the comment that ends its line: a block is made
// of it on one line, and "END" must not come to stand in the comment.
QString withoutLineComment(const QString &call)
{
    QChar quote;
    for (qsizetype i = 0; i < call.size(); ++i)
    {
        const QChar c = call[i];
        if (!quote.isNull())
        {
            if (c == quote)
                quote = QChar();
        }
        else if (alternativeQuote(call, i))
        {
            // q'[...]': to its own end, whatever quotes it holds
            const QChar open = call[i + 2];
            const QChar close = open == '[' ? QChar(']') : open == '(' ? QChar(')') : open == '{' ? QChar('}') : open == '<' ? QChar('>') : open;
            const qsizetype end = call.indexOf(QString(close) + '\'', i + 3);
            if (end < 0)
                break;
            i = end + 1;
        }
        else if (c == '\'' || c == '"')
            quote = c;
        else if (c == '-' && i + 1 < call.size() && call[i + 1] == '-')
            return call.left(i);
        else if (c == '/' && i + 1 < call.size() && call[i + 1] == '*')
        {
            const qsizetype end = call.indexOf("*/", i + 2);
            if (end < 0)
                break;
            i = end + 1;
        }
    }
    return call;
}
}

namespace
{
    // A MySQL statement without its comments, texts and names as they are
    QString withoutComments(const QString &sql, int textModes)
    {
        QString code;
        QChar quote;
        bool escapes = false;
        for (qsizetype i = 0; i < sql.size(); ++i)
        {
            const QChar c = sql[i];
            const QChar next = i + 1 < sql.size() ? sql[i + 1] : QChar();
            if (!quote.isNull())
            {
                code += c;
                if (escapes && c == '\\' && i + 1 < sql.size())
                    code += sql[++i];
                else if (c == quote)
                    quote = QChar();
                continue;
            }
            if (c == '\'' || c == '"' || c == '`')
            {
                quote = c;
                const bool name = c == '`' || (c == '"' && (textModes & toScriptSplitReference::AnsiQuotes));
                escapes = !name && !(textModes & toScriptSplitReference::NoBackslashEscapes);
                code += c;
            }
            else if (c == '#' || (c == '-' && next == '-' && (i + 2 >= sql.size() || sql[i + 2].isSpace())))
            {
                while (i < sql.size() && sql[i] != '\n')
                    ++i;
                code += ' ';
            }
            else if (c == '/' && next == '*' && sql.mid(i + 2, 1) != "!" && sql.mid(i + 2, 2) != "M!")
            {
                const qsizetype end = sql.indexOf("*/", i + 2);
                i = end < 0 ? sql.size() : end + 1;
                code += ' ';
            }
            else
                code += c;
        }
        return code;
    }
}

int toScriptSplitReference::textModesAfter(const QString &sql, int before)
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

QString toScriptSplitReference::bare(const QString &sql, Dialect dialect, bool executableComments, int textModes)
{
    QString bare;
    // Treat MySQL and MariaDB executable comments as potential SQL regardless of
    // the server version.
    bool executable = false;
    for (qsizetype i = 0; i < sql.size(); ++i)
    {
        const QChar c = sql[i];
        if (dialect == MySql && executableComments && c == '/' && (sql.mid(i, 3) == "/*!" || sql.mid(i, 4) == "/*M!"))
        {
            i += sql.mid(i, 3) == "/*!" ? 3 : 4;
            while (i < sql.size() && sql[i].isDigit())
                ++i;
            --i;
            executable = true;
            bare += ' ';
        }
        else if (executable && c == '*' && sql.mid(i, 2) == "*/")
        {
            ++i;
            executable = false;
            bare += ' ';
        }
        else if (dashComment(sql, i, dialect) || (c == '#' && dialect == MySql))
        {
            while (i < sql.size() && sql[i] != '\n')
                ++i;
            bare += ' ';
        }
        else if (c == '/' && sql.mid(i, 2) == "/*" && dialect == Postgres)
        {
            // PostgreSQL's block comments nest
            int depth = 1;
            i += 2;
            while (i < sql.size() && depth > 0)
            {
                if (sql.mid(i, 2) == "*/")
                {
                    --depth;
                    i += 2;
                }
                else if (sql.mid(i, 2) == "/*")
                {
                    ++depth;
                    i += 2;
                }
                else
                    ++i;
            }
            --i;
            bare += ' ';
        }
        else if (c == '/' && sql.mid(i, 2) == "/*")
        {
            const qsizetype end = sql.indexOf("*/", i + 2);
            i = end < 0 ? sql.size() : end + 1;
            bare += ' ';
        }
        else if (c == '$' && dialect == Postgres && !dollarTag(sql, i).isEmpty())
        {
            const QString tag = dollarTag(sql, i);
            const qsizetype end = sql.indexOf(tag, i + tag.size());
            i = end < 0 ? sql.size() : end + tag.size() - 1;
            bare += "''";
        }
        else if (c == '\'' || c == '"' || (c == '`' && dialect == MySql))
        {
            // MySQL, and PostgreSQL's E'...': a backslash escapes
            const bool name = c == '`' || (c == '"' && dialect == MySql && (textModes & AnsiQuotes));
            const bool escapes = !name && ((dialect == MySql && !(textModes & NoBackslashEscapes)) || (dialect == Postgres && i > 0 && (sql[i - 1] == 'E' || sql[i - 1] == 'e')
                                                                    && !nameCharacter(sql, i - 2)));
            qsizetype end = i + 1;
            while (end < sql.size() && sql[end] != c)
                end += escapes && sql[end] == '\\' ? 2 : 1;
            i = end < sql.size() ? end : sql.size();
            bare += "''";
        }
        else
            bare += c;
    }
    return bare.simplified().toUpper();
}

namespace
{
    // Where a statement ended, and what ended statements there
    struct Mark
    {
        qsizetype line = 0, column = 0;
        QString delimiter;
    };
    struct Cut
    {
        QList<toScriptSplitReference::Statement> statements;
        QList<Mark> marks;      // one for each statement
        bool unsure = false;    // a statement left the modes unknown
    };
    void cut(const QString &script, toScriptSplitReference::Dialect dialect, int textModes, int whenUnsure, Cut &result, bool fixed = false, bool blankEnds = false);

    bool same(const toScriptSplitReference::Statement &a, const toScriptSplitReference::Statement &b)
    {
        return a.sql == b.sql && a.firstLine == b.firstLine && a.lastLine == b.lastLine && a.block == b.block && a.sqlplus == b.sqlplus;
    }
}

namespace
{
    QList<toScriptSplitReference::Statement> splitBy(const QString &script, toScriptSplitReference::Dialect dialect, int textModes, bool fixed, bool blankEnds = false);
}

QList<toScriptSplitReference::Statement> toScriptSplitReference::split(const QString &script, Dialect dialect, int textModes)
{
    return splitBy(script, dialect, textModes, false);
}

namespace
{
using namespace toScriptSplitReference;
QList<Statement> splitBy(const QString &script, Dialect dialect, int textModes, bool fixed, bool blankEnds)
{
    // the mode is not known as the script starts: every reading from its first statement
    const bool fromStart = dialect == MySql && (textModes & ModesUnknown);
    Cut first;
    if (!fromStart)
    {
        cut(script, dialect, textModes, -1, first, fixed, blankEnds);
        if (!first.unsure)
            return first.statements;
    }
    // A statement leaves sql_mode at something that cannot be read ahead:
    // the rest is cut in each of the four ways the session may read it then.
    // Where they agree the cut is right whichever it is; where they stop
    // agreeing, the rest is handed on whole, to be cut when the mode is known.
    Cut each[4];
    for (int modes = 0; modes < 4; ++modes)
        cut(script, dialect, fromStart ? modes : textModes, modes, each[modes], fixed, blankEnds);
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

QList<toScriptSplitReference::Statement> toScriptSplitReference::splitRest(const Statement &rest, Dialect dialect, int textModes)
{
    // DELIMITER as it stood, on a line of its own before the first
    const bool own = dialect == MySql && !rest.delimiter.isEmpty() && rest.delimiter != ";";
    const int shift = rest.firstLine - 1 - (own ? 1 : 0);
    QList<Statement> statements = split((own ? "DELIMITER " + rest.delimiter + "\n" : QString()) + rest.sql, dialect, textModes);
    for (Statement &each : statements)
    {
        each.firstLine += shift;
        each.lastLine += shift;
    }
    return statements;
}

QList<toScriptSplitReference::Statement> toScriptSplitReference::splitUnrun(const QString &script, Dialect dialect, int textModes, bool blankEnds)
{
    return splitBy(script, dialect, textModes, true, blankEnds);
}

namespace
{
using namespace toScriptSplitReference;
void cut(const QString &script, Dialect dialect, int textModes, int whenUnsure, Cut &result, bool fixed, bool blankEnds)
{
    QList<Statement> &statements = result.statements;
    // where the reading is: the line, from 0, and the column behind the character read
    qsizetype nowLine = 0, nowColumn = 0;
    // A statement that begins like this is PL/SQL: its semicolons are its own
    static const QRegularExpression oracleUnit(
        "^(?:BEGIN\\b|DECLARE\\b|<<|WITH (?:FUNCTION|PROCEDURE)\\b|"
        "CREATE (?:OR REPLACE )?(?:(?:NON)?EDITIONABLE )?(?:(?:NO )?FORCE )?(?:(?:NON)?EDITIONABLE )?"
        "(?:PACKAGE|PROCEDURE|FUNCTION|TRIGGER|TYPE|LIBRARY)\\b)");
    // MySQL: a stored routine, trigger or event, which may have a body of
    // statements. BEGIN alone starts a transaction there.
    static const QRegularExpression mysqlUnit(
        "^CREATE (?:OR REPLACE )?(?:DEFINER ?= ?\\S+ )?(?:SQL SECURITY \\w+ )?(?:AGGREGATE )?(?:PROCEDURE|FUNCTION|TRIGGER|EVENT)\\b");
    // PostgreSQL: every statement ends at its semicolon
    const auto isUnit = [dialect](const QString &sql)
    {
        if (dialect == Postgres)
            return false;
        return (dialect == MySql ? mysqlUnit : oracleUnit).match(bare(sql, dialect)).hasMatch();
    };
    // Honor custom delimiters for compound bodies. Split ordinary statements at
    // semicolons so each result is read separately.
    static const QRegularExpression mysqlWhole("^(?:CREATE|BEGIN|ALTER (?:DEFINER ?= ?\\S+ )?EVENT)\\b");
    const auto staysWhole = [dialect](const QString &sql)
    {
        return mysqlWhole.match(bare(sql, dialect)).hasMatch();
    };
    // A block read to the END that closes it (or, a type or a library, to a
    // semicolon): a blank line after it is one between statements. While
    // anything of it is open, or a body it has announced has not begun, the
    // block goes on, so that nothing inside it is ever a statement of its
    // own. Each BEGIN and CASE opens what an END closes; a package or a
    // type body is open from its first word, and the BEGIN of the part of a
    // package body that runs opens nothing of its own; DECLARE, and a
    // FUNCTION or PROCEDURE with IS or AS, announce a body. What cannot be
    // followed this way (a compound trigger, a call specification) goes on
    // to its "/".
    static const QRegularExpression ended("\\bEND(?: (?!IF\\b|LOOP\\b|CASE\\b|WHILE\\b|REPEAT\\b)[\\w$#\"`]+)? ?;? ?$");
    static const QRegularExpression bodiless("^CREATE [^(]*?\\b(?:TYPE|LIBRARY)\\b(?! BODY\\b)");
    static const QRegularExpression holder("^CREATE [^(]*?\\b(?:PACKAGE|TYPE BODY)\\b");
    static const QRegularExpression withUnit("^WITH (?:FUNCTION|PROCEDURE)\\b");
    static const QRegularExpression quotedName("\"[^\"]*\"|`[^`]*`");
    static const QRegularExpression token("[A-Z_][\\w$#]*|[;()]");
    const auto unitOver = [&](const QString &sql)
    {
        QString text = bare(sql, dialect).trimmed();
        text.replace(quotedName, "Q");
        if (text.contains("COMPOUND TRIGGER"))
            return false;
        QStringList words;
        for (QRegularExpressionMatchIterator each = token.globalMatch(text); each.hasNext();)
            words << each.next().captured(0);
        // for each thing open, the bodies announced in it that have not begun
        QList<int> awaited { 0 };
        const bool holds = dialect == Oracle && holder.match(text).hasMatch();
        if (holds)
            awaited << 0;
        int closed = 0, opened = 0;
        for (qsizetype i = 0; i < words.size(); ++i)
        {
            const QString &word = words.at(i);
            const QString after = words.value(i + 1);
            if (word == "END")
            {
                if (after == "IF" || after == "LOOP" || after == "WHILE" || after == "REPEAT")
                    continue;
                if (after == "CASE")
                    ++i;
                if (awaited.size() < 2 || awaited.last() != 0)
                    return false;
                awaited.removeLast();
                ++closed;
            }
            else if (word == "CASE")
            {
                awaited << 0;
                ++opened;
            }
            else if (word == "BEGIN")
            {
                ++opened;
                if (awaited.last() > 0)
                    --awaited.last();
                else if (holds && awaited.size() == 2)
                    continue; // the part of a package body that runs: closed by the package's END
                awaited << 0;
            }
            else if (dialect == Oracle && word == "DECLARE")
                ++awaited.last();
            else if (dialect == Oracle && (word == "FUNCTION" || word == "PROCEDURE"))
            {
                // with a body when IS or AS follows its heading
                int inside = 0;
                for (qsizetype j = i + 1; j < words.size(); ++j)
                {
                    const QString &next = words.at(j);
                    if (next == "(")
                        ++inside;
                    else if (next == ")")
                        --inside;
                    else if (inside == 0 && next == ";")
                        break;
                    else if (inside == 0 && (next == "IS" || next == "AS"))
                    {
                        ++awaited.last();
                        break;
                    }
                }
            }
        }
        if (awaited.size() != 1 || awaited.first() != 0)
            return false;
        // a query behind its functions ends at its own semicolon, not at a function's END
        if (dialect == Oracle && withUnit.match(text).hasMatch())
            return text.endsWith(';') && !ended.match(text).hasMatch();
        if (closed > 0)
            return ended.match(text).hasMatch();
        return opened == 0 && text.endsWith(';') && (dialect == MySql || bodiless.match(text).hasMatch());
    };
    // MySQL: what ends a statement, as DELIMITER sets it
    static const QRegularExpression delimiterLine("^\\s*DELIMITER\\s+(\\S+)\\s*$", QRegularExpression::CaseInsensitiveOption);
    QString delimiter = ";";
    QString current;
    // the lines, from 1, of the first character of the statement that is no blank, and of the line being read
    int firstLine = 0, lineNumber = 0;
    qsizetype firstColumn = 0;
    // the statement being read holds code, not only comments: a command of
    // SQL*Plus counts as one only before that
    bool hasCode = false;
    // the last character of the statement being read that is no blank: its line, and the column behind it
    int contentLine = 0;
    qsizetype contentEnd = 0;
    // the line on which a statement last ended at its semicolon or delimiter
    int closedLine = 0;
    // reading a comment that began behind a statement on its line: it is that
    // statement's, to its end, and no part of the next
    bool detached = false;
    // lastLine 0: the statement ends with what it holds, not where the reading is
    const auto close = [&](bool keepSemicolons, int lastLine)
    {
        Statement statement;
        statement.sql = current.trimmed();
        statement.firstLine = firstLine;
        statement.lastLine = lastLine ? lastLine : contentLine;
        statement.firstColumn = int(firstColumn);
        statement.endColumn = int(lastLine ? nowColumn : contentEnd);
        closedLine = lastLine;
        statement.block = keepSemicolons && dialect == Oracle;
        current.clear();
        firstLine = 0;
        hasCode = false;
        if (!keepSemicolons)
            while (statement.sql.endsWith(';'))
                statement.sql.chop(1);
        // what is left may be comments alone
        if (!bare(statement.sql, dialect, true, textModes).isEmpty())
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
        }
    };
    // Commands of SQL*Plus end with their line, or go on to the next one
    // when it ends in a hyphen (not one of a row of them, as in "prompt -----"). SET is one unless it is the SQL statement of
    // that name. REM is a comment to the end of its line: it goes on nowhere.
    static const QRegularExpression command(
        "^\\s*(?:@|(?:REM|REMARK|PROMPT|COLUMN|COL|SPOOL|STORE|DEFINE|UNDEFINE|WHENEVER|SHOW|ACCEPT|VARIABLE|VAR|PRINT|EXIT|QUIT|"
        "TTITLE|BTITLE|REPHEADER|REPFOOTER|COMPUTE|BREAK|CLEAR|PAUSE|HOST|START|CONNECT|DISCONNECT|ASSIGN)\\b|SET\\s+(?!TRANSACTION\\b|ROLE\\b|CONSTRAINTS?\\b))",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression remark("^\\s*REM(?:ARK)?\\b", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression exec("^\\s*EXEC(?:UTE)?\\s+(?!IMMEDIATE\\b)(.+?);?\\s*$",
                                         QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    // DOC[UMENT] opens text for the reader, to a line that holds "#" alone
    static const QRegularExpression document("^\\s*DOC(?:UMENT)?\\s*$", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression continued("(?<!-)-\\s*$");
    enum { Code, LineComment, BlockComment, Text, Name, QuotedText, DollarText } state = Code;
    QChar quoteEnd;
    bool escapes = false;  // in Text: a backslash escapes the character after it
    int commentDepth = 0;  // PostgreSQL's block comments nest
    QString tag;           // in DollarText: what ends it
    const QStringList lines = script.split('\n');
    for (qsizetype at = 0; at < lines.size(); ++at)
    {
        const QString &line = lines[at];
        ++lineNumber;
        nowLine = at;
        nowColumn = line.size();
        if (state == LineComment)
            state = Code;
        // at the beginning of a statement, after comments if any: a command
        // of psql, or MySQL's DELIMITER
        if (state == Code && !hasCode && dialect == Postgres && line.trimmed().startsWith('\\'))
        {
            Statement statement;
            statement.firstLine = statement.lastLine = lineNumber;
            statement.sql = line.trimmed();
            statement.sqlplus = true;
            statement.firstColumn = int(line.indexOf(statement.sql));
            statement.endColumn = int(line.size());
            statements << statement;
            current.clear();
            firstLine = 0;
            continue;
        }
        if (state == Code && !hasCode && dialect == MySql && delimiterLine.match(line).hasMatch())
        {
            delimiter = delimiterLine.match(line).captured(1);
            current.clear();
            firstLine = 0;
            continue;
        }
        // at the beginning of a statement, after comments if any: a command of SQL*Plus
        if (state == Code && !hasCode && dialect == Oracle)
        {
            if (document.match(line).hasMatch())
            {
                Statement statement;
                statement.firstLine = lineNumber;
                QStringList text { line.trimmed() };
                while (at + 1 < lines.size())
                {
                    text << lines[++at];
                    ++lineNumber;
                    if (lines[at].trimmed() == "#")
                        break;
                }
                statement.lastLine = lineNumber;
                statement.endColumn = int(lines[at].size());
                statement.sql = text.join('\n');
                statement.sqlplus = true;
                statements << statement;
                current.clear();
                firstLine = 0;
                continue;
            }
            if (exec.match(line).hasMatch() || command.match(line).hasMatch())
            {
                Statement statement;
                statement.firstLine = lineNumber;
                // the lines of the command: " -" at the end goes on to the next
                QString whole = line;
                if (!remark.match(line).hasMatch())
                    while (continued.match(whole).hasMatch() && at + 1 < lines.size())
                    {
                        QString kept = whole.left(continued.match(whole).capturedStart());
                        while (!kept.isEmpty() && kept.back().isSpace())
                            kept.chop(1);
                        whole = kept + ' ' + lines[++at].trimmed();
                        ++lineNumber;
                    }
                statement.lastLine = lineNumber;
                while (statement.firstColumn < line.size() && line[statement.firstColumn].isSpace())
                    ++statement.firstColumn;
                statement.endColumn = int(lines[at].size());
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
                }
                statements << statement;
                current.clear();
                firstLine = 0;
                continue;
            }
        }
        if (state == Code && line.trimmed() == "/" && dialect != Postgres)
        {
            close(isUnit(current), 0);
            continue;
        }
        // a blank line between statements
        if (blankEnds && state == Code && firstLine != 0 && delimiter == ";" && line.trimmed().isEmpty())
        {
            const bool unit = isUnit(current);
            if (!unit || unitOver(current))
            {
                close(unit, 0);
                continue;
            }
        }
        for (qsizetype i = 0; i < line.size(); ++i)
        {
            const QChar c = line[i];
            const QChar next = i + 1 < line.size() ? line[i + 1] : QChar();
            if (detached)
            {
                if (c == '*' && next == '/')
                {
                    ++i;
                    if (--commentDepth == 0)
                    {
                        detached = false;
                        state = Code;
                    }
                }
                else if (c == '/' && next == '*' && dialect == Postgres)
                {
                    ++i;
                    ++commentDepth;
                }
                continue;
            }
            // A comment behind a statement on the line it ended on is that
            // line's, not the beginning of the next statement
            if (state == Code && firstLine == 0 && closedLine == lineNumber && !c.isSpace())
            {
                if (dashComment(line, i, dialect) || (c == '#' && dialect == MySql))
                    break;
                // not one MySQL runs: /*!50000 ... */
                const bool runs = dialect == MySql && (line.mid(i, 3) == "/*!" || line.mid(i, 4) == "/*M!");
                if (c == '/' && next == '*' && !runs)
                {
                    detached = true;
                    state = BlockComment;
                    commentDepth = 1;
                    ++i;
                    continue;
                }
            }
            // where the statement ends, for the character read last time round
            if (firstLine != 0 && i > 0 && !line[i - 1].isSpace())
            {
                contentLine = lineNumber;
                contentEnd = i;
            }
            if (firstLine == 0 && !c.isSpace())
            {
                firstLine = lineNumber;
                firstColumn = i;
            }
            current += c;
            switch (state)
            {
                case Code:
                {
                    const bool lineComment = dashComment(line, i, dialect) || (c == '#' && dialect == MySql);
                    if (!c.isSpace() && !lineComment && !(c == '/' && next == '*'))
                        hasCode = true;
                    if (delimiter != ";" && line.mid(i, delimiter.size()) == delimiter)
                    {
                        // MySQL's DELIMITER: it ends the statement and is not a part of it
                        current.chop(1);
                        i += delimiter.size() - 1;
                        nowColumn = i + 1;
                        close(false, lineNumber);
                        nowColumn = line.size();
                    }
                    else if (lineComment)
                        state = LineComment;
                    else if (c == '/' && next == '*')
                    {
                        state = BlockComment;
                        commentDepth = 1;
                        current += next;
                        ++i;
                    }
                    else if (dialect == Oracle && alternativeQuote(line, i))
                    {
                        // q'[ ... ]': ends at the closing bracket and a quote
                        const QChar open = line[i + 2];
                        quoteEnd = open == '[' ? QChar(']') : open == '(' ? QChar(')') : open == '{' ? QChar('}') : open == '<' ? QChar('>') : open;
                        current += next;
                        current += open;
                        i += 2;
                        state = QuotedText;
                    }
                    else if (dialect == Postgres && c == '$' && !dollarTag(line, i).isEmpty())
                    {
                        // $$ ... $$, $body$ ... $body$
                        tag = dollarTag(line, i);
                        current += tag.mid(1);
                        i += tag.size() - 1;
                        state = DollarText;
                    }
                    else if (dialect == Postgres && (c == 'E' || c == 'e') && next == '\'' && !nameCharacter(line, i - 1))
                    {
                        // E'it\'s': a backslash escapes
                        current += next;
                        ++i;
                        quoteEnd = '\'';
                        escapes = true;
                        state = Text;
                    }
                    else if (c == '\'' || (c == '"' && dialect == MySql && !(textModes & AnsiQuotes)))
                    {
                        quoteEnd = c;
                        escapes = dialect == MySql && !(textModes & NoBackslashEscapes);
                        state = Text;
                    }
                    else if (c == '"' || (c == '`' && dialect == MySql))
                    {
                        quoteEnd = c;
                        state = Name;
                    }
                    else if (c == ';' && (delimiter == ";" ? !isUnit(current) : !staysWhole(current)))
                    {
                        nowColumn = i + 1;
                        close(false, lineNumber);
                        nowColumn = line.size();
                    }
                    break;
                }
                case LineComment:
                    break;
                case BlockComment:
                    if (c == '*' && next == '/')
                    {
                        current += next;
                        ++i;
                        if (--commentDepth == 0)
                            state = Code;
                    }
                    else if (c == '/' && next == '*' && dialect == Postgres)
                    {
                        current += next;
                        ++i;
                        ++commentDepth;
                    }
                    break;
                case Text:
                    if (escapes && c == '\\' && i + 1 < line.size())
                    {
                        current += next;
                        ++i;
                    }
                    else if (c == quoteEnd)
                        state = Code; // a doubled quote opens the text again at once
                    break;
                case Name:
                    if (c == quoteEnd)
                        state = Code;
                    break;
                case DollarText:
                    if (line.mid(i, tag.size()) == tag)
                    {
                        current += tag.mid(1);
                        i += tag.size() - 1;
                        state = Code;
                    }
                    break;
                case QuotedText:
                    if (c == quoteEnd && next == '\'')
                    {
                        current += next;
                        ++i;
                        state = Code;
                    }
                    break;
            }
        }
        if (firstLine != 0 && !line.isEmpty() && !line.back().isSpace())
        {
            contentLine = lineNumber;
            contentEnd = line.size();
        }
        current += '\n';
    }
    close(isUnit(current), 0);
    // every statement has its mark, the commands that are no statements of the database too
    while (result.marks.size() < statements.size())
        result.marks << Mark { nowLine, nowColumn, delimiter };
}
}

