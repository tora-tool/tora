// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/tora_export.h"

#include <QtCore/QHash>
#include <QtCore/QString>

#include <functional>

/** Where saved passwords are kept: the keychain of the operating system
 * (see docs/KEYCHAIN-PLAN.md). This is the only door to it. There is no
 * other store to fall back on: where no keychain answers, available()
 * says why, and nothing is saved.
 *
 * Every call returns at once and answers later through the function it was
 * given, from the event loop: a keychain may ask the user to unlock it,
 * and the window must not wait for that.
 */
class TORA_EXPORT toPasswordStore
{
    public:
        virtual ~toPasswordStore() = default;

        /** What a call came to */
        struct Outcome
        {
            bool ok = false;
            /** read(): no entry by that name; not an error of the keychain */
            bool missing = false;
            /** read(): the password */
            QString password;
            /** In the keychain's own words, when not ok */
            QString error;
        };
        using Done = std::function<void(const Outcome &)>;

        /** Whether a keychain is there to be used.
         * @param why when not: the reason, in words for the user */
        virtual bool available(QString *why = nullptr) const = 0;

        virtual void read(const QString &key, const Done &done) = 0;
        virtual void write(const QString &key, const QString &password, const Done &done) = 0;
        /** Removing an entry that is not there is ok */
        virtual void remove(const QString &key, const Done &done) = 0;

        /** The name of a login's entry: the login, not its place in the list
         * of saved connections. Holds no secret. */
        static QString key(const QString &provider, const QString &user, const QString &host, int port, const QString &database);

        /** The store of the program: the one given to use(), and until then
         * one that is never available. */
        static toPasswordStore &instance();
        /** Sets the store of the program, which takes it over.
         * @return the one before, now the caller's (nullptr: none was set) */
        static toPasswordStore *use(toPasswordStore *store);
};

/** A store in memory, for the tests: it answers as a keychain does, from
 * the event loop, and can be told to fail. */
class TORA_EXPORT toMemoryPasswordStore : public toPasswordStore
{
    public:
        bool available(QString *why = nullptr) const override;
        void read(const QString &key, const Done &done) override;
        void write(const QString &key, const QString &password, const Done &done) override;
        void remove(const QString &key, const Done &done) override;

        /** What it holds */
        QHash<QString, QString> entries;
        /** Not empty: no keychain, for this reason */
        QString unavailable;
        /** Not empty: every write fails with this */
        QString failWrites;
};
