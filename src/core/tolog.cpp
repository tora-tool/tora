// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tolog.h"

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

void toLog::append(const QString &line)
{
    {
        QMutexLocker lock(&m_lock);
        m_lines.append(line);
        if (m_lines.size() > Limit)
            m_lines.remove(0, m_lines.size() - Limit);
    }
    emit lineAdded(line);
}
