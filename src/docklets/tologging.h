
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
 * as published by the Free Software Foundation;  only version 3 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * https://www.gnu.org/licenses/.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */
// Copyright (C) 2026 Mark Williams

#pragma once

#include "core/todocklet.h"
#include "core/toeditwidget.h"
#include "editor/toeditglobals.h"

class QPlainTextEdit;

/** The Logging docklet (View, Logging): the TLOG channels routed to it
 *  (core/tologger.h), through toLog - among them where the Oracle client
 *  was looked for and why a library was refused; those exist only in
 *  builds with TORA_EXPERIMENTAL and in Debug builds. In every build: the
 *  log of the PL/SQL debugger (debugger/todebuglog.h), switched on and off
 *  here, and File, Save writes what is shown to a file. */
class toLoggingDocklet : public toDocklet, public toEditWidget
{
    Q_OBJECT;
    typedef toDocklet super;
public:
    toLoggingDocklet(QWidget *parent = 0, toWFlags flags = {});

    QIcon icon() const override;
    QString name() const override;
    // its lines are long: along the bottom, under the tools, and nowhere else
    Qt::DockWidgetArea defaultArea() const override { return Qt::BottomDockWidgetArea; }
    bool hasSideTab() const override { return false; }
    // the SQL Editor's Log tab shows the same: the panel is there when asked for (View, Logging)
    bool opensAtStart() const override { return false; }

    bool editOpen(const QString&) override { return false; };
    bool editSave(bool)  override;
    void editUndo()      override {};
    void editRedo()      override {};
    void editCut()       override {};
    void editCopy()      override;
    void editPaste()     override {};
    void editSelectAll() override;
    void editReadAll()   override {};
    QString editText()   override;

    bool handleSearching(QString const& search, QString const& replace, Search::SearchFlags flags) override;

protected:
    void focusInEvent (QFocusEvent *e) override;
    void focusOutEvent (QFocusEvent *e) override;

private:
    QPlainTextEdit *log;
};
