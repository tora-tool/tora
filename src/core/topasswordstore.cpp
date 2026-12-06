// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/topasswordstore.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QTimer>

#include <memory>

namespace
{
    // The store before any is set: no keychain
    class NoStore : public toPasswordStore
    {
        public:
            bool available(QString *why) const override
            {
                if (why)
                    *why = QCoreApplication::translate("toPasswordStore", "No keychain is set up in this program.");
                return false;
            }
            void read(const QString &, const Done &done) override { fail(done); }
            void write(const QString &, const QString &, const Done &done) override { fail(done); }
            void remove(const QString &, const Done &done) override { fail(done); }

        private:
            void fail(const Done &done)
            {
                Outcome outcome;
                available(&outcome.error);
                later(done, outcome);
            }

        public:
            static void later(const Done &done, const Outcome &outcome)
            {
                if (done)
                    QTimer::singleShot(0, qApp, [done, outcome]() { done(outcome); });
            }
    };

    std::unique_ptr<toPasswordStore> &current()
    {
        static std::unique_ptr<toPasswordStore> store;
        return store;
    }
}

QString toPasswordStore::key(const QString &provider, const QString &user, const QString &host, int port, const QString &database)
{
    return QString("%1:%2@%3:%4/%5").arg(provider, user, host).arg(port).arg(database);
}

toPasswordStore &toPasswordStore::instance()
{
    static NoStore none;
    return current() ? *current() : none;
}

toPasswordStore *toPasswordStore::use(toPasswordStore *store)
{
    toPasswordStore *before = current().release();
    current().reset(store);
    return before;
}

bool toMemoryPasswordStore::available(QString *why) const
{
    if (why)
        *why = unavailable;
    return unavailable.isEmpty();
}

void toMemoryPasswordStore::read(const QString &key, const Done &done)
{
    Outcome outcome;
    if (!unavailable.isEmpty())
        outcome.error = unavailable;
    else if (!entries.contains(key))
        outcome.missing = true;
    else
    {
        outcome.ok = true;
        outcome.password = entries.value(key);
    }
    NoStore::later(done, outcome);
}

void toMemoryPasswordStore::write(const QString &key, const QString &password, const Done &done)
{
    Outcome outcome;
    if (!unavailable.isEmpty())
        outcome.error = unavailable;
    else if (!failWrites.isEmpty())
        outcome.error = failWrites;
    else
    {
        entries.insert(key, password);
        outcome.ok = true;
    }
    NoStore::later(done, outcome);
}

void toMemoryPasswordStore::remove(const QString &key, const Done &done)
{
    Outcome outcome;
    if (!unavailable.isEmpty())
        outcome.error = unavailable;
    else
    {
        entries.remove(key);
        outcome.ok = true;
    }
    NoStore::later(done, outcome);
}
