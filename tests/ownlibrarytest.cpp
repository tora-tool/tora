// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// toOwnLibrary: a library is taken from TOra's own folder by full path,
// never from the current folder, whatever file of that name lies there.

#include "core/toownlibrary.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QTemporaryDir>

#include <cstdio>

static int failures = 0;

static void check(bool ok, const char *what, const QString &got = QString())
{
    std::printf("%s  %s%s%s\n", ok ? "ok  " : "FAIL", what, got.isEmpty() ? "" : "  - ", qPrintable(got));
    if (!ok)
        ++failures;
}

static void touch(const QString &path)
{
    QFile file(path);
    if (file.open(QIODevice::WriteOnly))
        file.write("not a library");
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    toSafeLibrarySearch();
    QTemporaryDir own, current;
    if (!own.isValid() || !current.isValid())
    {
        std::printf("FAIL  no temporary folders\n");
        return 1;
    }
    // a file of the name in the current folder only: not taken
    touch(current.filePath("libeay32.dll"));
    QDir::setCurrent(current.path());
    check(toOwnLibrary("libeay32.dll", own.path()).isEmpty(), "a library only in the current folder is not taken",
          toOwnLibrary("libeay32.dll", own.path()));
    // in the own folder: taken by its full path there
    touch(own.filePath("libeay32.dll"));
    const QString found = toOwnLibrary("libeay32.dll", own.path());
    check(QFileInfo(found).isAbsolute() && QFileInfo(found).absolutePath() == QFileInfo(own.path()).absoluteFilePath(),
          "a library in TOra's own folder is taken by its full path there", found);
    // names that lead elsewhere are refused
    check(toOwnLibrary("../libeay32.dll", own.path()).isEmpty() && toOwnLibrary("sub/x.dll", own.path()).isEmpty()
          && toOwnLibrary("sub\\x.dll", own.path()).isEmpty() && toOwnLibrary("..", own.path()).isEmpty()
          && toOwnLibrary(QString(), own.path()).isEmpty(),
          "a name with a folder in it is refused");
    // without a folder: the program's own (that of this test)
    touch(QDir(QCoreApplication::applicationDirPath()).filePath("tora-ownlibrary-test.dll"));
    const QString programs = toOwnLibrary("tora-ownlibrary-test.dll");
    QFile::remove(QDir(QCoreApplication::applicationDirPath()).filePath("tora-ownlibrary-test.dll"));
    check(!programs.isEmpty() && QFileInfo(programs).absolutePath() == QFileInfo(QCoreApplication::applicationDirPath()).absoluteFilePath(),
          "with no folder given, the program's own folder", programs);
    QDir::setCurrent(QCoreApplication::applicationDirPath());
    std::printf("%d failed\n", failures);
    return failures ? 1 : 0;
}
