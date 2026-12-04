// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Checks the SCRAM-SHA-256 verifier TOra makes for PostgreSQL's ALTER ROLE
// ... PASSWORD against one made by Python's hashlib and hmac.
#include "core/topgpassword.h"

#include <iostream>

int main()
{
    int failures = 0;
    const auto check = [&failures](bool ok, const char *what)
    {
        if (!ok)
        {
            std::cout << "FAILED: " << what << "\n";
            ++failures;
        }
    };
    QByteArray salt;
    for (int i = 0; i < 16; ++i)
        salt.append(char(i));
    const QString made = toPgPassword::scramSha256("Tora pass 1", salt);
    check(made == "SCRAM-SHA-256$4096:AAECAwQFBgcICQoLDA0ODw==$+Wxso4kzJTLWBmcoc+B2qm7Oe/UNtRl9R/xeSVtzvNI="
                  ":x25zJoDIuyF3Vc6QuEhdCJPMcT1S0FHmFW+FwhiEhbk=", "the verifier of a known password and salt");
    if (failures)
        std::cout << made.toStdString() << "\n";
    const QString a = toPgPassword::scramSha256("x"), b = toPgPassword::scramSha256("x");
    check(a != b && a.startsWith("SCRAM-SHA-256$4096:"), "a random salt each time");
    check(toPgPassword::hashable("plain ASCII ~!@#"), "ASCII is hashed here");
    check(!toPgPassword::hashable(QString::fromUtf8("pässword")), "other text goes to the server");
    std::cout << (failures ? "failed\n" : "ok\n");
    return failures ? 1 : 0;
}
