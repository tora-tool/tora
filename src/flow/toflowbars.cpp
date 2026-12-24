// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program
// with the Oracle Client libraries and distribute executables, as long
// as you follow the requirements of the GNU GPL in regard to all of the
// software in the executable aside from Oracle client libraries.

#include "flow/toflowbars.h"

#include "core/toicons.h"
#include "core/tolook.h"
#include "core/tolooktokens.h"
#include "flow/toflowicons.h"

#include <QtWidgets/QMenuBar>
#include <QtWidgets/QMenu>
#include <QtCore/QHash>
#include <QtGui/QAction>
#include <QtWidgets/QToolBar>
#include <QtWidgets/QToolButton>

namespace
{
    const char Name[] = "flowBarIcon";      // the tool's picture, by name
    const char Was[] = "flowBarWas";        // the tool's picture
    const char Key[] = "flowBarKey";        // the picture given in its place

    /** The outline mark that stands for one of the tools' pictures */
    QString markOf(const QString &name)
    {
        static const QHash<QString, QString> marks =
        {
            { "refresh", "refresh" }, { "execute", "run" }, { "executestep", "step" }, { "executeall", "script" },
            { "stop", "stop" }, { "filesave", "save" }, { "fileopen", "folder" }, { "commit", "commit" },
            { "rollback", "rollback" }, { "changeconnect", "db" }, { "trash", "trash" }, { "eraselog", "fileoff" }, { "minus", "minus" },
            { "new", "plus" }, { "plus", "plus" }, { "todebug", "bug" }, { "compile", "layers" },
            { "chart", "chart" }, { "sql", "code" }, { "sqlid", "code" }, { "tosqledit", "code" },
            { "toworksheet", "code" }, { "kill", "kill" }, { "close", "x" }, { "filter", "filter" },
            { "nofilter", "nofilter" }, { "describe", "eye" }, { "clock", "clock" }, { "noclock", "clockoff" },
            { "search", "search" }, { "scansource", "search" }, { "explainplan", "plan" }, { "importdata", "import" },
            { "duplicaterecord", "copy" }, { "saverecord", "tick" }, { "up", "up" }, { "down", "down" },
            { "next", "next" }, { "previous", "previous" }, { "forward", "last" }, { "rewind", "first" },
            { "online", "power" }, { "offline", "off" }, { "adduser", "adduser" }, { "tree", "list" },
            { "grid", "tables" }, { "single", "list" }, { "lockconnection", "lock" }, { "modtable", "pencil" },
            { "modindex", "pencil" }, { "modconstraint", "pencil" }, { "modfile", "filepen" },
            { "modtablespace", "pencil" }, { "addindex", "plus" }, { "addtable", "plus" }, { "tooutput", "file" },
            { "recall", "clock" }, { "copy", "copy" }, { "export", "export" }, { "print", "file" },
            { "tocurrent", "user" }, { "connect", "plug" }, { "disconnect", "unplug" }, { "addrecord", "plus" },
            { "canceledit", "undo" }, { "undo", "undo" }, { "nextbug", "next" }, { "prevbug", "previous" },
            { "findnext", "down" }, { "stepinto", "stepinto" }, { "stepover", "stepover" },
            { "returnfrom", "stepout" }, { "pause", "pause" }, { "togglebreak", "breakpoint" }, { "addwatch", "eye" }, { "tosecurity", "key" }, { "unittest", "test" },
            { "addfile", "fileplus" }, { "addrole", "shield" }, { "addtablespace", "plus" }, { "coalesce", "merge" },
            { "copyuser", "copy" }, { "database", "db" }, { "droptablespace", "trash" }, { "logging", "file" },
            { "movefile", "move" }, { "storageextents", "layers" }, { "tostorage", "list" },
            { "writetablespace", "unlock" }, { "findprevious", "up" }, { "readtablespace", "lock" },
            { "savelast", "save" }, { "insertsaved", "import" },
            { "cut", "cut" }, { "paste", "paste" }, { "redo", "redo" }, { "filesaveas", "saveas" },
            { "wordwrap", "wrap" }, { "xmlwrap", "wrap" }, { "indent", "indent" }, { "deindent", "deindent" },
            { "replacenext", "replace" }, { "replaceall", "replace" }, { "checkcode", "tick" },
            { "compilewarning", "layers" }, { "add", "plus" }, { "addproject", "fileplus" },
            { "addtemplate", "fileplus" }, { "addrollback", "plus" }, { "alias", "synonym" },
            { "argument", "column" }, { "column", "column" }, { "axis", "chart" }, { "legend", "chart" },
            { "background", "clock" }, { "breakpoint", "breakpoint" }, { "disbreakpoint", "breakpoint" },
            { "enablebreak", "breakpoint" }, { "changewatch", "pencil" }, { "delwatch", "minus" },
            { "return", "stepout" }, { "shrink", "merge" },
            // panels and tools, as the menus list them
            { "connections", "db" }, { "directory", "folder" }, { "outline", "outline" },
            { "querymodel", "graph" }, { "erschema", "graph" }, { "tobrowser", "tables" },
            { "toscript", "script" }, { "tosession", "user" }, { "totuning", "chart" }, { "awrtool", "chart" },
            { "toanalyze", "chart" }, { "tobackup", "save" }, { "toalert", "bell" }, { "toinvalid", "kill" },
            { "tolongops", "clock" }, { "scheduler", "clock" }, { "torollback", "rollback" },
            { "tosgatrace", "search" }, { "totemplate", "file" }, { "totemporary", "layers" },
            // kinds of object
            { "table", "tables" }, { "view", "view" }, { "index", "index" }, { "sequence", "sequence" },
            { "synonym", "synonym" }, { "schema", "user" }, { "type", "type" },
            { "package", "box" }, { "procedure", "proc" }, { "function", "func" },
        };
        return marks.value(name);
    }

    QIcon drawn(const QString &mark, bool checkable)
    {
        const toLookTokens t = toLook::tokens();
        // in the text's own color: an action that can be used must not read as one that cannot
        QIcon icon = toFlowIcons::icon(mark, t.ink, t.faint, 20);
        if (checkable)
            icon.addPixmap(toFlowIcons::pixmap(mark, t.gold, 20), QIcon::Normal, QIcon::On);
        return icon;
    }

    template <class Holder>
    void give(Holder *holder, bool again)
    {
        const QIcon now = holder->icon();
        if (now.isNull())
            return;
        const bool ours = holder->property(Key).isValid() && holder->property(Key).toLongLong() == now.cacheKey();
        if (ours && !again)
            return;
        const QString name = ours ? holder->property(Name).toString() : toIcons::name(now);
        const QString mark = markOf(name);
        if (mark.isEmpty())
            return;
        if (!ours)
        {
            holder->setProperty(Name, name);
            holder->setProperty(Was, now);
        }
        const QIcon icon = drawn(mark, holder->isCheckable());
        holder->setProperty(Key, icon.cacheKey());
        holder->setIcon(icon);
    }

    template <class Holder>
    void takeBack(Holder *holder)
    {
        if (!holder->property(Key).isValid())
            return;
        if (holder->property(Key).toLongLong() == holder->icon().cacheKey())
            holder->setIcon(holder->property(Was).template value<QIcon>());
        holder->setProperty(Key, QVariant());
        holder->setProperty(Was, QVariant());
        holder->setProperty(Name, QVariant());
    }

    template <class Work>
    void each(QWidget *root, Work work)
    {
        for (QToolBar *bar : root->findChildren<QToolBar*>())
        {
            // also a row the workspace draws itself: its actions show in that row's More menu
            for (QAction *action : bar->actions())
                work(action);
            // a button put in as a widget: its action is not among the bar's
            for (QToolButton *button : bar->findChildren<QToolButton*>())
                if (!button->defaultAction())
                    work(button);
                else if (!bar->actions().contains(button->defaultAction()))
                    work(button->defaultAction());
        }
    }
}

namespace
{
    template <class Work>
    void eachEntry(QMenu *menu, Work work, int depth = 0)
    {
        if (!menu || depth > 4)
            return;
        for (QAction *action : menu->actions())
        {
            work(action);
            eachEntry(action->menu(), work, depth + 1);
        }
    }
}

void toFlowBars::dressMenus(QMenuBar *bar)
{
    for (QAction *top : bar->actions())
        eachEntry(top->menu(), [](QAction *action) { give(action, false); });
}

void toFlowBars::restyleMenus(QMenuBar *bar)
{
    for (QAction *top : bar->actions())
        eachEntry(top->menu(), [](QAction *action) { give(action, true); });
}

void toFlowBars::undressMenus(QMenuBar *bar)
{
    for (QAction *top : bar->actions())
        eachEntry(top->menu(), [](QAction *action) { takeBack(action); });
}

void toFlowBars::dress(QWidget *root)
{
    each(root, [](auto *holder) { give(holder, false); });
    // a bar that asks for smaller pictures than the marks are drawn in would shrink them
    for (QToolBar *bar : root->findChildren<QToolBar*>())
        if (!bar->property("flowIconWas").isValid() && bar->iconSize().width() < 20)
        {
            bar->setProperty("flowIconWas", bar->iconSize());
            bar->setIconSize(QSize(20, 20));
        }
}

void toFlowBars::restyle(QWidget *root)
{
    each(root, [](auto *holder) { give(holder, true); });
}

void toFlowBars::undress(QWidget *root)
{
    each(root, [](auto *holder) { takeBack(holder); });
    for (QToolBar *bar : root->findChildren<QToolBar*>())
        if (bar->property("flowIconWas").isValid())
        {
            bar->setIconSize(bar->property("flowIconWas").toSize());
            bar->setProperty("flowIconWas", QVariant());
        }
}
