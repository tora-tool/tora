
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
 * as published by the Free Software Foundation;  either version 2 of
 * the License, or (at your option) any later version.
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

#ifndef TROTL_TEST4_WINDOW_H
#define TROTL_TEST4_WINDOW_H

#include "ui_test9ui.h"

#include <QtCore/QObject>
#include <QMainWindow>

class toSqlText;
class toDiffText;
class QPushButton;

class Test9Window : public QMainWindow, Ui::Test9Window
{
        Q_OBJECT;

    public:
        Test9Window(const QString &sql1, const QString &sql2);
        virtual ~Test9Window() {};

    public slots:
        void load_old();
        void load_new();
        void scrollVerticaly(int value);
        bool eventFilter(QObject* /*obj*/, QEvent* evt) override;

    protected:
        void closeEvent(QCloseEvent *event) override;
        void wheelEvent(QWheelEvent* event) override;

    private:
        toSqlText *editorLeft, *editorRight;
        toDiffText *editorDiff;
        QString oldSql, newSql;
};

#endif
