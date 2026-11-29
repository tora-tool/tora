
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

#include "tools/toscripttreeitem.h"
#include <QtCore/QStringList>

toScriptTreeItem::toScriptTreeItem(
    toScriptTreeItem *parent,
    const QString &data,
    const QString & type,
    const QString & schema)
{
    parentItem = parent;
    itemData = data;
    itemType = type;
    itemSchema = schema;
}

toScriptTreeItem::~toScriptTreeItem()
{
    qDeleteAll(childItems);
}

void toScriptTreeItem::appendChild(toScriptTreeItem *item)
{
    childItems.append(item);
}

toScriptTreeItem *toScriptTreeItem::child(int row)
{
    return childItems.value(row);
}

int toScriptTreeItem::childCount() const
{
    return childItems.count();
}

int toScriptTreeItem::columnCount() const
{
    return 1;//itemData.count();
}

QString toScriptTreeItem::data() const
{
    return itemData;
}

QString toScriptTreeItem::type() const
{
    return itemType;
}

QString toScriptTreeItem::schema() const
{
    return itemSchema;
}

toScriptTreeItem *toScriptTreeItem::parent()
{
    return parentItem;
}

int toScriptTreeItem::row() const
{
    if (parentItem)
        return parentItem->childItems.indexOf(const_cast<toScriptTreeItem*>(this));

    return 0;
}
