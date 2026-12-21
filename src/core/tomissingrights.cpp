// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program
// with the Oracle Client libraries and distribute executables, as long
// as you follow the requirements of the GNU GPL in regard to all of the
// software in the executable aside from Oracle client libraries.

#include "core/tomissingrights.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QRegularExpression>

QString toMissingRights::said(const QString &message)
{
    if (!message.contains(QLatin1String("ORA-00942")))
        return QString();
    // 23ai and later name the object; before that only the statement shows what was read
    static const QRegularExpression named(QStringLiteral("ORA-00942:[^\\n]*\"SYS\"\\.\"((?:G?V_\\$|DBA_|X\\$|CDB_)[A-Z0-9_$#]+)\""));
    static const QRegularExpression read(QStringLiteral("\\b(?:sys\\.)?((?:g?v\\$|dba_|x\\$|cdb_)[a-z0-9_$#]+)"),
                                         QRegularExpression::CaseInsensitiveOption);
    QString view;
    const QRegularExpressionMatch one = named.match(message);
    if (one.hasMatch())
        view = one.captured(1).replace(QLatin1String("V_$"), QLatin1String("V$"));
    else if (!message.contains(QLatin1String("\"."))     // an object is named, and it is not the dictionary's
             && read.match(message).hasMatch())
        return QCoreApplication::translate("toMissingRights",
                                           "This login may not read the dictionary views this page uses. "
                                           "A DBA can grant it SELECT_CATALOG_ROLE or SELECT ANY DICTIONARY.");
    if (view.isEmpty())
        return QString();
    return QCoreApplication::translate("toMissingRights",
                                       "This login may not read %1. A DBA can grant it SELECT_CATALOG_ROLE or SELECT ANY DICTIONARY.")
           .arg(view);
}
