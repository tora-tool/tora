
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

#ifndef TOVIEWDIRECTORY_H
#define TOVIEWDIRECTORY_H


#include "core/todocklet.h"

#include <QListView>
#include <QFileSystemModel>

class QLineEdit;
class QToolButton;

// Complete types for the signatures moc generates code for
Q_MOC_INCLUDE("widgets/totoolwidget.h")

class toToolWidget;

class toViewDirectory : public toDocklet
{
        Q_OBJECT;

    private:
        QFileSystemModel *Model;
        QListView *ListView;
        QLineEdit *Path;            // the folder shown; a path typed here and Enter go there
        QToolButton *AllFiles;      // checked: every file, else those of Editor::Extensions

        /** Files of the kinds in Editor::Extensions, or all of them */
        void applyFileFilter();

    public:
        toViewDirectory(QWidget *parent = 0,
                        toWFlags flags = {});


        /**
         * Get the action icon name for this docklet
         *
         */
        virtual QIcon icon() const;

        /**
         * Get the docklet's name
         *
         */
        virtual QString name() const;


        /**
         * Update model show the given directory is listed.
         *
         */
        void findRoot(QFileInfo dir);

        /** The files, as the panel lists them (its kinds of file, its folder) */
        QFileSystemModel *files() const { return Model; }
        /** Every file, or only those of the editor's kinds */
        bool allFiles() const;
        void setAllFiles(bool all);

    signals:
        /** Another folder is shown */
        void rootChanged(const QString &folder);


    public slots:
        void handleActivated(const QModelIndex &index);

        void handleToolAdded(toToolWidget *);

        void showFile(QString);
};


#endif
