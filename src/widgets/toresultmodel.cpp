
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

#include "widgets/toresultmodel.h"

#include <algorithm>
#include <QtGui/QFont>
#include "core/utils.h"
#include "core/tologger.h"
#include "core/toconfiguration.h"
#include "core/toqvalue.h"
#include "core/torowsmessage.h"
#include "core/toeventquery.h"
#include "core/toconnectiontraits.h"
#include "core/todatabaseconfig.h"

#include <QtCore/QDebug>
#include <QtCore/QMimeData>

toResultModel::toResultModel(toEventQuery *query,
                             QObject *parent,
                             bool read)
    : QAbstractTableModel(parent)
    , Query(NULL)
    , SortedOnColumn(-1)
    , SortedOrder(Qt::AscendingOrder)
    , CurrRowKey(1)
    , ReadableColumns(read)
    , First(true)
    , HeadersRead(false)
    , ReadAll(false)
{
    MaxRowsToAdd = MaxRows = toConfigurationNewSingle::Instance().option(ToConfiguration::Database::InitialFetchInt).toInt();

    Query = query;
    Query->setParent(this); // this will satisfy QObject's disposal

    auto c1 = connect(query, &toEventQuery::descriptionAvailable, this, &toResultModel::receiveHeaders);
    auto c2 = connect(query, &toEventQuery::dataAvailable, this, &toResultModel::receiveData);
    auto c3 = connect(query, &toEventQuery::error, this, &toResultModel::queryError);
    connect(query, &toEventQuery::fetchChanged, this, &toResultModel::receiveFetch);
    connect(query,
            &toEventQuery::done,
            this,
            &toResultModel::slotFetchLast);
#if QT_VERSION < 0x050000
    setSupportedDragActions(Qt::CopyAction);
#endif
}

toResultModel::toResultModel(const QString &owner,
                             const QString &type,
                             QObject *parent,
                             bool read)
    : QAbstractTableModel(parent)
    , Query(NULL)
    , SortedOnColumn(-1)
    , SortedOrder(Qt::AscendingOrder)
    , CurrRowKey(1)
    , ReadableColumns(read)
    , First(true)
    , HeadersRead(false)
    , ReadAll(false)
{
    MaxRowsToAdd = MaxRows = toConfigurationNewSingle::Instance().option(ToConfiguration::Database::InitialFetchInt).toInt();
#if QT_VERSION < 0x050000
    setSupportedDragActions(Qt::CopyAction);
#endif
    // Manually add two columns (first one will be invisible)
    // NOTE: If this function is used to display say table columns from the cache
    // it will have to be modified to set header dynamically according to type of
    // data displayed.
    struct HeaderDesc d;
    d.name     = "#";
    d.name_orig = d.name;
    d.align    = Qt::AlignRight;
    d.datatype = "INT";
    Headers.append(d);
    // as the list read from the database heads it ("Table Name"); where it came from is the heading's tip
    QString kind = type.toLower();
    for (int i = 0; i < kind.size(); ++i)
        if (i == 0 || kind[i - 1] == QLatin1Char(' '))
            kind[i] = kind[i].toUpper();
    d.name = kind + " Name";
    FromCache = true;
    d.name_orig = type + " name";
    d.align    = Qt::AlignLeft;
    d.datatype = "CHAR";
    Headers.append(d);
    HeadersRead = true;

    // Fetch list of objects from the cache
    QList<toCache::CacheEntry const*> tmp = toConnection::currentConnection(this).getCache().getEntriesInSchema(owner, type);

    beginInsertRows(QModelIndex(), 0, tmp.count());
    // Convert list of objects to appropriate type
    toQueryAbstr::Row row;
    int counter = 1;
    for (QList<toCache::CacheEntry const*>::iterator i = tmp.begin(); i != tmp.end(); i++)
    {
        // For each row a mandatory rownumber integer should be added
        toRowDesc rowDesc;
        rowDesc.key = counter++;
        rowDesc.status = EXISTED;
        row.append(toQValue(rowDesc));
        //row.append(toQValue(counter++));
        // Copy all values of a record
        ////for (toCache::Row::iterator ii = (*i).begin(); ii != (*i).end(); ii++)
        ///{
        ///    row.append((*ii).toString());
        ///}
        row.append((*i)->name.second);
        Rows.append(row);
        row.clear();
    }
    endInsertRows();
    unsorted();
}

toResultModel::~toResultModel()
{
    cleanup();
}


void toResultModel::cleanup()
{
    if (Query)
    {
        disconnect(Query, 0, this, 0);

        Query->stop();
        // how the reading ended, which the stop may have just decided
        receiveFetch(Query);
        delete Query;
        Query = NULL;
        sayDone();
    }
}


void toResultModel::queryError(toEventQuery*, const toConnection::exception &err)
{
    if (First)
    {
        emit firstResult(err, true);
        First = !First;
        // an owner that takes the errors has been told, and says it itself
        if (ReportErrors)
            Utils::toStatusMessage(err, false, true);
        cleanup();
    }
    else if (Failure.isEmpty())
    {
        // A read after the first one failed: the rows shown are part of the
        // result and no more will come. That was passed over in silence,
        // and the grid ended as if the result were whole.
        Failure = err;
        // a kept result's rows received before the end can still be read
        // from its store; a stop at a limit says itself what was kept
        if (Fetch.state == toEventQuery::Fetch::Stopped)
            Utils::toStatusMessage(fetchSummary(), false, ReportErrors);
        else
            Utils::toStatusMessage(tr("The rows after row %L1 could not be read: %2")
                                   .arg(Fetch.state == toEventQuery::Fetch::None ? qint64(Rows.size()) : Fetch.received)
                                   .arg(QString(err).simplified()), false, ReportErrors);
    }
}


void toResultModel::sayDone()
{
    if (DoneSaid)
        return;
    DoneSaid = true;
    emit done();
}

QString toResultModel::fetchSummary() const
{
    const QString received = Utils::toRows(Fetch.received);
    switch (Fetch.state)
    {
        case toEventQuery::Fetch::Stopped:
            if (Fetch.undone)
                return tr("Canceled · %1 received · Changes undone").arg(received);
            if (Fetch.mayWrite)
                return tr("Canceled · %1 received · Undo not confirmed").arg(received);
            return tr("Stopped · %1 received · Result incomplete").arg(received);
        case toEventQuery::Fetch::Failed:
            return tr("Failed · %1 received · %2").arg(received, Fetch.text.section('\n', 0, 0).simplified());
        default:
            return QString();
    }
}

void toResultModel::receiveFetch(toEventQuery *query)
{
    if (query->fetch() == toEventQuery::Fetch::None)
        return;
    if (!KeptStore)
        KeptStore = query->store();
    Fetch.state = query->fetch();
    Fetch.received = query->received();
    Fetch.text = query->fetchText();
    Fetch.offersRead = query->offersRead();
    Fetch.skipped = query->skipped();
    Fetch.undone = query->undone();
    Fetch.mayWrite = query->mayWrite();
    if (Fetch.state == toEventQuery::Fetch::Complete || Fetch.state == toEventQuery::Fetch::Partial)
        Fetch.processed = query->rowsProcessed();
    // rows were dropped: "all rows" is no longer what the store holds
    if (Fetch.state == toEventQuery::Fetch::Partial && Failure.isEmpty())
        Failure = tr("%1 read and not kept").arg(Utils::toRows(Fetch.skipped));
    emit fetchChanged();
    // the query stays for the rows kept in its store, but the statement is
    // over: said now, not when the model is replaced by the next statement's
    if (Fetch.state == toEventQuery::Fetch::Stopped || Fetch.state == toEventQuery::Fetch::Failed
            || Fetch.state == toEventQuery::Fetch::Partial)
        sayDone();
}

void toResultModel::readAll()
{
    ReadAll = true;
    if (Query)
        Query->setFetchMode(toEventQuery::READ_ALL);
    takeWaiting();
}

void toResultModel::takeWaiting()
{
    // Rows the query holds already (a driver that reads the whole result at
    // once): no more will be announced, so they are taken now
    if (Query && Query->hasMore())
    {
        MaxRows = -1;
        slotReadData();
    }
}

void toResultModel::slotReadAll()
{
    ReadAll = true;
    if (Query)
        Query->setFetchMode(toEventQuery::READ_ALL);
    takeWaiting();
}


void toResultModel::slotReadData()
{
    if (!Query)
    {
        cleanup();
        return;
    }

    try
    {
        // must check for errors
        Query->eof();

        int cols = Headers.size();
        if (cols < 1)
            return;

        // don't actually modify any data until we can call
        // beginInsertRows(). but to do that, we have to know how many
        // records we're going to add.
        toQueryAbstr::RowList tmp;
        int     current = Rows.size();

        while (Query->hasMore() &&
                (MaxRows < 0 || MaxRows > current))
        {
            toQueryAbstr::Row row;

            // The number column (rowKey). should never change
            toRowDesc rowDesc;
            rowDesc.key = CurrRowKey++;
            rowDesc.status = EXISTED;
            row.append(toQValue(rowDesc));
            //row.append(toQValue(CurrRowKey++));

            for (int j = 1; (j < cols || j == 0) && Query->hasMore(); j++)
                row.append(Query->readValue());

            tmp.append(row);
            current++;
        }

        // if we read some data, then go ahead and insert them now.
        if (tmp.size() > 0)
        {
            beginInsertRows(QModelIndex(), Rows.size(), current - 1);
            Rows << tmp;
            endInsertRows();
            unsorted();
        }

        // not really first, but just be sure to emit before done()
        // must be emitted even if there's no data....
        if (First)
        {
            if (tmp.size() > 0 || !Query || Query->eof())
            {
                First = !First;

                // need to reset view(s) since we have to poll for data
                beginResetModel();
                endResetModel();
                const QString rows = Query ? toRowsMessage(Query->sql(), Query->rowsProcessed()) : QString();
                if (Query)
                    Remarks = Query->remarks();
                RemarksSaid = !Remarks.isEmpty();
                emit firstResult(toWithRemarks(rows.isEmpty() ? tr("Statement executed") : rows, Remarks), false);
            }
        }

        if (!Query)
            return;
        if (!Query->hasMore() && Query->eof())
        {
            cleanup();
            return;
        }
    }
    catch (const toConnection::exception &str)
    {
        // the rows read so far are not the result: "all rows" refuses them
        if (Failure.isEmpty())
            Failure = str;
        bool told = false;
        if (First)
        {
            First = !First;
            emit firstResult(str, true);
            told = true;
        }
        if (ReportErrors || !told)
            Utils::toStatusMessage(str, false, ReportErrors);
        cleanup();
        return;
    }
    catch (const QString &str)
    {
        // the rows read so far are not the result: "all rows" refuses them
        if (Failure.isEmpty())
            Failure = str;
        bool told = false;
        if (First)
        {
            First = !First;
            emit firstResult(str, true);
            told = true;
        }
        if (ReportErrors || !told)
            Utils::toStatusMessage(str, false, ReportErrors);
        cleanup();
        return;
    }
}

QStringList toResultModel::mimeTypes() const
{
    QStringList types;
    types << "text/plain";
    types << "application/vnd.tomodel.list";
    return types;
}


QMimeData* toResultModel::mimeData(const QModelIndexList &indexes) const
{
    QMimeData   *mimeData = new QMimeData();
    QByteArray   encodedData;
    QDataStream  stream(&encodedData, QIODevice::WriteOnly);
    QByteArray   stringData;
    QDataStream  ss(&stringData, QIODevice::WriteOnly);

    int         valid = 0;
    QModelIndex validIndex;
    QString     text;

    // qt sends list by column (all indexes from column 1, then column
    // column2). Need to figure out the number of columns and
    // rows. It'd be awesome if we could get the selection but there's
    // no good way to do that from the model.
    int rows       = 0;
    int columns    = 0;
    int currentRow = -1;
    int currentCol = -1;

    for (const QModelIndex &index : std::as_const(indexes))
    {
        if (index.isValid())
        {
            if (index.row() > currentRow)
            {
                currentRow = index.row();
                rows++;
            }

            if (currentCol != index.column())
            {
                currentCol = index.column();
                columns++;
            }

            valid++;
            validIndex = index;
            text = data(index, Qt::DisplayRole).toString();
            ss << text;
        }
    }

    if (valid < 1)
        return 0;

    if (valid == 1)
    {
        mimeData->setText(text);

        // set row and column in data so we can try to preserve the
        // columns, if needed

        QByteArray sourceData;
        QDataStream sourceStream(&sourceData, QIODevice::WriteOnly);
        sourceStream << validIndex.row();
        sourceStream << validIndex.column();
        mimeData->setData("application/vnd.int.list", sourceData);
    }
    else
    {
        // serialize selection shape
        stream << rows;
        stream << columns;
        mimeData->setData("application/vnd.tomodel.list", encodedData + stringData);
    }

    return mimeData;
}

/*
bool toResultModel::dropMimeData(const QMimeData *data,
                                 Qt::DropAction action,
                                 int row,
                                 int column,
                                 const QModelIndex &parent)
{
    if (action == Qt::IgnoreAction)
        return true;
    if (!Editable)
        return false;
    if (column == 0)
        return false;           // can't change row number

    if(row < 0 || column < 0)
    {
        // friggen qt expects me to figure it out.  you'd think -1
        // wouldn't happen often but you'd be wrong.
        row = parent.row();
        column = parent.column();
    }

    if(row < 0)
    {
        row = addRow();
        if(row < 0)
            return false;
    }

    if (data->hasText())
    {
        // can't do anything with an item without a valid column
        if(column < 0)
        {
            if (data->hasFormat("application/vnd.int.list"))
            {
                QByteArray source = data->data("application/vnd.int.list");
                QDataStream stream(&source, QIODevice::ReadOnly);
                int sourceRow = 0;
                int sourceCol = 0;
                stream >> sourceRow;
                stream >> sourceCol;

                if(sourceCol > 0)
                    column = sourceCol;
                else
                    return false;
            }
            else
                return false;
        }

        QModelIndex ind = index(row, column);
        setData(ind, QVariant(data->text()));
        return true;
    }
    else if (data->hasFormat("application/vnd.tomodel.list"))
    {
        QByteArray source = data->data("application/vnd.tomodel.list");
        QDataStream stream(&source, QIODevice::ReadOnly);

        if (column < 0)
            column = 1;

        int rows;
        int columns;
        stream >> rows;
        stream >> columns;

        // count of rows down we've gone so far
        int counter = 0;
        while (!stream.atEnd() && column <= columnCount())
        {
            QString text;
            stream >> text;

            QModelIndex ind = index(row, column);
            setData(ind, QVariant(text));

            row++;
            counter++;
            if (counter >= rows)
            {
                row -= counter;
                counter = 0;
                column++;
            }

            if (!stream.atEnd() && row >= rowCount())
                row = addRow();

            if (column >= columnCount())
                return true;    // drop data past end of columns
        }

        return true;
    }

    return false;
}
*/

Qt::DropActions toResultModel::supportedDropActions() const
{
    return Qt::IgnoreAction;
}


int toResultModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;

    return Rows.size();
}


/**
 * Returns the data stored under the given role for the item
 * referred to by the index.
 */
QVariant toResultModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return QVariant();

    if (index.row() > Rows.size() - 1 || index.column() > Headers.size() - 1)
        return QVariant();

    try
    {
        const auto &row = Rows.at(index.row());
        if (index.column() < row.size() && row.at(index.column()).isComplexType() && property("traceBusy").toBool())
            return role == Qt::DisplayRole ? QVariant(tr("Waiting for SQL Trace…")) : QVariant();
        return present(row, index.column(), role, Headers);
    }
    TOCATCH

    return QVariant();
}

QVariant toResultModel::present(const toQueryAbstr::Row &row, int column, int role, const HeaderList &headers)
{
    if (column >= row.size() || column >= headers.size())
        return QVariant();
    toQValue const &data = row.at(column);

    toRowDesc rowDesc = row[0].getRowDesc();
    QFont fontRet;

    switch (role)
    {
        case Qt::ToolTipRole:
            if (data.isNull())
                return data.toQVariant();
            if (data.isComplexType())
            {
                toQValue::complexType *i = data.toQVariant().value<toQValue::complexType*>();
                return QVariant(i->tooltipData());
            }
            return data.toQVariant();
        case Qt::EditRole:
            if (data.isComplexType())
            {
                toQValue::complexType *i = data.toQVariant().value<toQValue::complexType*>();
                return QVariant(i->editData());
            }
            return QVariant(data.editData());
        case Qt::DisplayRole:
            if (data.isComplexType())
            {
                toQValue::complexType *i = data.toQVariant().value<toQValue::complexType*>();
                return QVariant(i->displayData());
            }
            if (column == 0)
                return QVariant(rowDesc.key);
            return QVariant(data.displayData());
        // NULL values are dimmed and in italics, on the normal background
        case Qt::ForegroundRole:
            if (data.isNull() && column != 0)
                return QVariant(Utils::toNullColor());
            return QVariant();
        case Qt::BackgroundRole:
            if (column == 0)
            {
                return QPalette().color(QPalette::Window);
            }
            return QVariant();
        case Qt::TextAlignmentRole:
            return (int)headers.at(column).align;
        case Qt::UserRole:
            return data.toQVariant();
        case Qt::FontRole:
            if (rowDesc.status == REMOVED)
                fontRet.setStrikeOut(true);
            else if (rowDesc.status == ADDED)
                fontRet.setBold(true);
            else if (rowDesc.status == MODIFIED)
                fontRet.setItalic(true);
            if (data.isNull() && column != 0)
                fontRet.setItalic(true);
            return fontRet;
        default:
            return QVariant();
    }
}

QVariant toResultModel::data(int row, int column, int role) const
{
    QModelIndex ind = index(row, column);
    return data(ind, role);
}


QVariant toResultModel::data(int row, QString column) const
{
    int c;
    for (c = 0; c < Headers.size(); c++)
    {
        if (Headers[c].name_orig == column)
            break;
    }

    if (c < Headers.size())
        return data(row, c);
    return QVariant();
}


/**
 * Returns the data for the given role and section in the header
 * with the specified orientation.
 *
 */
QVariant toResultModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation == Qt::Horizontal)
    {
        if (!HeadersRead)
            return QVariant();

        if (section > Headers.size() - 1)
            return QVariant();

        if (role == Qt::DisplayRole)
            return Headers[section].name;
        else if (role == Qt::UserRole)
            return Headers[section].datatype;
        else if (role == Qt::ToolTipRole && FromCache && section == 1)
            return tr("From the list of this schema that TOra read earlier. Refresh reads it from the database.");
        // a heading stands on the side its values are on
        else if (role == Qt::TextAlignmentRole)
            return int(Headers[section].align | Qt::AlignVCenter);
        else
            return QVariant();
    }

    if (orientation == Qt::Vertical)
    {
        if (role == Qt::DisplayRole)
            return section + 1;
        else if (role == Qt::ForegroundRole)
        {
            if (section < 0 || section >= Rows.size())
                return QVariant();
            toRowDesc rowDesc = Rows[section][0].getRowDesc();
            switch (rowDesc.status)
            {
                case REMOVED:
                    return QBrush(Qt::red);
                case ADDED:
                    return QBrush(Qt::green);
                case MODIFIED:
                    return QBrush(Qt::blue);
                case EXISTED:
                default:
                    return QVariant();
            }
        }
    }

    return QVariant();
}

bool toResultModel::setHeaderData(int section,
                                  Qt::Orientation orientation,
                                  const QVariant & value,
                                  int role)
{
    if (role != Qt::DisplayRole)
        return false;

    if (orientation != Qt::Horizontal)
        return false;

    Headers[section].name = value.toString();
    Headers[section].name_orig = value.toString();
    return true;
}

void toResultModel::receiveHeaders(toEventQuery*)
{
    if (HeadersRead)
        return;
    if (!Query)
        return;

    // always add the number column. this makes adjusting for it in
    // the row data easier. it is not always displayed.
    struct HeaderDesc d;
    d.name     = "#";
    d.name_orig = d.name;
    d.align    = Qt::AlignRight;
    d.datatype = "INT";
    Headers.append(d);

    toQColumnDescriptionList desc = Query->describe();
    for (toQColumnDescriptionList::iterator i = desc.begin(); i != desc.end(); i++)
    {
        struct HeaderDesc d;

        d.name = (*i).Name;
        d.name_orig = d.name;
        if (ReadableColumns)
            Utils::toReadableColumn(d.name);

        d.datatype = (*i).Datatype;

        d.nullAllowed = (*i).Null;
        d.rounded = (*i).Rounded;
        d.unread = (*i).Unread;

        // AlignTop is used here to prevent Vert. centering of
        // data if there are more rows in the cell (CLOB etc.).
        // AlignVCenter makes it unreadable in this case. -- Petr Vanek
        if ((*i).AlignRight)
            d.align = Qt::AlignRight | Qt::AlignTop; //Qt::AlignVCenter;
        else
            d.align = Qt::AlignLeft | Qt::AlignTop; //Qt::AlignVCenter;
        // a tool's statement marks a column of counts with a dash before its
        // heading: it stands on the right, and the dash is not shown
        if (ReadableColumns && d.name.size() > 1 && d.name.startsWith('-'))
        {
            d.name = d.name.mid(1);
            d.align = Qt::AlignRight | Qt::AlignTop;
        }

        Headers.append(d);
    }

    HeadersRead = true;
}


/**
 * Returns the number of columns for the children of the given
 * parent. When the parent is valid it means that rowCount is
 * returning the number of children of parent.
 */
int toResultModel::columnCount(const QModelIndex &parent) const
{
    Q_UNUSED(parent);
    return Headers.size();
}


bool toResultModel::canFetchMore(const QModelIndex &parent) const
{
    Q_UNUSED(parent);

    // sometimes the view calls this before the query has even
    // run.
    if (First)
        return false;

    if (Query && Query->hasMore())
        return true;
    if (Query)
        return !Query->eof();
    return false;
}


void toResultModel::receiveData(toEventQuery*)
{
    if (ReadAll)
    {
        MaxRows = -1;
        slotReadData();
    }
    else if (Rows.size() < MaxRows)
    {
        QModelIndex ind;
        fetchMore(ind);
    }
}

void toResultModel::slotFetchLast(toEventQuery*q, unsigned long rows)
{
	if (Query && q == Query)
		Remarks = Query->remarks();
	if (Query && q == Query && Query->rowsProcessed() > 0)
		emit lastResult(toWithRemarks(toRowsMessage(Query->sql(), Query->rowsProcessed()), Remarks), false);
	receiveData(q);
	// told with the statement's end, after its first rows were shown
	if (!First && !RemarksSaid && !Remarks.isEmpty())
	{
		RemarksSaid = true;
		emit remarked(Remarks);
	}
	// every row was taken before the end was told (a number of rows that
	// is a multiple of the fetch size): nothing above reads again, and the
	// result would never count as read to its end
	if (Query && q == Query && !Query->hasMore() && Query->eof())
		cleanup();
}

void toResultModel::fetchMore(const QModelIndex &parent)
{
    Q_UNUSED(parent);

    // sometimes the view calls this before the query has even
    // run. don't actually increase max until we've hit it.
    if (MaxRows < 0 || MaxRows <= Rows.size())
        MaxRows += MaxRowsToAdd;

    if (Query)
        Query->requestMore();
    slotReadData();
}


Qt::ItemFlags toResultModel::flags(const QModelIndex &index) const
{
    Qt::ItemFlags defaultFlags = QAbstractTableModel::flags(index);
    Qt::ItemFlags fl = Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled;

    if (index.column() == 0)
        return fl;              // row number column

    if (!index.isValid() || index.row() >= Rows.size())
    {
        return defaultFlags;
    }

    toQueryAbstr::Row const& row = Rows.at(index.row());
    if (index.column() >= row.size())
        return defaultFlags;

    toQValue const &data = row.at(index.column());
    if (data.isComplexType())
    {
        return ( defaultFlags | fl ) & ~Qt::ItemIsEditable;
    }

    fl |= defaultFlags;

    //Check the status of current record
    toRowDesc rowDesc = row.at(0).getRowDesc();
    if (rowDesc.status == REMOVED)
        fl &= ~Qt::ItemIsEditable;
    return fl;
}


void toResultModel::setAlignment(int col, Qt::AlignmentFlag fl)
{
    Headers[col].align = fl;
}


void toResultModel::sort(int column, Qt::SortOrder order)
{
    if (column < 0 || column > Headers.size() - 1)
        return;

    // Do nothing if data was already sorted in the requested way
    if (SortedOnColumn == column &&
            SortedOrder == order)
        return;

    const QList<int> from = sortedOrder(Rows, column, order);
    if (from.size() != Rows.size())
        return;
    // rows move: the views keep their selection and current cell on the
    // rows they were on
    emit layoutAboutToBeChanged(QList<QPersistentModelIndex>(), QAbstractItemModel::VerticalSortHint);
    QList<int> to(from.size());
    toQueryAbstr::RowList sorted;
    sorted.reserve(from.size());
    for (int now = 0; now < from.size(); now++)
    {
        to[from.at(now)] = now;
        // (a copy of a row shares its values: none of them is copied)
        sorted.append(Rows.at(from.at(now)));
    }
    const QModelIndexList before = persistentIndexList();
    QModelIndexList after;
    after.reserve(before.size());
    for (const QModelIndex &index : before)
        after << (index.row() < to.size() ? createIndex(to.at(index.row()), index.column()) : QModelIndex());
    Rows = sorted;
    Reordered = true;
    changePersistentIndexList(before, after);
    SortedOnColumn = column;
    SortedOrder = order;
    emit layoutChanged(QList<QPersistentModelIndex>(), QAbstractItemModel::VerticalSortHint);
}


// The place each row comes from, in the order asked for. Rows with the same
// value keep their order ascending and turn around descending, so that
// consecutive clicks reverse the entire grid.
QList<int> toResultModel::sortedOrder(const toQueryAbstr::RowList &rows, int column, Qt::SortOrder order)
{
    const int count = int(rows.size());
    QList<int> from(count);
    for (int i = 0; i < count; i++)
        from[i] = i;
    // 0th column contains row description (including row number)
    if (column == 0)
        std::stable_sort(from.begin(), from.end(), [&rows](int left, int right)
        {
            return rows.at(left).at(0).getRowDesc().key < rows.at(right).at(0).getRowDesc().key;
        });
    else
    {
        // (a short row has no value there: as an empty one)
        QList<toValueOrder::Key> keys;
        keys.reserve(count);
        for (const toQueryAbstr::Row &row : rows)
            keys << (column < row.size() ? row.at(column).sortKey() : toValueOrder::Key());
        std::stable_sort(from.begin(), from.end(), [&keys](int left, int right)
        {
            return toValueOrder::compare(keys.at(left), keys.at(right)) < 0;
        });
    }
    if (order == Qt::DescendingOrder)
        std::reverse(from.begin(), from.end());
    return from;
}

toQueryAbstr::RowList& toResultModel::getRawData(void)
{
    return Rows;
}

void toResultModel::setInitialRows(int r)
{
    MaxRows = r;
}
