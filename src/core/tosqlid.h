
/* BEGIN_COMMON_COPYRIGHT_HEADER
 *
 * TOra - An Oracle Toolkit for DBA's and developers
 *
 * Shared/mixed copyright is held throughout files in this product
 *
 * Portions Copyright (C) 2000-2001 Underscore AB
 * Portions Copyright (C) 2003-2005 Quest Software, Inc.
 * Portions Copyright (C) 2004-2013 Numerous Other Contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation;  either version 2 of
 * the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * https://www.gnu.org/licenses/.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */
// Copyright (C) 2026 Mark Williams

#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QCryptographicHash>
#include <QtCore/QString>
#include <QtCore/QtEndian>

/** The SQL_ID Oracle gives a statement: the last 64 bits of the MD5 of its
 *  text with a NUL after it, in Oracle's base 32. Moved from Utils so that
 *  code without the rest of TOra can use it. Based on
 *  http://www.slaviks-blog.com/2010/03/30/oracle-sql_id-and-hash-value/
 *  @param sql the text as it is sent: a CR/LF counts as a LF */
inline QString toSqlId(const QString &sql)
{
    QByteArray text = sql.toUtf8();
    text.replace("\r", "");
    text.append('\0');
    const QByteArray hash = QCryptographicHash::hash(text, QCryptographicHash::Md5);
    // two words of 32 bits, as a little-endian machine reads them
    const quint64 msb = qFromLittleEndian<quint32>(hash.constData() + 8);
    const quint64 lsb = qFromLittleEndian<quint32>(hash.constData() + 12);
    quint64 value = (msb << 32) | lsb;
    static const char *const base32 = "0123456789abcdfghjkmnpqrstuvwxyz";
    if (value == 0)
        return QStringLiteral("0");
    QString id;
    while (value)
    {
        id.prepend(QLatin1Char(base32[value % 32]));
        value /= 32;
    }
    return id.rightJustified(13, QLatin1Char('0'));
}
