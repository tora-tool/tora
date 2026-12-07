// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/topasswordkeychain.h"

#include <QtCore/QCoreApplication>

#include <qt6keychain/keychain.h>

#ifdef TORA_KEYCHAIN_DBUS
#include <QtDBus/QDBusConnection>
#include <QtDBus/QDBusConnectionInterface>
#endif

namespace
{
    QString noKeychain()
    {
#if defined(Q_OS_WIN)
        return QCoreApplication::translate("toPasswordStore", "Windows gives this session no credential store (Credential Manager).");
#elif defined(Q_OS_MACOS)
        return QCoreApplication::translate("toPasswordStore", "The keychain of macOS cannot be reached from this session.");
#else
        return QCoreApplication::translate("toPasswordStore",
                                           "No keychain is running in this session (GNOME Keyring, KWallet or another Secret Service provider).");
#endif
    }

    // A job runs by itself and deletes itself; never with the fallback that
    // writes passwords as plain text into the settings
    template <class Job>
    void run(Job *job, const QString &key, const toPasswordStore::Done &done, bool reads)
    {
        job->setAutoDelete(true);
        job->setInsecureFallback(false);
        job->setKey(key);
        QObject::connect(job, &QKeychain::Job::finished, job, [done, reads](QKeychain::Job *finished)
        {
            toPasswordStore::Outcome outcome;
            const QKeychain::Error error = finished->error();
            if (error == QKeychain::NoError)
            {
                outcome.ok = true;
                if (reads)
                    outcome.password = static_cast<QKeychain::ReadPasswordJob*>(finished)->textData();
            }
            else if (error == QKeychain::EntryNotFound)
            {
                // nothing to read; nothing to remove is what was wanted
                outcome.missing = reads;
                outcome.ok = !reads;
            }
            else if (error == QKeychain::NoBackendAvailable)
                outcome.error = noKeychain();
            else
                outcome.error = finished->errorString();
            if (done)
                done(outcome);
        });
        job->start();
    }
}

toKeychainPasswordStore::toKeychainPasswordStore(const QString &service)
    : m_service(service)
{
}

#ifdef TORA_KEYCHAIN_DBUS
// Linux: QtKeychain says yes wherever its libraries load, also in a session
// with no bus to reach a keychain through (ssh, a container), and fails
// only when a password is written. So: is there a session bus, and on it
// a Secret Service or a KWallet, running or to be started on demand?
// Asking this starts nothing and asks the user nothing.
static bool keychainOnBus()
{
    const QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface())
        return false;
    QStringList names = bus.interface()->registeredServiceNames().value();
    names += bus.interface()->activatableServiceNames().value();
    for (const char *service : { "org.freedesktop.secrets", "org.kde.kwalletd6", "org.kde.kwalletd5" })
        if (names.contains(QLatin1String(service)))
            return true;
    return false;
}
#endif

bool toKeychainPasswordStore::available(QString *why) const
{
#ifdef TORA_KEYCHAIN_DBUS
    const bool there = QKeychain::isAvailable() && keychainOnBus();
#else
    const bool there = QKeychain::isAvailable();
#endif
    if (why)
        *why = there ? QString() : noKeychain();
    return there;
}

void toKeychainPasswordStore::read(const QString &key, const Done &done)
{
    run(new QKeychain::ReadPasswordJob(m_service), key, done, true);
}

void toKeychainPasswordStore::write(const QString &key, const QString &password, const Done &done)
{
    QKeychain::WritePasswordJob *job = new QKeychain::WritePasswordJob(m_service);
    job->setTextData(password);
    run(job, key, done, false);
}

void toKeychainPasswordStore::remove(const QString &key, const Done &done)
{
    run(new QKeychain::DeletePasswordJob(m_service), key, done, false);
}
