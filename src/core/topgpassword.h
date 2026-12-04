// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QString>

/** A password for PostgreSQL's CREATE ROLE and ALTER ROLE ... PASSWORD,
 * made into the server's SCRAM-SHA-256 verifier on this side, as psql's
 * \password does, so that the password itself is never sent, nor written to
 * the server's statement log. */
namespace toPgPassword
{
    /** Whether the verifier can be made here: the password is ASCII. The
     * server prepares other text with SASLprep first (NFKC and more), which
     * TOra does not do; such a password goes to the server as text. */
    bool hashable(const QString &password);

    /** "SCRAM-SHA-256$<iterations>:<salt>$<StoredKey>:<ServerKey>" */
    QString scramSha256(const QString &password, const QByteArray &salt, int iterations = 4096);

    /** The same with a random salt of 16 bytes */
    QString scramSha256(const QString &password);
}
