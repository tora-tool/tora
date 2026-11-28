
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

#ifndef TOCOMPLPOPUP_H
#define TOCOMPLPOPUP_H

#include "parsing/tosqlcomplete.h"

#include <QWidget>

class QListWidget;
class toWorksheetText;

class toComplPopup : public QWidget
{
        Q_OBJECT;
    public:
        toComplPopup(toWorksheetText* editor);
        virtual ~toComplPopup();

        QListWidget* list(void)
        {
            return this->List;
        }

        /** Show these offers: each a row with the icon of its kind, its name
         * in the editor's font with the part typed so far set off, a key
         * before a column of a primary key, and its detail (the type of a
         * column, what a routine takes) dimmed at the right. The popup takes
         * the width its rows need.
         * @param typed what is typed of the name so far
         */
        void setItems(const QList<toCompletionItem> &items, const QString &typed, const QFont &font);

    public slots:
        void hide(void);

    protected:
        virtual void keyPressEvent(QKeyEvent * e);

    private:
        toWorksheetText  *Editor;
        QListWidget       *List;
};

#endif
