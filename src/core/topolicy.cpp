// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/topolicy.h"

#include <QtCore/QFileInfo>
#include <QtCore/QSettings>
#include <QtCore/QStringList>
#include <QtCore/QVariant>

namespace
{
    QString &testFile()
    {
        static QString file;
        return file;
    }

    struct Place
    {
        QString where;
        QSettings::Format format;
    };

    QList<Place> places()
    {
        if (!testFile().isEmpty())
            return { { testFile(), QSettings::IniFormat } };
#if defined(Q_OS_WIN)
        return { { QStringLiteral("HKEY_LOCAL_MACHINE\\Software\\Policies\\TOra"), QSettings::NativeFormat } };
#elif defined(Q_OS_MACOS)
        return { { QStringLiteral("/Library/Managed Preferences/io.github.tora-tool.tora.plist"), QSettings::NativeFormat },
                 { QStringLiteral("/Library/Preferences/io.github.tora-tool.tora.plist"), QSettings::NativeFormat } };
#else
        return { { QStringLiteral("/etc/tora/policy.conf"), QSettings::IniFormat } };
#endif
    }

    bool there(const Place &place)
    {
#if defined(Q_OS_WIN)
        if (place.format == QSettings::NativeFormat)
            return true;   // a registry key: asked for its values
#endif
        return QFileInfo::exists(place.where);
    }
}

bool toPolicy::isSet(const QString &name)
{
    for (const Place &place : places())
    {
        if (!there(place))
            continue;
        const QSettings settings(place.where, place.format);
        if (!settings.contains(name))
            continue;
        const QVariant value = settings.value(name);
        const QString text = value.toString().trimmed().toLower();
        return text == QLatin1String("1") || text == QLatin1String("true") || text == QLatin1String("yes");
    }
    return false;
}

bool toPolicy::passwordSavingDisabled()
{
    return isSet(QStringLiteral("DisablePasswordSaving"));
}

QString toPolicy::source()
{
    const QList<Place> all = places();
    for (const Place &place : all)
        if (there(place))
            return place.where;
    return all.first().where;
}

void toPolicy::readFromForTests(const QString &iniFile)
{
    testFile() = iniFile;
}
