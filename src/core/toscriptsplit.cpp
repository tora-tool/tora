// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toscriptsplit.h"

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
bool dashComment(const QString &text, qsizetype at, toScriptSplit::Dialect dialect)
{
    if (at + 1 >= text.size() || text[at] != '-' || text[at + 1] != '-')
        return false;
    if (dialect != toScriptSplit::MySql || at + 2 >= text.size())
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

int toScriptSplit::textModesAfter(const QString &sql, int before)
{
    static const QRegularExpression sets("\\bsql_mode\\s*:?=\\s*(?:'([^']*)'|\"([^\"]*)\"|(\\S))",
                                         QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression set("^\\s*SET\\b", QRegularExpression::CaseInsensitiveOption);
    if (!set.match(sql).hasMatch())
        return before;
    // SET GLOBAL is for the sessions that come later
    static const QRegularExpression global("\\b(?:GLOBAL|PERSIST|PERSIST_ONLY)\\s+sql_mode\\b|@@(?:GLOBAL|PERSIST|PERSIST_ONLY)\\s*\\.\\s*sql_mode\\b",
                                           QRegularExpression::CaseInsensitiveOption);
    if (global.match(sql).hasMatch())
        return sql.count(QRegularExpression("\\bsql_mode\\b", QRegularExpression::CaseInsensitiveOption)) > 1 ? before | ModesUnknown : before;
    const QRegularExpressionMatch match = sets.match(sql);
    if (!match.hasMatch())
        return before;
    if (!match.captured(3).isEmpty())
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

QList<toScriptSplit::Statement> toScriptSplit::split(const QString &script, Dialect dialect, int textModes)
{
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
    // MySQL: what ends a statement, as DELIMITER sets it
    static const QRegularExpression delimiterLine("^\\s*DELIMITER\\s+(\\S+)\\s*$", QRegularExpression::CaseInsensitiveOption);
    QString delimiter = ";";
    QList<Statement> statements;
    QString current;
    // the lines, from 1, of the first character of the statement that is no blank, and of the line being read
    int firstLine = 0, lineNumber = 0;
    // the statement being read holds code, not only comments: a command of
    // SQL*Plus counts as one only before that
    bool hasCode = false;
    const auto close = [&](bool keepSemicolons, int lastLine)
    {
        Statement statement;
        statement.sql = current.trimmed();
        statement.firstLine = firstLine;
        statement.lastLine = lastLine;
        statement.block = keepSemicolons && dialect == Oracle;
        current.clear();
        firstLine = 0;
        hasCode = false;
        if (!keepSemicolons)
            while (statement.sql.endsWith(';'))
                statement.sql.chop(1);
        // what is left may be comments alone
        if (!bare(statement.sql, dialect, true, textModes).isEmpty())
            statements << statement;
        // the statements after a SET of sql_mode are read as it leaves the session
        if (dialect == MySql)
            textModes = textModesAfter(statement.sql, textModes);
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
            close(isUnit(current), lineNumber - 1);
            continue;
        }
        for (qsizetype i = 0; i < line.size(); ++i)
        {
            const QChar c = line[i];
            const QChar next = i + 1 < line.size() ? line[i + 1] : QChar();
            if (firstLine == 0 && !c.isSpace())
                firstLine = lineNumber;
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
                        close(false, lineNumber);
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
                        close(false, lineNumber);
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
        current += '\n';
    }
    close(isUnit(current), lineNumber);
    // a statement the text ends in ends on its last line that is no blank
    return statements;
}

