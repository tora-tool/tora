
/* BEGIN_COMMON_COPYRIGHT_HEADER
 *
 * TOra - An Oracle Toolkit for DBA's and developers
 *
 * Shared/mixed copyright is held throughout files in this product
 *
 * Portions Copyright (C) 2000-2001 Underscore AB
 * Portions Copyright (C) 2003-2005 Quest Software, Inc.
 * Portions Copyright (C) 2004-2013 Numerous Other Contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation;  only version 2 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.txt.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#include "core/totoolbarlabels.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QHash>
#include <QtCore/QStringList>

namespace
{
    struct Label
    {
        const char *icon;
        const char *words;
    };

    // One or two words for every icon of the set (tests/toolbarlabelstest.cpp checks that).
    const Label Labels[] =
    {
        { "add", QT_TRANSLATE_NOOP("toToolbarLabels", "Add") },
        { "addfile", QT_TRANSLATE_NOOP("toToolbarLabels", "Add file") },
        { "addindex", QT_TRANSLATE_NOOP("toToolbarLabels", "Add index") },
        { "addproject", QT_TRANSLATE_NOOP("toToolbarLabels", "Add project") },
        { "addrecord", QT_TRANSLATE_NOOP("toToolbarLabels", "Add row") },
        { "addrole", QT_TRANSLATE_NOOP("toToolbarLabels", "Add role") },
        { "addrollback", QT_TRANSLATE_NOOP("toToolbarLabels", "Add segment") },
        { "addtablespace", QT_TRANSLATE_NOOP("toToolbarLabels", "Add tablespace") },
        { "addtable", QT_TRANSLATE_NOOP("toToolbarLabels", "Add table") },
        { "addtemplate", QT_TRANSLATE_NOOP("toToolbarLabels", "Add template") },
        { "adduser", QT_TRANSLATE_NOOP("toToolbarLabels", "Add user") },
        { "addwatch", QT_TRANSLATE_NOOP("toToolbarLabels", "Add watch") },
        { "alias", QT_TRANSLATE_NOOP("toToolbarLabels", "Alias") },
        { "argument", QT_TRANSLATE_NOOP("toToolbarLabels", "Argument") },
        { "awrtool", QT_TRANSLATE_NOOP("toToolbarLabels", "AWR Report") },
        { "axis", QT_TRANSLATE_NOOP("toToolbarLabels", "Axes") },
        { "background", QT_TRANSLATE_NOOP("toToolbarLabels", "Background") },
        { "breakpoint", QT_TRANSLATE_NOOP("toToolbarLabels", "Breakpoint") },
        { "canceledit", QT_TRANSLATE_NOOP("toToolbarLabels", "Cancel") },
        { "changeconnect", QT_TRANSLATE_NOOP("toToolbarLabels", "Connection") },
        { "changewatch", QT_TRANSLATE_NOOP("toToolbarLabels", "Change watch") },
        { "chart", QT_TRANSLATE_NOOP("toToolbarLabels", "Chart") },
        { "checkcode", QT_TRANSLATE_NOOP("toToolbarLabels", "Check") },
        { "clock", QT_TRANSLATE_NOOP("toToolbarLabels", "Timing on") },
        { "close", QT_TRANSLATE_NOOP("toToolbarLabels", "Close") },
        { "coalesce", QT_TRANSLATE_NOOP("toToolbarLabels", "Coalesce") },
        { "column", QT_TRANSLATE_NOOP("toToolbarLabels", "Column") },
        { "commit", QT_TRANSLATE_NOOP("toToolbarLabels", "Apply") },
        { "compile", QT_TRANSLATE_NOOP("toToolbarLabels", "Compile") },
        { "compilewarning", QT_TRANSLATE_NOOP("toToolbarLabels", "With warnings") },
        { "connections", QT_TRANSLATE_NOOP("toToolbarLabels", "Connections") },
        { "connect", QT_TRANSLATE_NOOP("toToolbarLabels", "Connect") },
        { "copy", QT_TRANSLATE_NOOP("toToolbarLabels", "Copy") },
        { "copyuser", QT_TRANSLATE_NOOP("toToolbarLabels", "Copy user") },
        { "cut", QT_TRANSLATE_NOOP("toToolbarLabels", "Cut") },
        { "database", QT_TRANSLATE_NOOP("toToolbarLabels", "Database") },
        { "deindent", QT_TRANSLATE_NOOP("toToolbarLabels", "Unindent") },
        { "delwatch", QT_TRANSLATE_NOOP("toToolbarLabels", "Delete watch") },
        { "describe", QT_TRANSLATE_NOOP("toToolbarLabels", "Describe") },
        { "directory", QT_TRANSLATE_NOOP("toToolbarLabels", "Directory") },
        { "disbreakpoint", QT_TRANSLATE_NOOP("toToolbarLabels", "Disable") },
        { "disconnect", QT_TRANSLATE_NOOP("toToolbarLabels", "Disconnect") },
        { "down", QT_TRANSLATE_NOOP("toToolbarLabels", "Down") },
        { "droptablespace", QT_TRANSLATE_NOOP("toToolbarLabels", "Drop tablespace") },
        { "duplicaterecord", QT_TRANSLATE_NOOP("toToolbarLabels", "Duplicate") },
        { "enablebreak", QT_TRANSLATE_NOOP("toToolbarLabels", "Enable") },
        { "eraselog", QT_TRANSLATE_NOOP("toToolbarLabels", "Clear") },
        { "erschema", QT_TRANSLATE_NOOP("toToolbarLabels", "ER Schema") },
        { "executeall", QT_TRANSLATE_NOOP("toToolbarLabels", "Run script") },
        { "executestep", QT_TRANSLATE_NOOP("toToolbarLabels", "Step") },
        { "execute", QT_TRANSLATE_NOOP("toToolbarLabels", "Execute") },
        { "explainplan", QT_TRANSLATE_NOOP("toToolbarLabels", "Explain plan") },
        { "fileopen", QT_TRANSLATE_NOOP("toToolbarLabels", "Open") },
        { "filesave", QT_TRANSLATE_NOOP("toToolbarLabels", "Save") },
        { "filter", QT_TRANSLATE_NOOP("toToolbarLabels", "Filter") },
        { "findnext", QT_TRANSLATE_NOOP("toToolbarLabels", "Find next") },
        { "findprevious", QT_TRANSLATE_NOOP("toToolbarLabels", "Find previous") },
        { "forward", QT_TRANSLATE_NOOP("toToolbarLabels", "Last") },
        { "functioninvalid", QT_TRANSLATE_NOOP("toToolbarLabels", "Invalid function") },
        { "function", QT_TRANSLATE_NOOP("toToolbarLabels", "Function") },
        { "grid", QT_TRANSLATE_NOOP("toToolbarLabels", "Grid") },
        { "indent", QT_TRANSLATE_NOOP("toToolbarLabels", "Indent") },
        { "index", QT_TRANSLATE_NOOP("toToolbarLabels", "Index") },
        { "insertsaved", QT_TRANSLATE_NOOP("toToolbarLabels", "Insert saved") },
        { "kill", QT_TRANSLATE_NOOP("toToolbarLabels", "Kill") },
        { "legend", QT_TRANSLATE_NOOP("toToolbarLabels", "Legend") },
        { "lockconnection", QT_TRANSLATE_NOOP("toToolbarLabels", "Lock connection") },
        { "logging", QT_TRANSLATE_NOOP("toToolbarLabels", "Logging") },
        { "minus", QT_TRANSLATE_NOOP("toToolbarLabels", "Remove") },
        { "modconstraint", QT_TRANSLATE_NOOP("toToolbarLabels", "Constraints") },
        { "modfile", QT_TRANSLATE_NOOP("toToolbarLabels", "Modify file") },
        { "modindex", QT_TRANSLATE_NOOP("toToolbarLabels", "Modify index") },
        { "modtablespace", QT_TRANSLATE_NOOP("toToolbarLabels", "Modify tablespace") },
        { "modtable", QT_TRANSLATE_NOOP("toToolbarLabels", "Modify table") },
        { "movefile", QT_TRANSLATE_NOOP("toToolbarLabels", "Move file") },
        { "new", QT_TRANSLATE_NOOP("toToolbarLabels", "New") },
        { "nextbug", QT_TRANSLATE_NOOP("toToolbarLabels", "Next error") },
        { "next", QT_TRANSLATE_NOOP("toToolbarLabels", "Next") },
        { "noclock", QT_TRANSLATE_NOOP("toToolbarLabels", "Timing off") },
        { "nofilter", QT_TRANSLATE_NOOP("toToolbarLabels", "No filter") },
        { "offline", QT_TRANSLATE_NOOP("toToolbarLabels", "Offline") },
        { "online", QT_TRANSLATE_NOOP("toToolbarLabels", "Online") },
        { "outline", QT_TRANSLATE_NOOP("toToolbarLabels", "Outline") },
        { "packageinvalid", QT_TRANSLATE_NOOP("toToolbarLabels", "Invalid package") },
        { "package", QT_TRANSLATE_NOOP("toToolbarLabels", "Package") },
        { "paste", QT_TRANSLATE_NOOP("toToolbarLabels", "Paste") },
        { "prevbug", QT_TRANSLATE_NOOP("toToolbarLabels", "Previous error") },
        { "previous", QT_TRANSLATE_NOOP("toToolbarLabels", "Previous") },
        { "print", QT_TRANSLATE_NOOP("toToolbarLabels", "Print") },
        { "procedureinvalid", QT_TRANSLATE_NOOP("toToolbarLabels", "Invalid procedure") },
        { "procedure", QT_TRANSLATE_NOOP("toToolbarLabels", "Procedure") },
        { "querymodel", QT_TRANSLATE_NOOP("toToolbarLabels", "Query model") },
        { "readtablespace", QT_TRANSLATE_NOOP("toToolbarLabels", "Read only") },
        { "recall", QT_TRANSLATE_NOOP("toToolbarLabels", "Recall") },
        { "redo", QT_TRANSLATE_NOOP("toToolbarLabels", "Redo") },
        { "refresh", QT_TRANSLATE_NOOP("toToolbarLabels", "Refresh") },
        { "replaceall", QT_TRANSLATE_NOOP("toToolbarLabels", "Replace all") },
        { "replacenext", QT_TRANSLATE_NOOP("toToolbarLabels", "Replace") },
        { "returnfrom", QT_TRANSLATE_NOOP("toToolbarLabels", "Step out") },
        { "return", QT_TRANSLATE_NOOP("toToolbarLabels", "Return") },
        { "rewind", QT_TRANSLATE_NOOP("toToolbarLabels", "First") },
        { "rollback", QT_TRANSLATE_NOOP("toToolbarLabels", "Rollback") },
        { "savelast", QT_TRANSLATE_NOOP("toToolbarLabels", "Save SQL") },
        { "saverecord", QT_TRANSLATE_NOOP("toToolbarLabels", "Save") },
        { "scansource", QT_TRANSLATE_NOOP("toToolbarLabels", "Scan source") },
        { "scheduler", QT_TRANSLATE_NOOP("toToolbarLabels", "Scheduler") },
        { "schema", QT_TRANSLATE_NOOP("toToolbarLabels", "Schema") },
        { "search", QT_TRANSLATE_NOOP("toToolbarLabels", "Find") },
        { "sequence", QT_TRANSLATE_NOOP("toToolbarLabels", "Sequence") },
        { "shrink", QT_TRANSLATE_NOOP("toToolbarLabels", "Shrink") },
        { "single", QT_TRANSLATE_NOOP("toToolbarLabels", "Form view") },
        { "sqlid", QT_TRANSLATE_NOOP("toToolbarLabels", "SQL ID") },
        { "sql", QT_TRANSLATE_NOOP("toToolbarLabels", "Show SQL") },
        { "stepinto", QT_TRANSLATE_NOOP("toToolbarLabels", "Step into") },
        { "stepover", QT_TRANSLATE_NOOP("toToolbarLabels", "Step over") },
        { "stop", QT_TRANSLATE_NOOP("toToolbarLabels", "Stop") },
        { "storageextents", QT_TRANSLATE_NOOP("toToolbarLabels", "Extents") },
        { "synonym", QT_TRANSLATE_NOOP("toToolbarLabels", "Synonym") },
        { "table", QT_TRANSLATE_NOOP("toToolbarLabels", "Table") },
        { "toalert", QT_TRANSLATE_NOOP("toToolbarLabels", "Alerts") },
        { "toanalyze", QT_TRANSLATE_NOOP("toToolbarLabels", "Statistics") },
        { "tobackup", QT_TRANSLATE_NOOP("toToolbarLabels", "Backup") },
        { "tobrowser", QT_TRANSLATE_NOOP("toToolbarLabels", "Schema Browser") },
        { "tocurrent", QT_TRANSLATE_NOOP("toToolbarLabels", "Current Session") },
        { "todebug", QT_TRANSLATE_NOOP("toToolbarLabels", "Debug") },
        { "togglebreak", QT_TRANSLATE_NOOP("toToolbarLabels", "Breakpoint") },
        { "toinvalid", QT_TRANSLATE_NOOP("toToolbarLabels", "Invalid Objects") },
        { "tolongops", QT_TRANSLATE_NOOP("toToolbarLabels", "Long operations") },
        { "tooutput", QT_TRANSLATE_NOOP("toToolbarLabels", "Output") },
        { "torollback", QT_TRANSLATE_NOOP("toToolbarLabels", "Rollback Segments") },
        { "toscript", QT_TRANSLATE_NOOP("toToolbarLabels", "Extract") },
        { "tosecurity", QT_TRANSLATE_NOOP("toToolbarLabels", "Security") },
        { "tosession", QT_TRANSLATE_NOOP("toToolbarLabels", "Sessions") },
        { "tosgatrace", QT_TRANSLATE_NOOP("toToolbarLabels", "SGA Trace") },
        { "tosqledit", QT_TRANSLATE_NOOP("toToolbarLabels", "SQL Dictionary") },
        { "tostorage", QT_TRANSLATE_NOOP("toToolbarLabels", "Storage") },
        { "totemplate", QT_TRANSLATE_NOOP("toToolbarLabels", "Projects") },
        { "totemporary", QT_TRANSLATE_NOOP("toToolbarLabels", "Temporary Objects") },
        { "totuning", QT_TRANSLATE_NOOP("toToolbarLabels", "Server Tuning") },
        { "toworksheet", QT_TRANSLATE_NOOP("toToolbarLabels", "SQL Editor") },
        { "trash", QT_TRANSLATE_NOOP("toToolbarLabels", "Delete") },
        { "tree", QT_TRANSLATE_NOOP("toToolbarLabels", "Tree") },
        { "typeinvalid", QT_TRANSLATE_NOOP("toToolbarLabels", "Invalid type") },
        { "type", QT_TRANSLATE_NOOP("toToolbarLabels", "Type") },
        { "undo", QT_TRANSLATE_NOOP("toToolbarLabels", "Undo") },
        { "unittest", QT_TRANSLATE_NOOP("toToolbarLabels", "Unit Test") },
        { "up", QT_TRANSLATE_NOOP("toToolbarLabels", "Up") },
        { "view", QT_TRANSLATE_NOOP("toToolbarLabels", "View") },
        { "wordwrap", QT_TRANSLATE_NOOP("toToolbarLabels", "Word wrap") },
        { "writetablespace", QT_TRANSLATE_NOOP("toToolbarLabels", "Read write") },
        { "xmlwrap", QT_TRANSLATE_NOOP("toToolbarLabels", "XML wrap") },
    };

    QStringList words(const QString &text)
    {
        return text.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    }
}

QString toToolbarLabels::label(const QString &iconName)
{
    static const QHash<QString, const char*> labels = []()
    {
        QHash<QString, const char*> all;
        for (const Label &one : Labels)
            all.insert(QString::fromLatin1(one.icon), one.words);
        return all;
    }();
    const char *found = labels.value(iconName, nullptr);
    return found ? QCoreApplication::translate("toToolbarLabels", found) : QString();
}

QString toToolbarLabels::shown(const QString &iconText, const QString &iconName)
{
    const QStringList given = words(iconText);
    if (!given.isEmpty() && given.size() <= 2)
        return iconText;
    const QString known = label(iconName);
    if (!known.isEmpty())
        return known;
    return given.mid(0, 2).join(QLatin1Char(' '));
}
