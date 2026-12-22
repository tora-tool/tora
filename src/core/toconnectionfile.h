// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/tora_export.h"

#include <QtCore/QByteArray>
#include <QtCore/QList>
#include <QtCore/QString>
#include <QtCore/QStringList>

/** The file saved connections are exported to and imported from.
 *
 * One JSON document:
 *
 *   { "format": "tora-connections", "version": 1,
 *     "connections": [ { "provider", "host", "port", "database", "user",
 *                        "schema", "color", "options": [..] }, .. ],
 *     "passwords": { "kdf": "PBKDF2-HMAC-SHA256", "rounds", "salt",
 *                    "check", "cipher": "AES-256-GCM", "nonce", "tag",
 *                    "data" } }
 *
 * Without a primary password there is no "passwords" member and the file
 * holds no password in any form. With one, the passwords (a JSON list in
 * the order of the connections) are encrypted with AES-256-GCM under a key
 * made from the primary password by PBKDF2-HMAC-SHA-256 with a salt of the
 * file's own. The list of connections stays readable and is covered by the
 * tag: a host changed in the file is noticed when the passwords are opened.
 * "check" tells a wrong primary password from a changed file.
 */
namespace toConnectionFile
{
    struct Entry
    {
        QString provider, host, database, username, schema, color, name;
        int port = 0;
        QStringList options;
        /** Only when the file was written or opened with a primary password */
        QString password;
    };

    enum class Read
    {
        Ok,
        NotThisFormat,    // not a file of connections
        NewerVersion,     // written by a later TOra
        WrongPassword,    // the primary password is not the one it was written with
        Changed           // the file was changed or damaged after it was written
    };

    /** The file's text. With an empty primary password no password is
     * written, whatever the entries hold. An empty result is a failure of
     * the cryptography library, named in error. */
    TORA_EXPORT QByteArray write(const QList<Entry> &entries, const QString &primaryPassword, QString *error = nullptr);

    /** The connections of a file, without passwords; hasPasswords says
     * whether it holds any (then open() gives them). */
    TORA_EXPORT Read read(const QByteArray &file, QList<Entry> *entries, bool *hasPasswords);

    /** The connections with their passwords. */
    TORA_EXPORT Read open(const QByteArray &file, const QString &primaryPassword, QList<Entry> *entries);

    /** The rounds of PBKDF2 a new file is written with */
    inline constexpr int Rounds = 600000;
}
