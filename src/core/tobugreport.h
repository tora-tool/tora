// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QString>
#include <QtCore/QUrl>

/** Help, Report a Bug: the address of the bug form of TOra's repository on
 * GitHub, with the fields TOra knows filled in through the address (an issue
 * form takes a value for a field by the field's id). TOra sends nothing
 * itself: the address is handed to the user's browser, where they read what
 * is filled in before anything is submitted. */
namespace toBugReport
{
    /** The fields of .github/ISSUE_TEMPLATE/bug_report.yml that are filled
     *  in; one that is empty is left out */
    QUrl url(const QString &version, const QString &os, const QString &qt, const QString &oracleClient);

    /** The operating system as the form wants it: its name and release,
     *  and the processor ("Fedora Linux 45 (x86_64)") */
    QString operatingSystem();

    /** The version of the Oracle client in this library, as the client
     *  itself says it (OCIClientVersion): "23.26.0.0.0". For the library
     *  TOra has loaded already; empty when it cannot be asked */
    QString oracleClientVersion(const QString &libraryPath);
}
