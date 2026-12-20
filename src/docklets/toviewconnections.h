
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

#ifndef TOVIEWCONNECTIONS_H
#define TOVIEWCONNECTIONS_H

#include "core/todocklet.h"
#include "core/toconnectionoptions.h"

class QTableView;
class QListView;
class QLineEdit;
class QLabel;
class QPushButton;
class QSortFilterProxyModel;

class toToolWidget;
class toConnectionModel;
class QModelIndex;
class QAbstractItemModel;
class toConnection;

/** The saved connections, with a filter of their own: the connection
 * dialog's search never changes what the panel lists, nor the reverse.
 * Every look lists the same rows and connects the same way; Flow shows them
 * as a compact list, the others as the table. */
class toViewConnections : public toDocklet
{
        Q_OBJECT;

    private:
        QSortFilterProxyModel *Model;
        QLineEdit             *Filter;
        QTableView            *TableView;
        QListView             *ListView;
        QWidget               *Empty;
        QLabel                *EmptyText;
        QPushButton           *EmptyButton;
        bool                   Flow = false;

        void applyLook();
        void showEmpty();

    protected:
        void changeEvent(QEvent *event) override;

    public:
        toViewConnections(QWidget *parent = 0,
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

        /** The rows of the panel, as it lists them. */
        QAbstractItemModel *rows() const;
        /** The open connection that a saved one stands for, if it is open. */
        static toConnection *openOne(const toConnectionOptions &options);

        /** The saved connection a row of the panel stands for. */
        toConnectionOptions optionsAt(const QModelIndex &index) const;

        /** The lines of a row in the compact list, at that width: the
         * database and user; the host and port, whole (over two lines if
         * need be, shortened only past that); the provider and schema. */
        static QStringList compactLines(const toConnectionOptions &options, const QFont &font, int width);

    public slots:
        void handleActivated(const QModelIndex &index);
};


#endif
