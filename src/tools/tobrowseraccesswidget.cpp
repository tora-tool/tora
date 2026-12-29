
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

#include "tools/tobrowseraccesswidget.h"
#include "core/utils.h"
#include "core/toconnectionsub.h"
#include "core/toconnectionsubloan.h"
#include "result/toresulttabledata.h"

//toRegisterInFactory<toBrowserAccessWidget, toBrowserWidgetFactory> regToBrowserAccessWidget(???);

toBrowserAccessWidget::toBrowserAccessWidget(QWidget * parent)
    : toBrowserBaseWidget(parent)
{
    setObjectName("toBrowserAccessWidget");


    accessContent = new toResultTableData(this);
    accessContent->setObjectName("accessContent");
    connect(accessContent, &toResultTableData::changesSaved, this, &toBrowserAccessWidget::flushPrivs);


    changeConnection();
}

void toBrowserAccessWidget::changeConnection()
{
    toBrowserBaseWidget::changeConnection();

    if (toConnection::currentConnection(this).providerIs("QMYSQL"))
        addTab(accessContent, "&Data");
    else
        accessContent->setVisible(false);
}

bool toBrowserAccessWidget::changeParams(QString const& schema, QString const& object, QString const& type)
{
    return toBrowserBaseWidget::changeParams("mysql", object);
}

void toBrowserAccessWidget::flushPrivs(void)
{
    try
    {
        toConnectionSubLoan connSub(toConnection::currentConnection(this));
        connSub.execute("FLUSH PRIVILEGES");
    }
    TOCATCH
}

