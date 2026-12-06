// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tolog.h"
#include "core/topasswordmask.h"

#include <QtCore/QMutexLocker>

toLog &toLog::instance()
{
    static toLog *log = new toLog;  // never destroyed: messages come until the very end
    return *log;
}

QStringList toLog::lines() const
{
    QMutexLocker lock(&m_lock);
    return m_lines;
}

// The log shows statements, among them those that set a password: none is
// kept or shown. A statement comes a line at a time, so a line that ends
// where the password is to follow ("... IDENTIFIED BY") is looked at
// together with the next one.
void toLog::append(const QString &text)
{
    QString line = text;
    {
        QMutexLocker lock(&m_lock);
        const auto names = [](const QString &words)
        {
            return words.contains(QLatin1String("identified"), Qt::CaseInsensitive)
                   || words.contains(QLatin1String("password"), Qt::CaseInsensitive)
                   || words.contains(QLatin1String("replace"), Qt::CaseInsensitive)
                   || words.contains(QLatin1String("conn"), Qt::CaseInsensitive);
        };
        if (!m_before.isEmpty())
        {
            const QString both = toPasswordMask::mask(m_before + QLatin1Char('\n') + line);
            line = both.mid(both.indexOf(QLatin1Char('\n')) + 1);
        }
        else if (names(line))
            line = toPasswordMask::mask(line);
        m_before = names(text) ? text : QString();
        m_lines.append(line);
        if (m_lines.size() > Limit)
            m_lines.remove(0, m_lines.size() - Limit);
    }
    emit lineAdded(line);
}
