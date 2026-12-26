// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QString>
#include <QtCore/QStringList>

/** Where Graphviz's dot is taken from, which lays out the Query Model and the
 * diagrams:
 *
 *  1. the folder set in Preferences, when there is a dot in it
 *  2. the copy inside TOra (the Windows and macOS packages carry one)
 *  3. where the system's installers put it
 *
 * The copy goes before the system's, so that a package draws with what it was
 * tested with; another Graphviz is the user's choice in Preferences.
 */
namespace toGraphviz
{
    inline bool hasDot(const QString &folder)
    {
        if (folder.isEmpty())
            return false;
#ifdef Q_OS_WIN32
        const QFileInfo dot(QDir(folder), "dot.exe");
#else
        const QFileInfo dot(QDir(folder), "dot");
#endif
        return dot.isFile() && dot.isExecutable();
    }

    /** The folder the packages put the copy in (utils/mac/graphviz.sh, utils/windows/graphviz.ps1),
     * empty on Linux, whose packages depend on the distribution's Graphviz.
     */
    inline QString bundledFolder(const QString &program = QCoreApplication::applicationDirPath())
    {
#if defined(Q_OS_WIN32)
        return QDir::cleanPath(program + "/../graphviz");
#elif defined(Q_OS_MACOS)
        return QDir::cleanPath(program + "/../Resources/graphviz");
#else
        Q_UNUSED(program);
        return QString();
#endif
    }

    inline QStringList systemFolders()
    {
        QStringList result;
#if defined(Q_OS_WIN32)
        for (const QString &root : { qEnvironmentVariable("ProgramFiles"), qEnvironmentVariable("ProgramFiles(x86)") })
            if (!root.isEmpty())
                result << root + "/Graphviz/bin" << root + "/Graphviz 2.38/bin";
        // the installers of TOra 3 carried it here
        result << QCoreApplication::applicationDirPath() + "/Graphviz2.38/bin";
#elif defined(Q_OS_MACOS)
        // Homebrew (Apple silicon, Intel) and MacPorts: an application started
        // from the Finder has none of them on its PATH
        result << "/opt/homebrew/bin" << "/usr/local/bin" << "/opt/local/bin" << "/usr/bin";
#else
        result << "/usr/bin";
#endif
        return result;
    }

    /** The first of the folders with a dot in it, else empty. */
    inline QString firstWithDot(const QStringList &folders)
    {
        for (const QString &folder : folders)
            if (hasDot(folder))
                return QDir::cleanPath(folder);
        return QString();
    }

    /** What is used while Preferences names no folder. */
    inline QString standardFolder()
    {
        return firstWithDot(QStringList(bundledFolder()) + systemFolders());
    }

    /** The folder to use, given the one set in Preferences: one that has no dot
     * (any more) does not take the drawings away.
     */
    inline QString folderFor(const QString &chosen, const QString &standard = standardFolder())
    {
        return hasDot(chosen) ? QDir::cleanPath(chosen) : standard;
    }
}
