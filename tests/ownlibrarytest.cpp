// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// toSafeLibrarySearch: on Windows the current folder is not among the
// folders a library is looked for in by its bare name.

#include "core/toownlibrary.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QLibrary>
#include <QtCore/QTemporaryDir>

#include <cstdio>

static int failures = 0;

static void check(bool ok, const char *what, const QString &got = QString())
{
    std::printf("%s  %s%s%s\n", ok ? "ok  " : "FAIL", what, got.isEmpty() ? "" : "  - ", qPrintable(got));
    if (!ok)
        ++failures;
}

// A library that is in the current folder only, asked for by its bare name:
// Windows loads it, and after toSafeLibrarySearch() it does not. Two names,
// since a library once loaded is found again by its name wherever it is.
int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
#ifdef Q_OS_WIN
    QTemporaryDir current;
    // a real library under names nothing else has: a copy of one of Windows' own
    const QString real = QDir(QString::fromLocal8Bit(qgetenv("SystemRoot"))).filePath("System32/version.dll");
    const bool planted = current.isValid() && QFile::copy(real, current.filePath("toraplantedone.dll"))
                         && QFile::copy(real, current.filePath("toraplantedtwo.dll"));
    check(planted, "two libraries are put into a folder of the test's own", real);
    QDir::setCurrent(current.path());
    {
        QLibrary before("toraplantedone.dll");
        const bool loaded = before.load();
        check(loaded, "before: a library in the current folder is loaded by its bare name", before.errorString());
        if (loaded)
            before.unload();
    }
    toSafeLibrarySearch();
    {
        QLibrary after("toraplantedtwo.dll");
        const bool loaded = after.load();
        check(!loaded, "after toSafeLibrarySearch: a library in the current folder is not loaded by its bare name");
        if (loaded)
            after.unload();
    }
    {
        // by its full path it is still loaded: only the search changed
        QLibrary full(current.filePath("toraplantedtwo.dll"));
        const bool loaded = full.load();
        check(loaded, "by its full path the same library is loaded", full.errorString());
        if (loaded)
            full.unload();
    }
    QDir::setCurrent(QCoreApplication::applicationDirPath());
#else
    // nothing is changed elsewhere: the call is there and does nothing
    toSafeLibrarySearch();
    check(true, "not Windows: the search for libraries is left as it is");
#endif
    std::printf("%d failed\n", failures);
    return failures ? 1 : 0;
}
