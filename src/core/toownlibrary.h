// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QString>
#include <QtCore/QStringList>

/*! A library of TOra's own, by full path: \a name in \a folder (TOra's
    own folder, that of the executable, when empty). Empty when it is not
    there, and for a name that holds a folder. A library loaded by its bare
    name is looked for in the current folder and on PATH too, where any file
    of that name would be loaded and run. */
QString toOwnLibrary(const QString &name, const QString &folder = QString());

/*! Loads each of \a names from TOra's own folder by its full path, and
    says for each what happened ("loaded <path>", "not in TOra's folder",
    "could not be loaded: ..."). A library that is not there is left out:
    never looked for elsewhere. The lines are kept for toOwnLibrariesLog(). */
QStringList toLoadOwnLibraries(const QStringList &names, const QString &folder = QString());

/*! What toLoadOwnLibraries() said, for the log and for a report. */
QStringList toOwnLibrariesLog();

/*! Windows: the full path of the library of that name which is loaded in
    this process, empty when none is. Empty elsewhere. */
QString toLoadedLibraryPath(const QString &name);

/*! Windows: the current folder is taken out of the folders searched for a
    library loaded by bare name (by TOra or by a library it loads), where any
    file of that name would be loaded and run. Nothing elsewhere. Called
    first thing in main(). */
void toSafeLibrarySearch();
