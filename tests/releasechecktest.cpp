// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Help, Check for Updates: which version is newer, and which release of
// GitHub's list is the newest, without the network.

#include "core/toreleasecheck.h"

#include <QtCore/QCoreApplication>

#include <cstdio>

static int failures = 0;

static void check(bool ok, const QString &what)
{
    if (!ok)
    {
        ++failures;
        printf("FAIL %s\n", qPrintable(what));
    }
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    using namespace toReleaseCheck;

    // the order of versions
    check(compare("v4.0.0-alpha.8", "v4.0.0-alpha.7") > 0, "alpha.8 after alpha.7");
    check(compare("v4.0.0-alpha.10", "v4.0.0-alpha.9") > 0, "alpha.10 after alpha.9: numbers, not text");
    check(compare("v4.0.0-beta.1", "v4.0.0-alpha.12") > 0, "a beta after the alphas");
    check(compare("v4.0.0-rc.1", "v4.0.0-beta.3") > 0, "a candidate after the betas");
    check(compare("v4.0.0", "v4.0.0-rc.2") > 0, "the release after its candidates");
    check(compare("v4.0.1-alpha.1", "v4.0.0") > 0, "the next version's alpha after a release");
    check(compare("v4.1.0", "v4.0.9") > 0, "minor before patch");
    check(compare("v4.0.0-alpha.7", "v4.0.0-alpha.7-142-g6599b838") == 0, "a build after a tag counts as the tag");
    check(compare("4.0.0~beta.1", "v4.0.0-beta.1") == 0, "a package's ~ and a tag's - are the same version");
    check(compare("v4.0.0-alpha.7", "v4.0.0-alpha.8") < 0, "older is older");
    check(isPrerelease("v4.0.0-alpha.7-142-g6599b838") && isPrerelease("v4.0.0-rc.1") && !isPrerelease("v4.0.0"),
          "alphas and candidates are test versions, a release is not");

    // the files for each system
    check(forPlatform("TOra-4.0.0-alpha.7-windows-x64.msi", "windows") && forPlatform("TOra-4.0.0-alpha.7-windows-x64-user.msi", "windows")
          && forPlatform("TOra-4.0.0-alpha.7-windows-x64.zip", "windows") && !forPlatform("TOra-4.0.0-alpha.7-windows-x64-symbols.zip", "windows")
          && !forPlatform("tora_4.0.0.alpha.7-1_amd64.deb", "windows"), "Windows: the installers and the zip, not the symbols");
    check(forPlatform("TOra-4.0.0-alpha.7-macos-arm64.zip", "macos") && !forPlatform("TOra-4.0.0-alpha.7-windows-x64.zip", "macos"),
          "macOS: the app's zip");
    check(forPlatform("tora_4.0.0.alpha.7-1_amd64.deb", "linux") && forPlatform("tora-4.0.0-0.alpha7.fc45.x86_64.rpm", "linux")
          && !forPlatform("SHA256SUMS", "linux"), "Linux: the packages");

    // GitHub's list, newest first as it gives it, but not trusted to be in order
    const QByteArray list = R"([
      {"tag_name": "v4.0.0-alpha.9", "draft": true, "prerelease": true, "name": "draft", "html_url": "d", "assets": []},
      {"tag_name": "v4.0.0-alpha.7", "draft": false, "prerelease": true, "name": "TOra 4.0.0-alpha.7", "body": "seven",
       "html_url": "https://github.com/tora-tool/tora/releases/tag/v4.0.0-alpha.7", "assets": []},
      {"tag_name": "v4.0.0-alpha.8", "draft": false, "prerelease": true, "name": "TOra 4.0.0-alpha.8", "body": "## New\n- eight",
       "html_url": "https://github.com/tora-tool/tora/releases/tag/v4.0.0-alpha.8",
       "assets": [{"name": "TOra-4.0.0-alpha.8-windows-x64.msi", "browser_download_url": "https://x/a.msi"},
                  {"name": "TOra-4.0.0-alpha.8-windows-x64-symbols.zip", "browser_download_url": "https://x/s.zip"},
                  {"name": "tora_4.0.0.alpha.8-1_amd64.deb", "browser_download_url": "https://x/a.deb"}]},
      {"tag_name": "v3.2.0", "draft": false, "prerelease": false, "name": "TOra 3.2", "body": "old",
       "html_url": "https://github.com/tora-tool/tora/releases/tag/v3.2.0", "assets": []}
    ])";
    QString error;
    const Release newer = newest(list, true, "windows", &error);
    check(error.isEmpty() && newer.version == "v4.0.0-alpha.8", "with test versions: the newest, never a draft (" + newer.version + ")");
    check(newer.downloads.size() == 1 && newer.downloads.first().second == "https://x/a.msi", "its downloads for this system only");
    const Release releasesOnly = newest(list, false, "windows");
    check(releasesOnly.version == "v3.2.0", "without test versions: the newest release (" + releasesOnly.version + ")");

    const QString told = describe(newer, "v4.0.0-alpha.7-142-g6599b838");
    check(told.contains("v4.0.0-alpha.8") && told.contains("https://github.com/tora-tool/tora/releases/tag/v4.0.0-alpha.8")
          && told.contains("[TOra-4.0.0-alpha.8-windows-x64.msi](https://x/a.msi)") && told.contains("- eight"),
          "a newer version is told with its page, downloads and notes");
    check(describe(newer, "v4.0.0-alpha.8").startsWith("This is the newest"), "the same version is the newest");
    check(describe(releasesOnly, "v4.0.0-alpha.7").startsWith("This is the newest"), "an older release is not offered");

    // what is not a list of releases
    QString limit;
    check(newest(R"({"message": "API rate limit exceeded"})", true, "linux", &limit).version.isEmpty() && limit.contains("rate limit"),
          "GitHub's own message is passed on");
    QString garbage;
    check(newest("<html>proxy login</html>", true, "linux", &garbage).version.isEmpty() && !garbage.isEmpty(),
          "an answer that is not GitHub's says so");

    printf(failures ? "releasecheck: failed\n" : "releasecheck: ok\n");
    return failures ? 1 : 0;
}
