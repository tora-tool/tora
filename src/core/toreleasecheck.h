// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QList>
#include <QtCore/QPair>
#include <QtCore/QString>

/** Help, Check for Updates: what the releases of TOra on GitHub say, read
 * without TOra's settings or network so that a test can ask it. The network
 * is toUpdater's; nothing here downloads or installs anything. */
namespace toReleaseCheck
{
    /** The repository's list of releases, as GitHub's API serves it */
    QString releasesUrl();

    /** Which version is newer: below 0, 0 or above 0 as a is older than,
     *  the same as or newer than b. "v4.0.0-alpha.7", "4.0.0~beta.1",
     *  "v4.0.0-alpha.7-142-g6599b838" (a build after alpha.7 counts as
     *  alpha.7); a release is newer than its alphas, betas and candidates
     *  (alpha < beta < rc), and their numbers count as numbers. */
    int compare(const QString &a, const QString &b);

    /** Whether a version is an alpha, beta or release candidate */
    bool isPrerelease(const QString &version);

    /** The platform a download is for: "windows", "macos" or "linux" */
    QString platform();

    struct Release
    {
        QString version;    // the tag, "v4.0.0-alpha.8"
        QString name;       // its title on GitHub
        QString notes;      // its notes, Markdown
        QString page;       // the release's page
        QList<QPair<QString, QString>> downloads;   // name and address of the files for this platform
    };

    /** The newest release in the list GitHub gave, drafts never, alphas,
     *  betas and candidates only with prereleases; none (an empty version)
     *  if there is none or the answer is not a list of releases.
     *  @param error set to why the answer could not be read */
    Release newest(const QByteArray &json, bool prereleases, const QString &platform, QString *error = nullptr);

    /** The files of a release meant for a platform: on Windows the
     *  installers and the zip (not the symbols), on macOS the app's zip, on
     *  Linux the .deb and .rpm packages */
    bool forPlatform(const QString &file, const QString &platform);

    /** What the check found, as Markdown for the About dialog (shown
     *  without HTML): a newer version with its notes and downloads, or that
     *  this one is the newest */
    QString describe(const Release &release, const QString &running);
}
