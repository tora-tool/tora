// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tonamefilter.h"

#include <QtCore/QStringList>

QRegularExpression toNameFilter::pattern(const QString &text)
{
    static const QRegularExpression separators(QStringLiteral("[\\s,]+"));
    QStringList alternatives;
    for (const QString &word : text.split(separators, Qt::SkipEmptyParts))
    {
        bool wild = false;
        QString one;
        for (const QChar c : word)
        {
            if (c == QLatin1Char('*') || c == QLatin1Char('%'))
            {
                one += QLatin1String(".*");
                wild = true;
            }
            else if (c == QLatin1Char('?'))
            {
                one += QLatin1Char('.');
                wild = true;
            }
            else
                one += QRegularExpression::escape(QString(c));
        }
        alternatives << (wild ? QLatin1Char('^') + one + QLatin1Char('$') : one);
    }
    if (alternatives.isEmpty())
        return QRegularExpression();
    return QRegularExpression(alternatives.join(QLatin1Char('|')),
                              QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
}
