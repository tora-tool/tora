// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QString>

/*! A library of TOra's own, by full path: \a name in \a folder (TOra's
    own folder, that of the executable, when empty). Empty when it is not
    there, and for a name that holds a folder. A library loaded by its bare
    name is looked for in the current folder and on PATH too, where any file
    of that name would be loaded and run. */
QString toOwnLibrary(const QString &name, const QString &folder = QString());

/*! Windows: the current folder is taken out of the folders searched for a
    library loaded by bare name (by TOra or by a library it loads). Nothing
    elsewhere. Called first thing in main(). */
void toSafeLibrarySearch();
