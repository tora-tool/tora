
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

#ifndef TORESULTSTORAGE_H
#define TORESULTSTORAGE_H


#include "toresultview.h"

#include <QtCore/QElapsedTimer>

// Complete types for the signatures moc generates code for
Q_MOC_INCLUDE("core/toeventquery.h")

class toEventQuery;

class toResultStorage : public toResultView
{
        Q_OBJECT;

        bool ShowCoalesced;
        QString Unit;

        toEventQuery *Tablespaces;
        toEventQuery *Files;

        bool OnlyFiles;
        bool AvailableGraph;
        QStringList TablespaceValues;
        QStringList FileValues;
        QElapsedTimer Since;    // the reading began

        QString CurrentSpace;
        QString CurrentFile;

        void saveSelected(void);
        void updateList(void);
    public:
        toResultStorage(bool availableGraph, QWidget *parent, const char *name = NULL);
        ~toResultStorage();

        void showCoalesced(bool shw);

        void setOnlyFiles(bool only);

        bool onlyFiles(void) const
        {
            return OnlyFiles;
        }

        QString currentTablespace(void);

        QString currentFilename(void);
        /** The tablespace of the chosen row, tablespace or file; empty when none is chosen */
        QString chosenTablespace() const;
        /** The file number of the chosen row; 0 when a tablespace or nothing is chosen */
        int chosenFile() const;
        /** Choose the row of a file of a tablespace (numbers alone repeat: temporary files count on their own);
            false when the list has no such row */
        bool chooseFile(const QString &tablespace, int file);
        /** Choose the row of a tablespace; with only files listed, or none of that name, nothing is left chosen */
        void chooseTablespace(const QString &tablespace);
        /** A row as the list makes its own, for tests that need rows the database at hand does not have:
            a tablespace when `under` is null, else a file of it with its number */
        toTreeWidgetItem *addRow(toTreeWidgetItem *under, const QString &name, int file = 0);
        /** Another connection: the rows, the row remembered and what is being read belong to the last one */
        void forget();

        virtual bool canHandle(const toConnection &conn);

        virtual void query(const QString &sql, toQueryParams const& param);

        /** What the empty list says: that it is being read, once that takes a moment; else nothing */
        QString waiting() const;

    protected:
        void paintEvent(QPaintEvent *event) override;

    private slots:
        void receiveFilesData(toEventQuery*);
        void receiveTablespaceData(toEventQuery*);

        void slotDoneFiles(void);

        void slotDoneTablespaces(void);
};

#endif
