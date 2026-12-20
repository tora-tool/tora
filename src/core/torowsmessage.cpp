// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "core/torowsmessage.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QRegularExpression>

namespace
{
// The first word of a statement, past spaces and comments
QString firstWord(const QString &sql)
{
    int i = 0;
    const int n = sql.size();
    while (i < n)
    {
        if (sql.at(i).isSpace())
            ++i;
        else if (sql.mid(i, 2) == QLatin1String("--"))
        {
            const int end = sql.indexOf('\n', i);
            i = end < 0 ? n : end + 1;
        }
        else if (sql.mid(i, 2) == QLatin1String("/*"))
        {
            const int end = sql.indexOf(QLatin1String("*/"), i + 2);
            i = end < 0 ? n : end + 2;
        }
        else
            break;
    }
    int j = i;
    while (j < n && (sql.at(j).isLetter() || sql.at(j) == '_'))
        ++j;
    return sql.mid(i, j - i).toUpper();
}
}

QString toRowsVerb(const QString &sql)
{
    const QString word = firstWord(sql);
    if (word == QLatin1String("INSERT") || word == QLatin1String("UPDATE") || word == QLatin1String("DELETE")
            || word == QLatin1String("MERGE"))
        return word;
    return QString();
}

QString toRowsMessage(const QString &sql, unsigned long rows)
{
    const QString word = firstWord(sql);
    const bool one = rows == 1;
    const QString count = QString::number(rows);
    if (word == QLatin1String("INSERT"))
        return one ? QCoreApplication::translate("toRowsMessage", "1 row inserted.")
                   : QCoreApplication::translate("toRowsMessage", "%1 rows inserted.").arg(count);
    if (word == QLatin1String("UPDATE"))
        return one ? QCoreApplication::translate("toRowsMessage", "1 row updated.")
                   : QCoreApplication::translate("toRowsMessage", "%1 rows updated.").arg(count);
    if (word == QLatin1String("DELETE"))
        return one ? QCoreApplication::translate("toRowsMessage", "1 row deleted.")
                   : QCoreApplication::translate("toRowsMessage", "%1 rows deleted.").arg(count);
    if (word == QLatin1String("MERGE"))
        return one ? QCoreApplication::translate("toRowsMessage", "1 row merged.")
                   : QCoreApplication::translate("toRowsMessage", "%1 rows merged.").arg(count);
    // an anonymous block, whatever its count, as SQL*Plus says it
    if (word == QLatin1String("BEGIN") || word == QLatin1String("DECLARE"))
    {
        // MariaDB's BEGIN NOT ATOMIC ... END is no PL/SQL
        static const QRegularExpression notAtomic(QStringLiteral("\\bBEGIN\\s+NOT\\s+ATOMIC\\b"), QRegularExpression::CaseInsensitiveOption);
        if (notAtomic.match(sql).hasMatch())
            return QCoreApplication::translate("toRowsMessage", "Block executed.");
        return QCoreApplication::translate("toRowsMessage", "PL/SQL procedure successfully completed.");
    }
    if (rows == 0)
        return QString();
    return one ? QCoreApplication::translate("toRowsMessage", "1 row processed.")
               : QCoreApplication::translate("toRowsMessage", "%1 rows processed.").arg(count);
}
