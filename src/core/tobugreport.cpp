// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tobugreport.h"

#include <QtCore/QSysInfo>
#include <QtCore/QUrlQuery>

QUrl toBugReport::url(const QString &version, const QString &os, const QString &qt, const QString &oracleClient)
{
    QUrl url(QStringLiteral("https://github.com/tora-tool/tora/issues/new"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("template"), QStringLiteral("bug_report.yml"));
    // the ids of the form's fields
    const QList<QPair<QString, QString>> fields
    {
        { QStringLiteral("version"), version },
        { QStringLiteral("os"), os },
        { QStringLiteral("qt"), qt },
        { QStringLiteral("client"), oracleClient },
    };
    for (const auto &field : fields)
        if (!field.second.trimmed().isEmpty())
            query.addQueryItem(field.first, QString::fromLatin1(QUrl::toPercentEncoding(field.second.trimmed())));
    url.setQuery(query);
    return url;
}

QString toBugReport::operatingSystem()
{
    return QStringLiteral("%1 (%2)").arg(QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture());
}
