// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QString>

/*! Windows: the current folder is taken out of the folders searched for a
    library loaded by bare name (by TOra or by a library it loads), where any
    file of that name would be loaded and run. Nothing elsewhere. Called
    first thing in main(). */
void toSafeLibrarySearch();
