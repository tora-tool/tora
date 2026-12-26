// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Which Graphviz draws (core/tographviz.h)

#include "core/tographviz.h"

#include <QtCore/QFile>
#include <QtCore/QTemporaryDir>

#include <cstdio>

static int failed = 0;

static void check(const char *what, const QString &got, const QString &wanted)
{
    if (got == wanted)
        return;
    ++failed;
    fprintf(stderr, "%s: got \"%s\", wanted \"%s\"\n", what, qPrintable(got), qPrintable(wanted));
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir temp;
    const QString root = QDir::cleanPath(temp.path());
    const auto folder = [&](const QString &name, bool dot, bool executable = true)
    {
        const QString path = root + '/' + name;
        QDir().mkpath(path);
        if (dot)
        {
#ifdef Q_OS_WIN32
            QFile file(path + "/dot.exe");
#else
            QFile file(path + "/dot");
#endif
            if (!file.open(QIODevice::WriteOnly))
                ++failed;
            file.close();
            if (executable)
                file.setPermissions(file.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeUser);
        }
        return path;
    };
    const QString chosen = folder("chosen place", true), copy = folder("copy", true), system = folder("system", true);
    const QString empty = folder("empty", false);

    check("a folder set in Preferences wins", toGraphviz::folderFor(chosen, copy), chosen);
    check("one without dot gives way", toGraphviz::folderFor(empty, copy), copy);
    check("one that is gone gives way", toGraphviz::folderFor(root + "/gone", copy), copy);
    check("none set", toGraphviz::folderFor(QString(), copy), copy);
    check("nothing anywhere", toGraphviz::folderFor(empty, QString()), QString());
    check("written another way, it is the same folder", toGraphviz::folderFor(root + "/empty/../copy/", system), copy);

    check("the copy goes before the system's", toGraphviz::firstWithDot({ copy, system }), copy);
    check("no copy: the system's", toGraphviz::firstWithDot({ QString(), empty, system }), system);
    check("none", toGraphviz::firstWithDot({ QString(), empty }), QString());
#ifndef Q_OS_WIN32
    check("a dot that cannot be run", toGraphviz::firstWithDot({ folder("data", true, false), system }), system);
#endif
#if defined(Q_OS_WIN32)
    check("the copy's place", toGraphviz::bundledFolder("C:/TOra/bin"), "C:/TOra/graphviz");
#elif defined(Q_OS_MACOS)
    check("the copy's place", toGraphviz::bundledFolder("/Applications/TOra.app/Contents/MacOS"), "/Applications/TOra.app/Contents/Resources/graphviz");
#else
    check("no copy on Linux", toGraphviz::bundledFolder("/usr/bin"), QString());
#endif

    if (!failed)
        printf("graphviz: all right\n");
    return failed ? 1 : 0;
}
