// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/tora_export.h"

#include <QtCore/QString>

/** What the administrator of a machine has decided for everyone who uses
 * TOra on it: values read from a place only an administrator can write
 * to, which no preference of the user overrides.
 *
 *   Windows  HKEY_LOCAL_MACHINE\Software\Policies\TOra (where group
 *            policies write), values of type DWORD or text
 *   Linux    /etc/tora/policy.conf, lines "Name=true"
 *   macOS    /Library/Managed Preferences/io.github.tora-tool.tora.plist
 *            (device management), else
 *            /Library/Preferences/io.github.tora-tool.tora.plist
 *
 * A value counts as set when it is 1, true or yes. A missing file or value
 * is "not set".
 */
namespace toPolicy
{
    /** "DisablePasswordSaving": no password is saved, read from or written
     * to a keychain, exported or imported */
    TORA_EXPORT bool passwordSavingDisabled();

    /** A policy by its name */
    TORA_EXPORT bool isSet(const QString &name);

    /** Where the policies are read from on this system (the first place
     * that exists, or the first of the list) */
    TORA_EXPORT QString source();

    /** For the tests: read the policies from this ini file instead; an
     * empty name goes back to the system's place. Not reachable from
     * outside the program: an environment variable or an option for it
     * would let a user point TOra away from the administrator's file. */
    TORA_EXPORT void readFromForTests(const QString &iniFile);
}
