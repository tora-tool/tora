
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

#ifndef TOCODEOUTLINE_H
#define TOCODEOUTLINE_H

#include "core/todocklet.h"

#include <QtCore/QPointer>

class QLabel;
class QListWidget;
class QListWidgetItem;
class QTabWidget;
class QTimerEvent;

/** Lists the procedures, functions, cursors, types and exceptions declared
 * by the PL/SQL in the editor that has the focus. In a worksheet that is the
 * statement the cursor is in, in any other editor the whole text.
 * Activating an entry moves the cursor to its declaration. */
class toCodeOutline : public toDocklet
{
        Q_OBJECT;

    public:
        toCodeOutline(QWidget *parent = 0, toWFlags flags = {});

        QIcon icon() const override;
        QString name() const override;

        /** The lists are shown in this widget and not in the panel: while it
         * is on screen the panel goes on following the editor. */
        void setStandIn(QWidget *shown) { m_standIn = shown; }

    private slots:
        void gotoEntry(QListWidgetItem *item);

    private:
        void timerEvent(QTimerEvent *e) override;

        QTabWidget *TabWidget;
        QListWidget *procedures, *functions, *cursors, *types, *exceptions;
        // Says so when the text has a syntax error and the lists may lack entries
        QLabel *Incomplete;

        // The editor the lists were filled from, and the text and first line
        // (counted from 0) of what was parsed
        QPointer<QWidget> m_editor, m_standIn;
        QString m_lastText;
        int m_firstLine;
        int m_timerID;
};

#endif
