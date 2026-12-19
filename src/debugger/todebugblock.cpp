// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "debugger/todebugblock.h"

#include "parsing/toscriptsplit.h"
#include "parsing/tosqltokens.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QList>

namespace
{
QString tr(const char *text)
{
    return QCoreApplication::translate("toDebugBlock", text);
}

/** The tokens of an Oracle text that are not blank */
QList<toSqlTokens::Token> tokensOf(const QString &text)
{
    QList<toSqlTokens::Token> all;
    toSqlTokens::Reader reader(text, toScriptSplit::Oracle);
    for (toSqlTokens::Token token = reader.next(); token.kind != toSqlTokens::End; token = reader.next())
        if (token.kind != toSqlTokens::Blank)
            all.append(token);
    return all;
}

QString textOf(const QString &text, const toSqlTokens::Token &token)
{
    return text.mid(token.start, token.end - token.start);
}

bool code(const QString &text, const toSqlTokens::Token &token, const char *word)
{
    return token.kind == toSqlTokens::Code && textOf(text, token).compare(QLatin1String(word), Qt::CaseInsensitive) == 0;
}

/** A bind variable as the lexer gives it: ':' and a name, a number or a quoted name */
bool isBind(const QString &text, const toSqlTokens::Token &token)
{
    if (token.kind != toSqlTokens::Code || token.end - token.start < 2 || text.at(token.start) != QLatin1Char(':'))
        return false;
    const QChar next = text.at(token.start + 1);
    return next.isLetterOrNumber() || next == QLatin1Char('"');
}

bool isNamePart(const QString &text, const toSqlTokens::Token &token)
{
    if (token.kind == toSqlTokens::Name)
        return true;
    return token.kind == toSqlTokens::Code && text.at(token.start).isLetter();
}

toDebugBlockText refused(const QString &why)
{
    toDebugBlockText result;
    result.error = why;
    return result;
}

const char *CallForm = QT_TRANSLATE_NOOP("toDebugBlock",
                                         "Only CALL name(...) or CALL name(...) INTO :bind can be debugged as it is: write it as a BEGIN ... END; block.");
}

toDebugBlockText toDebugPrepareBlock(const QString &statement)
{
    const QList<toScriptSplit::Statement> statements = toScriptSplit::split(statement, toScriptSplit::Oracle);
    if (statements.isEmpty())
        return refused(tr("There is no statement to debug."));
    if (statements.size() > 1)
        return refused(tr("Debug runs one PL/SQL block or CALL; the text holds %1 statements.").arg(statements.size()));
    const toScriptSplit::Statement &only = statements.first();
    if (only.sqlplus)
        return refused(tr("A command of SQL*Plus cannot be debugged."));
    const QString sql = only.sql;
    const QList<toSqlTokens::Token> tokens = tokensOf(sql);
    for (const toSqlTokens::Token &token : tokens)
        if (token.kind == toSqlTokens::OpenText || token.kind == toSqlTokens::OpenComment)
            return refused(tr("A text, quoted name or comment in the statement is never closed."));
    int first = 0;
    while (first < tokens.size() && tokens.at(first).kind == toSqlTokens::Comment)
        ++first;
    if (first == tokens.size())
        return refused(tr("There is no statement to debug."));

    if (code(sql, tokens.at(first), "DECLARE") || code(sql, tokens.at(first), "BEGIN"))
    {
        toDebugBlockText result;
        result.text = sql;
        result.rewritten = only.rewritten;  // EXEC, made a block by the cut
        int last = int(tokens.size()) - 1;
        while (last > first && tokens.at(last).kind == toSqlTokens::Comment)
            --last;
        if (!code(sql, tokens.at(last), ";"))
            result.text.insert(tokens.at(last).end, QLatin1Char(';'));
        return result;
    }
    if (!code(sql, tokens.at(first), "CALL"))
        return refused(tr("Only a PL/SQL block (DECLARE or BEGIN), EXEC or CALL can be debugged."));

    // CALL name(.name)* ( arguments ) [INTO :bind] [;]
    int at = first + 1;
    const int nameFrom = at;
    if (at >= tokens.size() || !isNamePart(sql, tokens.at(at)))
        return refused(tr(CallForm));
    ++at;
    while (at + 1 < tokens.size() && code(sql, tokens.at(at), ".") && isNamePart(sql, tokens.at(at + 1)))
        at += 2;
    if (at >= tokens.size() || !code(sql, tokens.at(at), "("))
        return refused(tr(CallForm));
    int depth = 0;
    int close = -1;
    for (int i = at; i < tokens.size(); ++i)
    {
        if (tokens.at(i).kind != toSqlTokens::Code)
            continue;
        if (code(sql, tokens.at(i), "("))
            ++depth;
        else if (code(sql, tokens.at(i), ")") && --depth == 0)
        {
            close = i;
            break;
        }
    }
    if (close < 0)
        return refused(tr(CallForm));
    at = close + 1;
    while (at < tokens.size() && tokens.at(at).kind == toSqlTokens::Comment)
        ++at;
    QString into;
    if (at < tokens.size() && code(sql, tokens.at(at), "INTO"))
    {
        ++at;
        while (at < tokens.size() && tokens.at(at).kind == toSqlTokens::Comment)
            ++at;
        if (at >= tokens.size() || !isBind(sql, tokens.at(at)))
            return refused(tr(CallForm));
        into = textOf(sql, tokens.at(at));
        ++at;
    }
    while (at < tokens.size() && (tokens.at(at).kind == toSqlTokens::Comment || code(sql, tokens.at(at), ";")))
        ++at;
    if (at < tokens.size())
        return refused(tr(CallForm));

    const QString called = sql.mid(tokens.at(nameFrom).start, tokens.at(close).end - tokens.at(nameFrom).start);
    toDebugBlockText result;
    result.rewritten = true;
    result.text = into.isEmpty() ? QStringLiteral("BEGIN %1; END;").arg(called) : QStringLiteral("BEGIN %1 := %2; END;").arg(into, called);
    return result;
}

QString toDebugBindForm(const QString &block, QStringList *names, QString *error)
{
    QString result;
    qsizetype copied = 0;
    const QList<toSqlTokens::Token> tokens = tokensOf(block);
    for (int i = 0; i < tokens.size(); ++i)
    {
        const toSqlTokens::Token &token = tokens.at(i);
        if (!isBind(block, token))
            continue;
        const QString written = textOf(block, token);
        const QChar first = written.at(1);
        if (!first.isLetter())
        {
            if (error)
                *error = first == QLatin1Char('"') ? tr("The quoted bind variable %1 cannot be debugged: give it a plain name.").arg(written)
                                                   : tr("The numbered bind variable %1 cannot be debugged: give it a name.").arg(written);
            return QString();
        }
        if (i + 1 < tokens.size() && tokens.at(i + 1).start == token.end && isBind(block, tokens.at(i + 1)))
        {
            if (error)
                *error = tr("The indicator variable in %1%2 cannot be debugged.").arg(written, textOf(block, tokens.at(i + 1)));
            return QString();
        }
        const QString name = written.mid(1).toUpper();
        if (names && !names->contains(name))
            names->append(name);
        result += block.mid(copied, token.start - copied);
        result += QLatin1Char(':') + name + QStringLiteral("<char[4000],inout>");
        copied = token.end;
    }
    result += block.mid(copied);
    return result;
}
