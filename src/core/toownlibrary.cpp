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
#include <QtCore/QLibrary>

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

static QStringList &loadedLog()
{
    static QStringList lines;
    return lines;
}

QStringList toLoadOwnLibraries(const QStringList &names, const QString &folder)
{
    QStringList said;
    for (const QString &name : names)
    {
        const QString own = toOwnLibrary(name, folder);
        if (own.isEmpty())
        {
            said << QStringLiteral("%1: not in TOra's folder, not loaded").arg(name);
            continue;
        }
        QLibrary library(own);
        // (it stays loaded for the life of the program: that is the point)
        library.setLoadHints(QLibrary::PreventUnloadHint);
        if (library.load())
            said << QStringLiteral("%1: loaded %2").arg(name, own);
        else
            said << QStringLiteral("%1: %2 could not be loaded: %3").arg(name, own, library.errorString());
    }
    loadedLog() << said;
    return said;
}

QStringList toOwnLibrariesLog()
{
    return loadedLog();
}

QString toLoadedLibraryPath(const QString &name)
{
#ifdef Q_OS_WIN
    const HMODULE module = GetModuleHandleW(reinterpret_cast<LPCWSTR>(name.utf16()));
    if (!module)
        return QString();
    wchar_t path[32768];
    const DWORD length = GetModuleFileNameW(module, path, sizeof(path) / sizeof(path[0]));
    return length ? QDir::toNativeSeparators(QString::fromWCharArray(path, int(length))) : QString();
#else
    Q_UNUSED(name);
    return QString();
#endif
}

void toSafeLibrarySearch()
{
#ifdef Q_OS_WIN
    SetDllDirectoryW(L"");
#endif
}
