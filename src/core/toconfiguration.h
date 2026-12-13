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
 * as published by the Free Software Foundation;  only version 3 of
 * the License is valid for this program.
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

#pragma once

#include "core/tora_export.h"
#include "core/toconfenum.h"
#include "core/tosingleton.h"

#include <QtCore/QStringList>
#include <QtCore/QMap>
#include <QtCore/QRecursiveMutex>
#include <QtCore/QMutexLocker>
#include <QtCore/QSet>
#include <QtCore/QSettings>
#include <QtCore/QVariant>
#include <QApplication>
#include "tostyle.h"

namespace ToConfiguration
{
    class ConfigContext;
};

class QMetaEnum;
class toConfigOptionObserver;

class TORA_EXPORT toConfiguration: public QObject
{
    Q_OBJECT;
    friend class ::ToConfiguration::ConfigContext;
    friend class toConfigOptionObserver;
public:
    class OptionNotFound : public std::exception
    {};

    toConfiguration(QObject *parent = 0);
    virtual ~toConfiguration();

    QVariant option(int option);
    QVariant option(QString const& option);
    template <class T> void setOption(QString const& optionName, T const& newVal)
    {
        if (m_optionToEnumMap.contains(optionName))
        {
            setOption(m_optionToEnumMap.value(optionName), newVal);
        }
        else
        {
            logUnknownOption(optionName);
        }
    }

    // Only the types below are kept. Any other was taken and dropped without
    // a word (which tools are on, the template files, the help files, the
    // browser's filter type and the way to end a session were never saved):
    // now it does not compile. Pass a QVariant, or an int for an enum.
    template <class T> void setOption(int option, T const&) = delete;

    void saveAll();

    /*! \brief Set the QSettings access strings.
        QSettings uses these. It's used in the main.cpp before
        new QApplication instance init.
        The 2nd usage is in the toConfiguration constructor due
        some strange loading -- values are ignored with empty
        QSettings constructor (maybe due the Loki lib?) */
    static void setQSettingsEnv();

    /*! \brief The files of settings are their owner's alone.
        They hold the saved passwords, which anyone on the machine could
        read. Rights of files there are narrowed, and on Linux a file
        that is not there yet is made so: QSettings keeps the rights of
        the file it writes anew. Nothing to do on Windows, where the
        user's folder is the user's own. */
    static void protectSettingsFiles();

    /*! \brief Where the options are kept: a file, or on Windows the
        registry key. */
    QString settingsFileName();

    // Application location paths
    static QString sharePath();
protected:
    void registerConfigContext(QString const& context, QMetaEnum const& fields, ToConfiguration::ConfigContext const*);
    void registerConfigObserver(toConfigOptionObserver *);
    void unRegisterConfigObserver(toConfigOptionObserver *);
private:
    void logUnknownOption(QString const&);

    QRecursiveMutex m_lock;      // guards the maps below and m_settings
    QMap<unsigned, QVariant> m_configMap;
    QMap<unsigned, ToConfiguration::ConfigContext const*> m_configContextPtrMap;
    QMap<QString, QMetaEnum> m_contextMap;
    QMap<QString, ToConfiguration::ConfigContext const*> m_contextSetPtrMap;
    QMap<QString, int> m_optionToEnumMap;
    QMap<int, QString> m_enumToOptionMap;
    QScopedPointer<QSettings> m_settings;
    QSettings &settings();

    void notifyOservers(int option, QVariant const&) const;
    QMap<int, QSet<toConfigOptionObserver*> > m_observers;
};

template<> TORA_EXPORT
void toConfiguration::setOption <QVariant>(int option, QVariant const&);

template<> TORA_EXPORT
void toConfiguration::setOption <QString>(int option, QString const&);

template<> TORA_EXPORT
void toConfiguration::setOption <int>(int option, int const&);

template<> TORA_EXPORT
void toConfiguration::setOption <bool>(int option, bool const&);

template<> TORA_EXPORT
void toConfiguration::setOption <QDate>(int option, QDate const&);

class TORA_EXPORT toConfigurationNewSingle: public toSingleton<toConfiguration> {};

class toConfigOptionObserver : public QObject
{
    Q_OBJECT;
    friend class toConfiguration;
public:
    toConfigOptionObserver(int option)
        : m_option(option)
    {
        toConfigurationNewSingle::Instance().registerConfigObserver(this);
        m_value = toConfigurationNewSingle::Instance().option(option);
    }
    virtual ~toConfigOptionObserver()
    {
        toConfigurationNewSingle::Instance().unRegisterConfigObserver(this);
    }

    operator bool()    const;
    operator int()     const;
    operator QString() const;
    operator QDate()   const;

public slots:
    void notify(QVariant const newval)
    {
        m_value = newval;
		valueChanged(newval);
    }

signals:
    void valueChanged(QVariant const&);

protected:
    int m_option;
    QVariant m_value;
};

template <int option>
class OptionObserver : public toConfigOptionObserver
{
public:
    OptionObserver() : toConfigOptionObserver(option) {};
};
