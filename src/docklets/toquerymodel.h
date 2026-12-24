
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

#ifndef TOQUERYMODEL_H
#define TOQUERYMODEL_H

#include "core/todocklet.h"

#include <QSortFilterProxyModel>

class toEditWidget;
class DotGraphView;
#include "docklets/toastwalk.h"
#include <QtCore/QPointer>

class QTimerEvent;
class QCloseEvent;

class toQueryModel : public toDocklet
{
        Q_OBJECT;

    private:
        DotGraphView *m_widget;
        toEditWidget *m_currentEditor;
        QString m_lastText;
        toQueryShape m_shape;   // of that text
        int m_timerID;
        QPointer<QWidget> m_standIn;
    public:
        toQueryModel(QWidget *parent = 0, toWFlags flags = {});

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

        virtual void timerEvent(QTimerEvent *e);

        /** A quick look: the text is a query of two tables or more */
        static bool joins(const QString &sql);

        /** A widget that shows what this panel finds in the drawing's place:
         * while it is on screen the panel goes on following the editor. */
        void setStandIn(QWidget *shown);
        // drops the drawing and what it was read from
        void forget();

    signals:
        /** The query at the cursor is another one: its tables and joins */
        void shapeChanged(const toQueryShape &shape);

    protected:
        void closeEvent(QCloseEvent *event) override;
        void showEvent(QShowEvent *event) override;

    public:
    public slots:
        void describeSlot(void);

    protected slots:
        void elementSelected(const QMap<QString,QString>&element);
};


#endif
