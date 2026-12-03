// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toscriptsplit.h"

#include <QtCore/QRegularExpression>

QString toScriptSplit::bare(const QString &sql)
{
    QString bare;
    for (qsizetype i = 0; i < sql.size(); ++i)
    {
        const QChar c = sql[i];
        if (c == '-' && sql.mid(i, 2) == "--")
        {
            while (i < sql.size() && sql[i] != '\n')
                ++i;
            bare += ' ';
        }
        else if (c == '/' && sql.mid(i, 2) == "/*")
        {
            const qsizetype end = sql.indexOf("*/", i + 2);
            i = end < 0 ? sql.size() : end + 1;
            bare += ' ';
        }
        else if (c == '\'' || c == '"')
        {
            const qsizetype end = sql.indexOf(c, i + 1);
            i = end < 0 ? sql.size() : end;
            bare += "''";
        }
        else
            bare += c;
    }
    return bare.simplified().toUpper();
}

QList<toScriptSplit::Statement> toScriptSplit::split(const QString &script)
{
    // A statement that begins like this is PL/SQL: its semicolons are its own
    static const QRegularExpression unit(
        "^(?:BEGIN\\b|DECLARE\\b|<<|WITH (?:FUNCTION|PROCEDURE)\\b|"
        "CREATE (?:OR REPLACE )?(?:(?:NON)?EDITIONABLE )?(?:(?:NO )?FORCE )?(?:(?:NON)?EDITIONABLE )?"
        "(?:PACKAGE|PROCEDURE|FUNCTION|TRIGGER|TYPE|LIBRARY)\\b)");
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
        statement.block = keepSemicolons;
        current.clear();
        firstLine = 0;
        hasCode = false;
        if (!keepSemicolons)
            while (statement.sql.endsWith(';'))
                statement.sql.chop(1);
        // what is left may be comments alone
        if (!bare(statement.sql).isEmpty())
            statements << statement;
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
    enum { Code, LineComment, BlockComment, Text, Name, QuotedText } state = Code;
    QChar quoteEnd;
    const QStringList lines = script.split('\n');
    for (qsizetype at = 0; at < lines.size(); ++at)
    {
        const QString &line = lines[at];
        ++lineNumber;
        if (state == LineComment)
            state = Code;
        // at the beginning of a statement, after comments if any: a command of SQL*Plus
        if (state == Code && !hasCode)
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
                    statement.sql = "BEGIN " + called.captured(1).trimmed() + "; END;";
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
        if (state == Code && line.trimmed() == "/")
        {
            close(unit.match(bare(current)).hasMatch(), lineNumber - 1);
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
                    if (!c.isSpace() && !(c == '-' && next == '-') && !(c == '/' && next == '*'))
                        hasCode = true;
                    if (c == '-' && next == '-')
                        state = LineComment;
                    else if (c == '/' && next == '*')
                    {
                        state = BlockComment;
                        current += next;
                        ++i;
                    }
                    else if ((c == 'q' || c == 'Q') && next == '\'' && i + 2 < line.size()
                             && (i == 0 || !(line[i - 1].isLetterOrNumber() || line[i - 1] == '_')))
                    {
                        // q'[ ... ]': ends at the closing bracket and a quote
                        const QChar open = line[i + 2];
                        quoteEnd = open == '[' ? QChar(']') : open == '(' ? QChar(')') : open == '{' ? QChar('}') : open == '<' ? QChar('>') : open;
                        current += next;
                        current += open;
                        i += 2;
                        state = QuotedText;
                    }
                    else if (c == '\'')
                        state = Text;
                    else if (c == '"')
                        state = Name;
                    else if (c == ';' && !unit.match(bare(current)).hasMatch())
                        close(false, lineNumber);
                    break;
                case LineComment:
                    break;
                case BlockComment:
                    if (c == '*' && next == '/')
                    {
                        current += next;
                        ++i;
                        state = Code;
                    }
                    break;
                case Text:
                    if (c == '\'')
                        state = Code; // a doubled quote opens the text again at once
                    break;
                case Name:
                    if (c == '"')
                        state = Code;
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
    close(unit.match(bare(current)).hasMatch(), lineNumber);
    // a statement the text ends in ends on its last line that is no blank
    return statements;
}

