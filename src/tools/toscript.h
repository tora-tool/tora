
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

#pragma once

#include "widgets/totoolwidget.h"
#include "ui_toscriptui.h"

#include "core/tocache.h"
#include "core/toextract.h"

#include <list>
#include <algorithm>

// Complete types for the signatures moc generates code for
Q_MOC_INCLUDE("widgets/totreewidget.h")

class toExtract;
class toListView;
class toSqlText;
class toTreeWidget;
class toTreeWidgetItem;
class toTextView;


/*! \brief DB objects exporter/comparator.
It's using toscriptui.ui layout.
\warning Beware of removing confContainer widget in toscriptui.ui file.
It's mandatory for compilation and it can be lost very easily during
designer's editations.
*/
class toScript : public toToolWidget
{
        Q_OBJECT;

        Ui::toScriptUI *ScriptUI;
        //! Additional widget/Tab widget. DDL scripts container.
        toSqlText *WorksheetText;
        //! Result lists for its action
        toListView *DropList;
        toListView *CreateList;
        toListView *SearchList;
        //! Text report summary widget/Tab
        toTextView *Report;

        /*! Setup the selected (referenced) toExtract depending
        on GUI widgets. Including Resize tab.
        */
        void setupExtract(toExtract &);

        /*! Create commin string list with all selected objects
        for given objects selection
        */
        toExtract::ObjectList createObjectList(QItemSelectionModel * selections);

        void fillDifference(std::list<QString> &objects, toTreeWidget *list);

        //! \brief Create separated strings for exporter
        struct PrefixString
        {
            public:
                PrefixString(std::list<QString> & l, QString s);
                void operator()(QString& tmp);
            private:
                std::list<QString> & _l;
                QString _s;
        };

    protected:
        void closeEvent(QCloseEvent *event);

    public:
        typedef QList<QPair<QString,toCache::ObjectRef> > ObjectList;

        toScript(QWidget *parent, toConnection &connection);
        virtual ~toScript();

    public slots:
        //! Perform requested action (depending on the mode)
        void execute(void);

        //! Enable/disable GUI widgets depending on mode specified
        void changeMode(int);

        void keepOn(toTreeWidgetItem *item);

        /*! Ask user for output location. A file or a directory.
        It's stored in ScriptUI->Filename then
        */
        void browseFile(void);

        virtual void slotWindowActivated(toToolWidget *)
        {};
};

inline void toScript::PrefixString::operator()(QString& txt)
{
    _l.push_back(_s + txt);
}

inline toScript::PrefixString::PrefixString(std::list<QString> & l, QString s) : _l(l), _s(s)
{}
