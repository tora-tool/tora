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
#include <QtCore/QFileInfo>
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
    {
        // TOra's own: loaded by full path from the folder given, and found
        // in the process there; one that is not in the folder is said and
        // not looked for elsewhere (the current folder holds one of the name)
        QTemporaryDir own, elsewhere;
        QFile::copy(real, own.filePath("toraownone.dll"));
        QFile::copy(real, elsewhere.filePath("toraowntwo.dll"));
        QDir::setCurrent(elsewhere.path());
        const QStringList said = toLoadOwnLibraries({ "toraownone.dll", "toraowntwo.dll" }, own.path());
        QDir::setCurrent(QCoreApplication::applicationDirPath());
        const QString where = toLoadedLibraryPath("toraownone.dll");
        check(said.size() == 2 && said.value(0).contains(": loaded ") && said.value(1).contains("not in TOra's folder")
              && where.startsWith(QDir::toNativeSeparators(QFileInfo(own.path()).absoluteFilePath()), Qt::CaseInsensitive)
              && toLoadedLibraryPath("toraowntwo.dll").isEmpty() && toOwnLibrariesLog() == said,
              "a library of TOra's own is loaded from its folder by full path; one missing there is not loaded from elsewhere",
              said.join(" / ") + " ; in the process: " + where);
    }
#else
    // nothing is changed elsewhere: the call is there and does nothing
    toSafeLibrarySearch();
    check(toLoadedLibraryPath("libc.so.6").isEmpty(), "not Windows: the search for libraries is left as it is");
#endif
    {
        // the lookup itself, everywhere: only the folder given, never a name with a folder in it
        QTemporaryDir own;
        QFile file(own.filePath("libcrypto-3-x64.dll"));
        if (file.open(QIODevice::WriteOnly))
            file.write("not a library");
        file.close();
        const QString found = toOwnLibrary("libcrypto-3-x64.dll", own.path());
        check(QFileInfo(found).isAbsolute() && QFileInfo(found).absolutePath() == QFileInfo(own.path()).absoluteFilePath(),
              "a library in TOra's own folder is taken by its full path there", found);
        check(toOwnLibrary("libssl-3-x64.dll", own.path()).isEmpty(), "one that is not there is not taken");
        check(toOwnLibrary("../libcrypto-3-x64.dll", own.path()).isEmpty() && toOwnLibrary("sub/x.dll", own.path()).isEmpty()
              && toOwnLibrary("sub\\x.dll", own.path()).isEmpty() && toOwnLibrary("..", own.path()).isEmpty()
              && toOwnLibrary(QString(), own.path()).isEmpty(),
              "a name with a folder in it is refused");
    }
    std::printf("%d failed\n", failures);
    return failures ? 1 : 0;
}
