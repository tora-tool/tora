// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/topasswordstore.h"

/** The keychain of the operating system, through QtKeychain: a Secret
 * Service provider (GNOME Keyring, KWallet, KeePassXC) on Linux, Credential
 * Manager on Windows, the login keychain on macOS. */
class TORA_EXPORT toKeychainPasswordStore : public toPasswordStore
{
    public:
        /** @param service the name the entries are kept under: "TOra", and
         * another for the tests, which then touch no entry of the user */
        explicit toKeychainPasswordStore(const QString &service = QStringLiteral("TOra"));

        bool available(QString *why = nullptr) const override;
        void read(const QString &key, const Done &done) override;
        void write(const QString &key, const QString &password, const Done &done) override;
        void remove(const QString &key, const Done &done) override;

    private:
        QString m_service;
};
