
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

#include "tools/toresultextent.h"
#include "tools/toflowchartpalette.h"

#include "core/tosql.h"
#include "core/utils.h"
#include "core/toeventquery.h"

#include <QProgressDialog>
#include <QtCore/QCoreApplication>
#include <QtGui/QPainter>
#include "tools/toresulttableview.h"
#include "tools/toextentview.h"

#include <QtCore/QRegularExpression>
#include <QtCore/QSignalBlocker>
#include <QtWidgets/QScrollArea>

static toSQL SQLListExtents("toResultStorage:ListExtents",
                            "SELECT * \n"
                            "  FROM SYS.DBA_EXTENTS WHERE OWNER = :f1<char[101]> AND SEGMENT_NAME = :f2<char[101]>\n"
                            " ORDER BY block_id",
                            "List the extents of a table in a schema.",
                            "" ,
                            "Oracle");

static toSQL SQLObjectsFile("toStorageExtent:ObjectsFile",
                            "SELECT owner,\n"
                            "       segment_name,\n"
                            "       partition_name,\n"
                            "       file_id,\n"
                            "       block_id,\n"
                            "       blocks\n"
                            "  FROM sys.dba_extents\n"
                            " WHERE tablespace_name = :tab<char[101]>\n"
                            "   AND file_id = :fil<int>",
                            "Get objects in a datafile, must have same columns and binds",
                            "0800");

static toSQL SQLObjectsTablespace("toStorageExtent:ObjectsTablespace",
                                  "SELECT owner,\n"
                                  "       segment_name,\n"
                                  "       partition_name,\n"
                                  "       file_id,\n"
                                  "       block_id,\n"
                                  "       blocks\n"
                                  "  FROM sys.dba_extents WHERE tablespace_name = :tab<char[101]>",
                                  "Get objects in a tablespace, must have same columns and binds",
                                  "0800");

static toSQL SQLTableTablespace("toStorageExtent:TableTablespace",
                                "SELECT MAX(tablespace_name)\n"
                                "  FROM (SELECT tablespace_name FROM sys.all_all_tables\n"
                                "         WHERE owner = :own<char[101]> AND table_name = :tab<char[101]>\n"
                                "        UNION\n"
                                "        SELECT i.tablespace_name\n"
                                "          FROM sys.all_indexes i,\n"
                                "               sys.all_constraints c,\n"
                                "               sys.all_all_tables t\n"
                                "         WHERE t.owner = :own<char[101]> AND t.table_name = :tab<char[101]>\n"
                                "           AND i.table_name = t.table_name AND i.owner = t.owner\n"
                                "           AND c.constraint_name = i.index_name AND c.owner = i.owner\n"
                                "           AND c.constraint_type = 'P')",
                                "Get the tablespace of a table");

static toSQL SQLExtentFiles("toResultExtent:Files",
                            "SELECT file_id, file_name, blocks, bytes\n"
                            "  FROM sys.dba_data_files\n"
                            " WHERE file_id IN (SELECT file_id FROM sys.dba_extents\n"
                            "                    WHERE owner = :f1<char[101]> AND segment_name = :f2<char[101]>)\n"
                            " ORDER BY file_id",
                            "The data files an object's extents lie in: id, name, blocks, bytes",
                            "",
                            "Oracle");

// A column of the extents' list by its dictionary name without the underscore
static int extentColumn(const QAbstractItemModel *rows, const char *name)
{
    for (int column = 0; rows && column < rows->columnCount(); ++column)
        if (rows->headerData(column, Qt::Horizontal).toString().remove(QLatin1Char(' ')).remove(QLatin1Char('_'))
                .compare(QLatin1String(name), Qt::CaseInsensitive) == 0)
            return column;
    return -1;
}

static qint64 wholeNumber(const QModelIndex &cell)
{
    QString digits = cell.data(Qt::EditRole).toString();
    if (const int point = digits.indexOf(QLatin1Char('.')); point >= 0)
        digits.truncate(point);
    digits.remove(QRegularExpression(QStringLiteral("[^0-9-]")));
    return digits.toLongLong();
}

static toSQL SQLFileBlocks("toStorageExtent:FileSize",
                           "SELECT file_id,blocks FROM sys.dba_data_files\n"
                           " WHERE tablespace_name = :tab<char[101]>\n"
                           "   AND file_id = :fil<int>\n"
                           " ORDER BY file_id",
                           "Get blocks for datafiles, must have same columns and binds");

static toSQL SQLTablespaceBlocks("toStorageExtent:TablespaceSize",
                                 "SELECT file_id,blocks FROM sys.dba_data_files\n"
                                 " WHERE tablespace_name = :tab<char[101]>"
                                 " ORDER BY file_id",
                                 "Get blocks for tablespace datafiles, must have same columns and binds");

toResultExtent::toResultExtent(QWidget *parent, const char *name)
    : QSplitter(Qt::Vertical, parent)
{
    setObjectName(name);
    QScrollArea *above = new QScrollArea(this);
    above->setObjectName("extentScroll");
    above->setFrameShape(QFrame::NoFrame);
    above->setWidgetResizable(true);
    above->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    View = new toExtentView(above);
    above->setWidget(View);
    List = new toResultTableView(true, false, this);
    List->setSQL(SQLListExtents);
    // the view is drawn from every row
    List->setReadAll(true);

    setChildrenCollapsible(false);
    setStretchFactor(0, 0);
    setStretchFactor(1, 1);

    connect(List, &toResultTableView::done, this, [this]() { Listed = true; draw(); });
    // a row of the list is the extent marked above, and the other way round
    connect(List, qOverload<>(&toResultTableView::selectionChanged), this, &toResultExtent::fromList);
    connect(View, &toExtentView::extentChosen, this, [this](int id)
    {
        QAbstractItemModel *rows = List->model();
        const int column = extentColumn(rows, "extentid");
        if (!rows || column < 0 || id < 0)
            return;
        for (int row = 0; row < rows->rowCount(); ++row)
            if (wholeNumber(rows->index(row, column)) == id)
            {
                const QSignalBlocker quiet(List);
                List->selectRow(row);
                List->scrollTo(rows->index(row, column), QAbstractItemView::PositionAtCenter);
                break;
            }
    });
}

void toResultExtent::fromList()
{
    QAbstractItemModel *rows = List->model();
    const int column = extentColumn(rows, "extentid");
    const QModelIndex current = List->currentIndex();
    if (rows && column >= 0 && current.isValid() && List->selectionModel() && List->selectionModel()->hasSelection())
        View->chooseExtent(int(wholeNumber(rows->index(current.row(), column))));
}

// The list is read and the files are known or given up: the view is drawn
void toResultExtent::draw()
{
    if (!Listed || !FilesKnown)
        return;
    QAbstractItemModel *rows = List->model();
    QList<toExtents::Extent> extents;
    if (rows)
    {
        const int id = extentColumn(rows, "extentid"), file = extentColumn(rows, "fileid"), block = extentColumn(rows, "blockid"),
                  bytes = extentColumn(rows, "bytes"), blocks = extentColumn(rows, "blocks"), partition = extentColumn(rows, "partitionname");
        for (int row = 0; id >= 0 && file >= 0 && block >= 0 && bytes >= 0 && blocks >= 0 && row < rows->rowCount(); ++row)
        {
            toExtents::Extent one;
            one.id = int(wholeNumber(rows->index(row, id)));
            one.file = int(wholeNumber(rows->index(row, file)));
            one.block = wholeNumber(rows->index(row, block));
            one.bytes = wholeNumber(rows->index(row, bytes));
            one.blocks = wholeNumber(rows->index(row, blocks));
            if (partition >= 0)
                one.partition = rows->index(row, partition).data(Qt::EditRole).toString();
            // (a partitioned object numbers the extents of each partition from 0: the row tells them apart)
            if (partition >= 0 && !one.partition.isEmpty())
                one.id = row;
            extents << one;
        }
    }
    QList<toExtents::File> files;
    for (const QVariantList &row : std::as_const(FileRows))
    {
        toExtents::File one;
        one.id = row.value(0).toInt();
        one.name = row.value(1).toString();
        one.blocks = row.value(2).toLongLong();
        one.bytes = row.value(3).toLongLong();
        files << one;
    }
    View->setExtents(extents, files);
    // the drawing as high as it needs, the list the rest
    const int needs = View->sizeHint().height() + 6;
    if (height() > needs + 80)
        setSizes({ needs, height() - needs });
}

bool toResultExtent::canHandle(const toConnection &conn)
{
    return conn.providerIs("Oracle");
}

void toResultExtent::query(const QString &sql, toQueryParams const& params)
{
    try
    {
        if (!handled())
            return ;

        if (!setSqlAndParams(sql, params))
            return ;

        toQueryParams::const_iterator i = params.begin();
        if (i == params.end())
            return ;
        QString owner = (QString)*i;

        i++;
        if (i == params.end())
            return ;
        QString table = (QString)*i;

        Listed = FilesKnown = false;
        FileRows.clear();
        View->setObject(owner, table);
        // the object before must not stay drawn under this one's name while its extents are read
        View->setExtents({}, {});
        View->setSaid(tr("Reading the extents of %1...").arg(table));
        List->refreshWithParams(toQueryParams() << owner << table);

        delete Files;
        Files = new toEventQuery(this, connection(), toSQL::string(SQLExtentFiles, connection()),
                                 toQueryParams() << owner << table, toEventQuery::READ_ALL);
        connect(Files, &toEventQuery::dataAvailable, this, [this](toEventQuery *query)
        {
            try
            {
                while (query == Files && query->hasMore())
                {
                    QVariantList row;
                    for (int column = 0; column < 4; ++column)
                        row << QVariant((QString) query->readValue());
                    FileRows << row;
                }
            }
            TOCATCH
        });
        // a login that may not read the list of files: the view says the sizes are not known
        connect(Files, &toEventQuery::error, this, [this](toEventQuery *query, const toConnection::exception &)
        {
            if (query != Files)
                return;
            FileRows.clear();
            FilesKnown = true;
            draw();
        });
        connect(Files, &toEventQuery::done, this, [this](toEventQuery *query)
        {
            if (query == Files)
            {
                FilesKnown = true;
                draw();
            }
            query->deleteLater();
        });
        Files->start();
    }
    TOCATCH
}

void toResultExtent::clearData()
{
    List->clearData();
    Listed = FilesKnown = false;
    View->setExtents({}, {});
    View->setSaid(QString());
}

toStorageExtent::extentName::extentName(const QString &owner, const QString &table,
                                        const QString &partition, int size)
    : Owner(owner), Table(table), Partition(partition)
{
    Size = size;
}

bool toStorageExtent::extentTotal::operator < (const toStorageExtent::extentTotal &ext) const
{
    if (fileView )
    {
        if (LastBlock < ext.LastBlock)
            return true;
        return false;
    }
    else
    {
        if (Owner < ext.Owner)
            return true;
        if (Owner > ext.Owner)
            return false;
        if (Table < ext.Table)
            return true;
        if (Table > ext.Table)
            return false;
        if (Partition < ext.Partition)
            return true;
        return false;
    }
}

bool toStorageExtent::extentName::operator == (const toStorageExtent::extentName &ext) const
{
    return Owner == ext.Owner && Table == ext.Table && (Partition == ext.Partition || ext.Partition.isNull());
}

toStorageExtent::extent::extent(const QString &owner, const QString &table,
                                const QString &partition,
                                int file, int block, int size)
    : extentName(owner, table, partition, size)
{
    File = file;
    Block = block;
}

bool toStorageExtent::extent::operator < (const toStorageExtent::extent &ext) const
{
    if (File < ext.File)
        return true;
    if (File > ext.File)
        return false;
    if (Block < ext.Block)
        return true;
    return false;
}

bool toStorageExtent::extent::operator == (const toStorageExtent::extent &ext) const
{
    return Owner == ext.Owner && Table == ext.Table && Partition == ext.Partition &&
           File == ext.File && Block == ext.Block && Size == ext.Size;
}

toStorageExtent::toStorageExtent(QWidget *parent, const char *name)
    : QWidget(parent)
    , Total(0)
{
    setObjectName(name);
    toFlowChartPalette::watch(this);
}

void toStorageExtent::highlight(const QString &owner, const QString &table,
                                const QString &partition)
{
    Highlight.Owner = owner;
    Highlight.Table = table;
    Highlight.Partition = partition;
    update();
}

void toStorageExtent::setTablespace(const QString &tablespace)
{
    fileView = false;
    try
    {
        if (Tablespace == tablespace && (Reading || !FileOffset.empty()))
            return ;
        Tablespace = tablespace;
        toConnection &conn = toConnection::currentConnection(this);
        read(conn, toSQL::string(SQLObjectsTablespace, conn), toSQL::string(SQLTablespaceBlocks, conn),
             toQueryParams() << tablespace);
    }
    TOCATCH
}

void toStorageExtent::setFile(const QString &tablespace, int file)
{
    fileView = true;
    try
    {
        Tablespace = tablespace;
        toConnection &conn = toConnection::currentConnection(this);
        read(conn, toSQL::string(SQLObjectsFile, conn), toSQL::string(SQLFileBlocks, conn),
             toQueryParams() << tablespace << QString::number(file));
    }
    TOCATCH
}

void toStorageExtent::stop()
{
    if (!Reading)
        return;
    delete Reading;
    Coming.clear();
    Said = tr("Reading the extents of %1 was stopped").arg(Tablespace);
    // not kept as read: choosing the table again reads again
    Tablespace = QString();
    update();
}

void toStorageExtent::read(toConnection &conn, const QString &extents, const QString &files, const toQueryParams &params)
{
    delete Reading;
    Extents.clear();
    Coming.clear();
    FileOffset.clear();
    Total = 0;
    Said = tr("Reading the extents of %1...").arg(Tablespace);
    update();

    Reading = new toEventQuery(this, conn, extents, params, toEventQuery::READ_ALL);
    connect(Reading, &toEventQuery::dataAvailable, this, [this](toEventQuery *query)
    {
        if (query != Reading)
            return;
        try
        {
            extent cur;
            while (query->hasMore())
            {
                cur.Owner = (QString)query->readValue();
                cur.Table = (QString)query->readValue();
                cur.Partition = (QString)query->readValue();
                cur.File = query->readValue().toInt();
                cur.Block = query->readValue().toInt();
                cur.Size = query->readValue().toInt();
                Coming.push_back(cur);
            }
            Said = tr("Reading the extents of %1... %L2 so far").arg(Tablespace).arg(qlonglong(Coming.size()));
            update();
        }
        TOCATCH
    });
    connect(Reading, &toEventQuery::error, this, [this](toEventQuery *query, const toConnection::exception &why)
    {
        if (query != Reading)
            return;
        Coming.clear();
        Said = why;
        Tablespace = QString();
        query->deleteLater();
        Reading = nullptr;
        update();
    });
    toConnection *where = &conn;
    connect(Reading, &toEventQuery::done, this, [this, where, files, params](toEventQuery *query)
    {
        if (query != Reading)
            return;
        query->deleteLater();
        Reading = nullptr;
        filesRead(where, files, params);
    });
    Reading->start();
}

void toStorageExtent::filesRead(toConnection *conn, const QString &files, const toQueryParams &params)
{
    // the files' sizes: a few rows, read the same way so that nothing waits
    try
    {
        Reading = new toEventQuery(this, *conn, files, params, toEventQuery::READ_ALL);
    }
    catch (const QString &why)
    {
        Said = why;
        update();
        return;
    }
    connect(Reading, &toEventQuery::dataAvailable, this, [this](toEventQuery *query)
    {
        if (query != Reading)
            return;
        try
        {
            while (query->hasMore())
            {
                int id = query->readValue().toInt();
                FileOffset[id] = Total;
                Total += query->readValue().toInt();
            }
        }
        TOCATCH
    });
    connect(Reading, &toEventQuery::error, this, [this](toEventQuery *query, const toConnection::exception &why)
    {
        if (query != Reading)
            return;
        Coming.clear();
        FileOffset.clear();
        Said = why;
        Tablespace = QString();
        query->deleteLater();
        Reading = nullptr;
        update();
    });
    connect(Reading, &toEventQuery::done, this, [this](toEventQuery *query)
    {
        if (query != Reading)
            return;
        query->deleteLater();
        Reading = nullptr;
        Extents.swap(Coming);
        Coming.clear();
        Extents.sort();
        Said = FileOffset.empty() ? tr("No extents to show for %1").arg(Tablespace) : QString();
        update();
    });
    Reading->start();
}

void toStorageExtent::paintEvent(QPaintEvent *)
{
    QPainter paint(this);
    const toFlowChartPalette flow(this, &paint);
    flow.prepare(&paint, rect());
    if (!Said.isEmpty())
    {
        paint.setPen(flow.active ? flow.label() : palette().color(QPalette::WindowText));
        paint.drawText(rect().adjusted(12, 12, -12, -12), Qt::AlignCenter | Qt::TextWordWrap, Said);
        return;
    }
    if ( FileOffset.empty() )
        return ;
    QFontMetrics fm = paint.fontMetrics();

    // two lines of figures and one that says what the colors mean
    const int figures = 2 * fm.lineSpacing();
    int offset = figures + fm.lineSpacing() + 2;
    // prevent the crash when user wants it smaller (by splitter)
    setMinimumHeight(offset + 20);

    // in floating point: as integers 1,000 blocks on 300 lines gave 3, not
    // 3.33 (the map ran out below the widget), fewer blocks than lines gave
    // 0 (a division by it below), and no line left for blocks divided by 0
    double lineblocks = double(Total) / (height() - offset - int(FileOffset.size()) + 1);
    if (!(lineblocks > 0))
        return;

    const QColor text = flow.active ? flow.label() : palette().color(QPalette::WindowText);
    if (!flow.active)
    {
        // free space has the color of a list's ground, the heading that of the window
        paint.fillRect(rect(), palette().base());
        paint.fillRect(0, 0, width(), offset, palette().window());
    }
    paint.setPen(text);
    paint.drawText(0, 0, width(), figures, Qt::AlignLeft | Qt::AlignTop, tr("Files: %1").arg(FileOffset.size()));
    paint.drawText(0, 0, width(), figures, Qt::AlignRight | Qt::AlignTop, tr("Extents: %1").arg(Extents.size()));
    if (!Tablespace.isNull())
        paint.drawText(0, 0, width(), figures, Qt::AlignHCenter | Qt::AlignTop, tr("Tablespace: %1").arg(Tablespace));
    paint.drawText(0, 0, width(), figures, Qt::AlignLeft | Qt::AlignBottom, tr("Blocks: %1").arg(Total));
    paint.drawText(0, 0, width(), figures, Qt::AlignRight | Qt::AlignBottom, tr("Blocks/line: %1").arg(int(lineblocks)));

    QBrush allocated(QColor("#469446")), selected(Qt::red);
    flow.tint(allocated, 0);
    flow.tint(selected, 6);

    // what the colors mean, on the heading's last line
    {
        const QString chosen = Highlight.Table.isEmpty() ? tr("the chosen object") : Highlight.Table;
        const QString names[] = { chosen, tr("other objects"), tr("free") };
        const QColor colors[] = { selected.color(), allocated.color(),
                                  flow.active ? QColor(Qt::transparent) : palette().color(QPalette::Base) };
        const int box = fm.ascent(), gap = fm.horizontalAdvance(QLatin1Char(' ')) * 3;
        int wide = 0;
        for (const QString &name : names)
            wide += box + 4 + fm.horizontalAdvance(name) + gap;
        int x = qMax(0, (width() - wide + gap) / 2);
        const int y = figures;
        for (int i = 0; i < 3; i++)
        {
            const QRect mark(x, y + (fm.lineSpacing() - box) / 2, box, box);
            paint.fillRect(mark, colors[i]);
            paint.setPen(text);
            paint.drawRect(mark.adjusted(0, 0, -1, -1));
            x += box + 4;
            paint.drawText(x, y, fm.horizontalAdvance(names[i]) + 2, fm.lineSpacing(), Qt::AlignLeft | Qt::AlignVCenter, names[i]);
            x += fm.horizontalAdvance(names[i]) + gap;
        }
    }

    // the chosen object's extents are drawn last and at least three pixels
    // large: among thousands of others a single line of them is not seen
    for (int pass = 0; pass < 2; pass++)
        for (std::list<extent>::iterator i = Extents.begin(); i != Extents.end(); i++)
        {
            const bool chosen = extentName(*i) == Highlight;
            if (chosen != (pass == 1))
                continue;
            const QColor col = (chosen ? selected : allocated).color();
            int fileo = 0;
            for (std::map<int, int>::iterator j = FileOffset.begin(); j != FileOffset.end(); j++, fileo++)
                if ((*j).first == (*i).File)
                    break;
            int block = FileOffset[(*i).File] + (*i).Block;

            int y1 = int(block / lineblocks);
            int x1 = int((block / lineblocks - y1) * width());
            block += (*i).Size;
            int y2 = int(block / lineblocks);
            int x2 = int((block / lineblocks - y2) * width());
            paint.setPen(col);
            if (y1 != y2)
            {
                paint.drawLine(x1, y1 + offset + fileo, width() - 1, y1 + offset + fileo);
                paint.drawLine(0, y2 + offset + fileo, x2 - 1, y2 + offset + fileo);
                if (y1 + 1 != y2)
                    paint.fillRect(0, y1 + 1 + offset + fileo, width(), y2 - y1 - 1, col);
            }
            else if (chosen)
                paint.fillRect(x1, y1 + offset + fileo - 1, qMax(x2 - x1 + 1, 3), 3, col);
            else
                paint.drawLine(x1, y1 + offset + fileo, x2, y2 + offset + fileo);
        }
    std::map<int, int>::iterator j = FileOffset.begin();
    j++;
    paint.setPen(flow.active ? flow.label() : QColor(Qt::black));
    int fileo = offset;
    while (j != FileOffset.end())
    {
        int block = (*j).second;
        int y1 = int(block / lineblocks);
        int x1 = int((block / lineblocks - y1) * width());
        paint.drawLine(x1, y1 + fileo, width() - 1, y1 + fileo);
        if (x1 != 0)
            paint.drawLine(0, y1 + 1 + fileo, x1 - 1, y1 + fileo + 1);
        j++;
        fileo++;
    }
}


std::list<toStorageExtent::extentTotal> toStorageExtent::objects(void)
{
    std::list<extentTotal> ret;

    for (std::list<extent>::iterator i = Extents.begin(); i != Extents.end(); i++)
    {
        bool dup = false;
        for (std::list<extentTotal>::iterator j = ret.begin(); j != ret.end(); j++)
        {
            if ((*j) == (*i))
            {
                (*j).Size += (*i).Size;
                (*j).Extents++;
                (*j).LastBlock = ( ((*j).LastBlock > (*i).Block) ? (*j).LastBlock : (*i).Block );
                dup = true;
                break;
            }
        }
        if (!dup)
            Utils::toPush(ret, extentTotal((*i).Owner, (*i).Table, (*i).Partition, (*i).Block, (*i).Size));
    }

    ret.sort();

    return ret;
}

bool toStorageExtent::fileView;
