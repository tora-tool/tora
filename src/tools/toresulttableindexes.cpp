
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

#include "tools/toresulttableindexes.h"

#include "core/toconnection.h"
#include "core/tosql.h"
#include "tools/toresulttableview.h"

#include <QtWidgets/QSplitter>
#include <QtWidgets/QVBoxLayout>

static toSQL SQLIndexesOfTable("toResultTableIndexes:Indexes",
                               "SELECT ic.index_name \"Index Name\",\n"
                               "       decode(i.uniqueness, 'UNIQUE', 'Y', 'N') \"Unique\",\n"
                               "       i.logging \"Logging\",\n"
                               "       trim(i.degree) \"Degree\",\n"
                               "       ic.column_name \"Column Name\",\n"
                               "       decode(ic.descend, 'DESC', 'Desc', 'Asc') \"Order\",\n"
                               "       ic.column_position \"Position\",\n"
                               "       ic.index_owner \"Index Owner\",\n"
                               "       i.index_type \"Type\",\n"
                               "       i.status \"Status\"\n"
                               "  FROM sys.all_ind_columns ic,\n"
                               "       sys.all_indexes i\n"
                               " WHERE ic.table_owner = :own<char[101]>\n"
                               "   AND ic.table_name = :nam<char[101]>\n"
                               "   AND i.owner (+) = ic.index_owner\n"
                               "   AND i.index_name (+) = ic.index_name\n"
                               " ORDER BY ic.index_name, ic.column_position",
                               "The indexes of a table, a line for each of their columns",
                               "0900");

// Every value as a text, turned from one row into a row for each: the names
// in the IN list are what the user reads, in this order.
static toSQL SQLIndexParameters("toResultTableIndexes:Parameters",
                                "SELECT parameter \"Parameter\", value \"Value\" FROM (\n"
                                "  SELECT index_name \"Index Name\", index_type \"Index Type\", uniqueness \"Uniqueness\", status \"Status\",\n"
                                "         table_owner || '.' || table_name \"Table\", table_type \"Table Type\", tablespace_name \"Tablespace\",\n"
                                "         buffer_pool \"Buffer Pool\", decode(partitioned, 'YES', 'Yes', 'No') \"Partitioned\",\n"
                                "         decode(temporary, 'Y', 'Yes', 'No') \"Temporary\",\n"
                                "         to_char(ini_trans) \"Initial Transactions\", to_char(max_trans) \"Max Transactions\",\n"
                                "         to_char(initial_extent) \"Initial Extent (bytes)\", to_char(next_extent) \"Next Extent (bytes)\",\n"
                                "         to_char(min_extents) \"Minimum Extents\", to_char(max_extents) \"Maximum Extents\",\n"
                                "         to_char(pct_free) \"Percent Free\", trim(degree) \"Degree\", trim(instances) \"Instances\",\n"
                                "         to_char(last_analyzed, 'YYYY-MM-DD HH24:MI:SS') \"Last Analyzed\",\n"
                                "         to_char(blevel) \"BLevel\", to_char(leaf_blocks) \"Leaf Blocks\", to_char(distinct_keys) \"Distinct Keys\",\n"
                                "         to_char(avg_leaf_blocks_per_key) \"Avg Leaf Blocks Per Key\",\n"
                                "         to_char(avg_data_blocks_per_key) \"Avg Data Blocks Per Key\",\n"
                                "         to_char(clustering_factor) \"Clustering Factor\", to_char(num_rows) \"Num Rows\",\n"
                                "         to_char(sample_size) \"Sample Size\", generated \"Generated\",\n"
                                "         decode(join_index, 'YES', 'Yes', 'No') \"Join Index\", visibility \"Visibility\",\n"
                                "         compression \"Compression\", logging \"Logging\"\n"
                                "    FROM sys.all_indexes\n"
                                "   WHERE owner = :own<char[101]> AND index_name = :idx<char[101]>)\n"
                                "UNPIVOT INCLUDE NULLS (value FOR parameter IN (\"Index Name\", \"Index Type\", \"Uniqueness\", \"Status\", \"Table\",\n"
                                "  \"Table Type\", \"Tablespace\", \"Buffer Pool\", \"Partitioned\", \"Temporary\", \"Initial Transactions\",\n"
                                "  \"Max Transactions\", \"Initial Extent (bytes)\", \"Next Extent (bytes)\", \"Minimum Extents\", \"Maximum Extents\",\n"
                                "  \"Percent Free\", \"Degree\", \"Instances\", \"Last Analyzed\", \"BLevel\", \"Leaf Blocks\", \"Distinct Keys\",\n"
                                "  \"Avg Leaf Blocks Per Key\", \"Avg Data Blocks Per Key\", \"Clustering Factor\", \"Num Rows\", \"Sample Size\",\n"
                                "  \"Generated\", \"Join Index\", \"Visibility\", \"Compression\", \"Logging\"))",
                                "Everything the dictionary says of an index, as parameter and value",
                                "1100");

toResultTableIndexes::toResultTableIndexes(QWidget *parent)
    : QWidget(parent)
{
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    QSplitter *split = new QSplitter(Qt::Vertical, this);
    layout->addWidget(split);

    m_indexes = new toResultTableView(split);
    m_indexes->setObjectName("tableIndexes");
    m_indexes->setSQL(SQLIndexesOfTable);
    m_indexes->setReadAll(true);

    m_parameters = new toResultTableView(split);
    m_parameters->setObjectName("tableIndexParameters");
    m_parameters->setSQL(SQLIndexParameters);
    m_parameters->setReadAll(true);

    split->setStretchFactor(0, 1);
    split->setStretchFactor(1, 2);

    // the index the cursor is on is shown below; when the list has come, its first
    connect(m_indexes, qOverload<>(&toResultTableView::selectionChanged), this, &toResultTableIndexes::showIndex);
    connect(m_indexes, &toResultTableView::done, this, [this]()
    {
        if (m_indexes->model() && m_indexes->model()->rowCount() > 0 && !m_indexes->currentIndex().isValid())
            m_indexes->setCurrentIndex(m_indexes->model()->index(0, 1));
        showIndex();
    });
}

bool toResultTableIndexes::canHandle(const toConnection &connection)
{
    return connection.providerIs("Oracle");
}

void toResultTableIndexes::clearData()
{
    m_indexes->clearData();
    m_parameters->clearData();
    m_shown.clear();
}

void toResultTableIndexes::query(const QString &, toQueryParams const& params)
{
    m_shown.clear();
    m_parameters->clearData();
    m_indexes->refreshWithParams(params);
}

// The columns of the list by their headings: the index is named in one, its owner in another
void toResultTableIndexes::showIndex()
{
    const QAbstractItemModel *list = m_indexes->model();
    const QModelIndex current = m_indexes->currentIndex();
    if (!list || !current.isValid())
        return;
    QString name, owner;
    for (int column = 0; column < list->columnCount(); ++column)
    {
        const QString heading = list->headerData(column, Qt::Horizontal).toString();
        if (heading == "Index Name")
            name = list->index(current.row(), column).data(Qt::EditRole).toString();
        else if (heading == "Index Owner")
            owner = list->index(current.row(), column).data(Qt::EditRole).toString();
    }
    if (name.isEmpty() || owner.isEmpty() || owner + "." + name == m_shown)
        return;   // another column of the same index: what shows is right
    m_shown = owner + "." + name;
    m_parameters->refreshWithParams(toQueryParams() << owner << name);
}
