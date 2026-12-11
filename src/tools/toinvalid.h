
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

#ifndef TOINVALID_H
#define TOINVALID_H

#include "widgets/totoolwidget.h"

class toResultCode;
class toResultTableView;

class toConnectionTraits;

class toInvalid : public toToolWidget
{
        Q_OBJECT;

    public:
        toInvalid(QWidget *parent, toConnection &connection);

    public slots:
        virtual void changeSelection(void);
        virtual void refresh(void);
        void recompileSelected(void);

    public:
        // The statement that compiles an invalid object again
        static QString recompileSql(const QString &owner, const QString &name, const QString &type, const toConnectionTraits &traits);

    private slots:
        virtual void slotWindowActivated(toToolWidget*) {};
    private:
        toResultTableView *Objects;
        toResultCode *Source;
};

#endif
