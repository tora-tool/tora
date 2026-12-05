// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The address Help, Report a Bug opens.

#include "core/tobugreport.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QUrlQuery>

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

    const QUrl url = toBugReport::url("4.0.0-alpha.4+12", "Fedora Linux 45 (x86_64)", "6.11.2", "23.26 & more");
    const QUrlQuery query(url);
    check(url.scheme() == "https" && url.host() == "github.com" && url.path() == "/tora-tool/tora/issues/new",
          "the form of TOra's repository: " + url.toString());
    check(query.queryItemValue("template") == "bug_report.yml", "the bug form");
    check(query.queryItemValue("version", QUrl::FullyDecoded) == "4.0.0-alpha.4+12", "the version, its + kept: " + url.toString(QUrl::FullyEncoded));
    check(query.queryItemValue("os", QUrl::FullyDecoded) == "Fedora Linux 45 (x86_64)", "the operating system");
    check(query.queryItemValue("qt", QUrl::FullyDecoded) == "6.11.2", "Qt");
    check(query.queryItemValue("client", QUrl::FullyDecoded) == "23.26 & more", "the client, its & kept as text");
    check(query.queryItems().size() == 5, "nothing else is in the address");
    // as it goes to the browser: no raw space, + or & inside a value
    const QString sent = QString::fromLatin1(url.toEncoded());
    check(!sent.contains(' ') && sent.contains("version=4.0.0-alpha.4%2B12") && sent.contains("client=23.26%20%26%20more"),
          "encoded for the browser: " + sent);

    const QUrlQuery bare(toBugReport::url("4.0.0", "", "  ", QString()));
    check(bare.queryItems().size() == 2 && bare.hasQueryItem("version"), "a field TOra does not know is left out");
    check(!toBugReport::operatingSystem().trimmed().isEmpty(), "the operating system has a name");
    check(toBugReport::oracleClientVersion(QString()).isEmpty() && toBugReport::oracleClientVersion("/no/such/libclntsh.so").isEmpty(),
          "no client, no version");

    printf("%s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
