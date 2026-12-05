// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tobugreport.h"

#include <QtCore/QFileInfo>
#include <QtCore/QLibrary>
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

QString toBugReport::oracleClientVersion(const QString &libraryPath)
{
    if (libraryPath.isEmpty() || !QFileInfo::exists(libraryPath))
        return QString();
    // the library is in the process already: this takes its handle again
    QLibrary library(libraryPath);
    typedef int (*ClientVersion)(int *, int *, int *, int *, int *);
    const ClientVersion ask = reinterpret_cast<ClientVersion>(library.resolve("OCIClientVersion"));
    if (!ask)
        return QString();
    int major = 0, minor = 0, update = 0, patch = 0, port = 0;
    ask(&major, &minor, &update, &patch, &port);
    if (major <= 0)
        return QString();
    return QStringLiteral("%1.%2.%3.%4.%5").arg(major).arg(minor).arg(update).arg(patch).arg(port);
}

QString toBugReport::operatingSystem()
{
    return QStringLiteral("%1 (%2)").arg(QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture());
}
