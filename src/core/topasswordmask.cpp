// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/topasswordmask.h"

#include <QtCore/QRegularExpression>

namespace
{
    // a secret as it is written: "x" (Oracle), 'x' (with '' or \'), or a
    // bare word. A quote that is not closed (an error cuts the statement
    // short) falls to the bare word, to its end
#define SECRET R"RX(("(?:[^"]|"")*"|'(?:[^'\\]|''|\\.)*'|[^\s;,()]+))RX"

    QString stars(const QString &secret, bool bare)
    {
        if (bare)
            return QString::fromLatin1("********");
        if (secret.size() >= 2 && secret.startsWith('"') && secret.endsWith('"'))
            return QString::fromLatin1("\"********\"");
        if (secret.size() >= 2 && secret.startsWith('\'') && secret.endsWith('\''))
            return QString::fromLatin1("'********'");
        return QString::fromLatin1("********");
    }

    // every match of the expression: its capture "group" replaced by stars
    QString replaced(const QString &text, const QRegularExpression &expression, int group, bool bare)
    {
        QString result;
        int from = 0;
        QRegularExpressionMatchIterator matches = expression.globalMatch(text);
        while (matches.hasNext())
        {
            const QRegularExpressionMatch match = matches.next();
            if (match.capturedStart(group) < 0)
                continue;
            const QString secret = match.captured(group);
            // IDENTIFIED BY RANDOM PASSWORD of MySQL has no password in it
            if (secret.compare(QLatin1String("RANDOM"), Qt::CaseInsensitive) == 0)
                continue;
            result += text.mid(from, match.capturedStart(group) - from) + stars(secret, bare);
            from = match.capturedEnd(group);
        }
        return result + text.mid(from);
    }
}

static QString masked(const QString &text, bool bare)
{
    // nothing to look for in most texts: the words first
    if (!text.contains(QLatin1String("IDENTIFIED"), Qt::CaseInsensitive)
            && !text.contains(QLatin1String("PASSWORD"), Qt::CaseInsensitive)
            && !text.contains(QLatin1String("CONN"), Qt::CaseInsensitive))
        return text;

    const QRegularExpression::PatternOptions options = QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption;
    static const QRegularExpression identified(
        QString::fromLatin1(R"RX(\bIDENTIFIED\s+(?:WITH\s+\S+\s+)?(?:BY|AS)\s+(?:VALUES\s+)?)RX" SECRET), options);
    // the old password, behind the new one
    static const QRegularExpression replace(
        QString::fromLatin1(R"RX(\bIDENTIFIED\s+(?:WITH\s+\S+\s+)?(?:BY|AS)\s+(?:"\*{8}"|'\*{8}'|\*{8})\s+REPLACE\s+)RX" SECRET), options);
    // PASSWORD 'x', ENCRYPTED PASSWORD 'x', PASSWORD = 'x', SET PASSWORD FOR u = 'x', PASSWORD('x')
    static const QRegularExpression password(
        QString::fromLatin1(R"RX(\bPASSWORD(?:\s+FOR\s+\S+)?\s*(?:=|\()?\s*('(?:[^'\\]|''|\\.)*'|'[^\s;,()]*))RX"), options);
    // CONNECT user/password[@database] of SQL*Plus, at the start of a line
    static const QRegularExpression connect(
        QString::fromLatin1(R"RX((?:^|\n)[ \t]*CONN(?:ECT)?[ \t]+[^\s/@]+/([^\s@]+))RX"), options);

    QString result = replaced(text, identified, 1, bare);
    result = replaced(result, replace, 1, bare);
    result = replaced(result, password, 1, bare);
    result = replaced(result, connect, 1, bare);
    return result;
}

QString toPasswordMask::mask(const QString &text)
{
    return masked(text, false);
}

QString toPasswordMask::unusable(const QString &text)
{
    return masked(text, true);
}
