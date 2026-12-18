// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "debugger/todebugsettings.h"

#include "core/toconnection.h"

#include <QSettings>

namespace
{
const QString EngineKey = QStringLiteral("Debugger/Engine");
const QString GlobalCallback = QStringLiteral("Debugger/Callback");

QString connectionGroup(const toConnection &connection)
{
    // One level of the settings tree: no slash in the name
    QString name = connection.description(false);
    name.replace(QLatin1Char('/'), QLatin1Char('|')).replace(QLatin1Char('\\'), QLatin1Char('|'));
    return QStringLiteral("Debugger/Connections/") + name;
}

toDebugEngineJdwp::Callback readCallback(const QString &group)
{
    QSettings settings;
    toDebugEngineJdwp::Callback callback;
    callback.host = settings.value(group + QStringLiteral("/Host")).toString().trimmed();
    callback.firstPort = quint16(settings.value(group + QStringLiteral("/FirstPort"), 0).toUInt());
    callback.lastPort = quint16(settings.value(group + QStringLiteral("/LastPort"), 0).toUInt());
    if (callback.lastPort < callback.firstPort)
        callback.lastPort = callback.firstPort;
    return callback;
}

void writeCallback(const QString &group, const toDebugEngineJdwp::Callback &callback)
{
    QSettings settings;
    settings.setValue(group + QStringLiteral("/Host"), callback.host.trimmed());
    settings.setValue(group + QStringLiteral("/FirstPort"), uint(callback.firstPort));
    settings.setValue(group + QStringLiteral("/LastPort"), uint(qMax(callback.firstPort, callback.lastPort)));
}
}

toDebugSettings::Engine toDebugSettings::engine()
{
    const QString name = QSettings().value(EngineKey).toString();
    if (name == QLatin1String("jdwp"))
        return Jdwp;
    if (name == QLatin1String("auto"))
        return Automatic;
    // the engine that needs nothing of the network, unless another is chosen
    return DbmsDebug;
}

void toDebugSettings::setEngine(Engine engine)
{
    QSettings settings;
    if (engine == DbmsDebug)
        settings.remove(EngineKey);
    else
        settings.setValue(EngineKey, engine == Jdwp ? QStringLiteral("jdwp") : QStringLiteral("auto"));
}

toDebugEngineJdwp::Callback toDebugSettings::callback()
{
    return readCallback(GlobalCallback);
}

void toDebugSettings::setCallback(const toDebugEngineJdwp::Callback &callback)
{
    writeCallback(GlobalCallback, callback);
}

bool toDebugSettings::hasOwnCallback(const toConnection &connection)
{
    return QSettings().value(connectionGroup(connection) + QStringLiteral("/Own"), false).toBool();
}

toDebugEngineJdwp::Callback toDebugSettings::callback(const toConnection &connection)
{
    return hasOwnCallback(connection) ? readCallback(connectionGroup(connection)) : callback();
}

void toDebugSettings::setOwnCallback(const toConnection &connection, bool set, const toDebugEngineJdwp::Callback &callback)
{
    const QString group = connectionGroup(connection);
    QSettings settings;
    if (!set)
    {
        for (const char *key : {"/Own", "/Host", "/FirstPort", "/LastPort"})
            settings.remove(group + QLatin1String(key));
        return;
    }
    settings.setValue(group + QStringLiteral("/Own"), true);
    writeCallback(group, callback);
}

QString toDebugSettings::fallback(const toConnection &connection)
{
    return QSettings().value(connectionGroup(connection) + QStringLiteral("/Fallback")).toString();
}

void toDebugSettings::setFallback(const toConnection &connection, const QString &why)
{
    QSettings settings;
    const QString key = connectionGroup(connection) + QStringLiteral("/Fallback");
    if (why.isEmpty())
        settings.remove(key);
    else
        settings.setValue(key, why);
}

bool toDebugSettings::usesJdwp(const toConnection &connection)
{
    switch (engine())
    {
    case Jdwp:
        return true;
    case DbmsDebug:
        return false;
    case Automatic:
        break;
    }
    return fallback(connection).isEmpty();
}
