// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toownlibrary.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>

#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

QString toOwnLibrary(const QString &name, const QString &folder)
{
    if (name.isEmpty() || name.contains('/') || name.contains('\\') || name == "." || name == "..")
        return QString();
    const QString own = folder.isEmpty() ? QCoreApplication::applicationDirPath() : folder;
    if (own.isEmpty())
        return QString();
    const QFileInfo file(QDir(own), name);
    return file.isFile() ? QDir::toNativeSeparators(file.absoluteFilePath()) : QString();
}

void toSafeLibrarySearch()
{
#ifdef Q_OS_WIN
    SetDllDirectoryW(L"");
#endif
}
