// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "tools/tostoragedata.h"

#include "core/tosql.h"

using namespace toStorageSpace;

static toSQL SQLFiles("toStorageReader:Files",
                      "SELECT file_id, file_name, bytes, blocks, 0, online_status\n"
                      "  FROM sys.dba_data_files WHERE tablespace_name = :t1<char[129]>\n"
                      " UNION ALL\n"
                      "SELECT file_id, file_name, bytes, blocks, 1, status\n"
                      "  FROM sys.dba_temp_files WHERE tablespace_name = :t2<char[129]>\n"
                      " ORDER BY 5, 1",
                      "The files of a tablespace: id, name, bytes, blocks, 1 for a temporary file, its status",
                      "",
                      "Oracle");

static toSQL SQLTypes("toStorageReader:Types",
                      "SELECT segment_type, SUM(bytes), COUNT(*)\n"
                      "  FROM sys.dba_segments WHERE tablespace_name = :t1<char[129]>\n"
                      " GROUP BY segment_type",
                      "The segments of a tablespace summed by type: type, bytes, count",
                      "",
                      "Oracle");

static toSQL SQLLargest("toStorageReader:Largest",
                        "SELECT owner, segment_name, partition_name, segment_type, bytes\n"
                        "  FROM (SELECT owner, segment_name, partition_name, segment_type, bytes\n"
                        "          FROM sys.dba_segments WHERE tablespace_name = :t1<char[129]>\n"
                        "         ORDER BY bytes DESC, owner, segment_name, partition_name)\n"
                        " WHERE ROWNUM <= 50",
                        "The fifty largest segments of a tablespace, largest first",
                        "",
                        "Oracle");

static toSQL SQLFree("toStorageReader:Free",
                     "SELECT file_id, block_id, blocks, bytes\n"
                     "  FROM sys.dba_free_space WHERE tablespace_name = :t1<char[129]>",
                     "The free ranges of a tablespace: file, first block, blocks, bytes",
                     "",
                     "Oracle");

// The list of extents is slow on a large database, so this runs only when asked for
static toSQL SQLLast("toStorageReader:Last",
                     "SELECT owner, segment_name, partition_name, segment_type, block_id + blocks - 1\n"
                     "  FROM (SELECT owner, segment_name, partition_name, segment_type, block_id, blocks\n"
                     "          FROM sys.dba_extents WHERE file_id = :f1<int>\n"
                     "         ORDER BY block_id DESC)\n"
                     " WHERE ROWNUM = 1",
                     "The extent that lies last in a file: owner, segment, partition, type, its last block",
                     "",
                     "Oracle");

namespace
{
    qint64 whole(toEventQuery *query)
    {
        return qint64(query->readValue().toDouble());
    }

    QString text(toEventQuery *query)
    {
        const toQValue value = query->readValue();
        return value.isNull() ? QString() : (QString)value;
    }
}

toStorageReader::toStorageReader(QObject *parent)
    : QObject(parent)
{
}

toStorageReader::~toStorageReader()
{
    clear();
}

void toStorageReader::clear()
{
    ++Round;
    if (Running)
    {
        Running->stop();
        Running->deleteLater();
    }
    Running = nullptr;
    stopLast();
    Step = Idle;
    Shown = Picture();
    Ranges.clear();
    Sums.clear();
    FreeKnown = false;
    FreeSaid.clear();
}

void toStorageReader::read(toConnection &connection, const QString &tablespace)
{
    clear();
    Where = &connection;
    Shown.tablespace = tablespace;
    next(Files);
}

// One statement; `over` gets nothing when it ended well and the database's words when it did not.
// An answer for a tablespace no longer wanted is dropped.
void toStorageReader::run(const QString &sql, int binds, std::function<void(toEventQuery *)> row,
                          std::function<void(const QString &)> over)
{
    toQueryParams params;
    for (int i = 0; i < binds; ++i)
        params << Shown.tablespace;
    const int round = Round;
    try
    {
        toEventQuery *query = new toEventQuery(this, *Where, sql, params, toEventQuery::READ_ALL);
        Running = query;
        connect(query, &toEventQuery::dataAvailable, this, [this, round, row](toEventQuery *q)
        {
            if (round != Round || q->property("over").toBool())
                return;
            try
            {
                while (q->hasMore())
                    row(q);
            }
            catch (...)
            {
            }
        });
        // a statement that fails says so and then says that it is over: it ends here once
        connect(query, &toEventQuery::error, this, [this, round, over](toEventQuery *q, const toConnection::exception &why)
        {
            q->deleteLater();
            if (round != Round || q->property("over").toBool())
                return;
            q->setProperty("over", true);
            const QString said = QString(why).trimmed();
            over(said.isEmpty() ? tr("The database refused the statement.") : said);
        });
        connect(query, &toEventQuery::done, this, [this, round, over](toEventQuery *q)
        {
            q->deleteLater();
            if (round != Round || q->property("over").toBool())
                return;
            q->setProperty("over", true);
            over(QString());
        });
        query->start();
    }
    catch (const QString &why)
    {
        over(why);
    }
    catch (...)
    {
        over(tr("The statement could not be started."));
    }
}

void toStorageReader::next(What step)
{
    Step = step;
    if (!Where)
        Step = Idle;
    switch (Step)
    {
        case Idle:
            emit finished();
            return;
        case Files:
            run(toSQL::string(SQLFiles, *Where), 2, [this](toEventQuery *q)
            {
                DataFile file;
                file.id = int(whole(q));
                file.name = text(q);
                file.bytes = whole(q);
                file.blocks = whole(q);
                file.temporary = whole(q) != 0;
                const QString status = text(q).trimmed().toUpper();
                file.offline = status == QLatin1String("OFFLINE") || status == QLatin1String("SYSOFF") || status == QLatin1String("RECOVER");
                Shown.files << file;
            }, [this](const QString &why)
            {
                if (!why.isEmpty())
                    Shown.files.clear();        // half a list would read as a smaller tablespace
                Shown.total = 0;
                Shown.temporary = !Shown.files.isEmpty();
                for (const DataFile &file : Shown.files)
                {
                    Shown.total += file.bytes;
                    Shown.temporary = Shown.temporary && file.temporary;
                }
                if (!why.isEmpty())
                {
                    // without its files there is nothing to hang the rest on
                    Shown.kindsSaid = Shown.segmentsSaid = FreeSaid = why;
                    emit changed();
                    next(Idle);
                    return;
                }
                if (Shown.files.isEmpty())
                {
                    // nothing to hang the rest on, and nothing more to ask
                    emit changed();
                    next(Idle);
                    return;
                }
                if (Shown.temporary)
                {
                    // a temporary tablespace holds no lasting segments and lists no free ranges:
                    // its space is handed out and taken back as statements sort and join
                    Shown.kindsSaid = Shown.segmentsSaid =
                        tr("A temporary tablespace holds no lasting segments.");
                    FreeSaid = tr("The space of a temporary file is handed out while statements run; it has no list of free ranges.");
                    emit changed();
                    next(Idle);
                    return;
                }
                emit changed();
                next(Types);
            });
            return;
        case Types:
            run(toSQL::string(SQLTypes, *Where), 1, [this](toEventQuery *q)
            {
                TypeSum sum;
                sum.type = text(q);
                sum.bytes = whole(q);
                sum.segments = whole(q);
                Sums << sum;
            }, [this](const QString &why)
            {
                if (why.isEmpty())
                {
                    Shown.kindsKnown = true;
                    Shown.kinds = byKind(Sums);
                    Shown.segmentCount = 0;
                    for (const TypeSum &sum : Sums)
                        Shown.segmentCount += sum.segments;
                }
                else
                {
                    Sums.clear();
                    Shown.kindsSaid = why;
                }
                emit changed();
                next(Largest);
            });
            return;
        case Largest:
            run(toSQL::string(SQLLargest, *Where), 1, [this](toEventQuery *q)
            {
                Segment segment;
                segment.owner = text(q);
                segment.name = text(q);
                segment.partition = text(q);
                segment.type = text(q);
                segment.bytes = whole(q);
                Shown.segments << segment;
            }, [this](const QString &why)
            {
                if (why.isEmpty())
                    Shown.segmentsKnown = true;
                else
                {
                    Shown.segments.clear();
                    Shown.segmentsSaid = why;
                }
                emit changed();
                next(Free);
            });
            return;
        case Free:
            run(toSQL::string(SQLFree, *Where), 1, [this](toEventQuery *q)
            {
                const int file = int(whole(q));
                FreeRange range;
                range.block = whole(q);
                range.blocks = whole(q);
                range.bytes = whole(q);
                Ranges[file] << range;
            }, [this](const QString &why)
            {
                if (why.isEmpty())
                {
                    FreeKnown = true;
                    Shown.free = 0;
                    for (DataFile &file : Shown.files)
                    {
                        // an offline file has no rows in the list: not known, which is not "full"
                        if (file.offline)
                        {
                            Shown.free = -1;
                            continue;
                        }
                        file.freeBytes = freeOf(file.id).bytes;
                        if (Shown.free >= 0)
                            Shown.free += file.freeBytes;
                    }
                }
                else
                {
                    Ranges.clear();
                    FreeSaid = why;
                }
                emit changed();
                next(Idle);
            });
            return;
    }
}

DataFile toStorageReader::file(int id) const
{
    for (const DataFile &file : Shown.files)
        if (file.id == id)
            return file;
    return DataFile();
}

FileFree toStorageReader::freeOf(int id, QString *said) const
{
    const DataFile which = file(id);
    const bool known = FreeKnown && !which.offline;
    if (said)
        *said = known ? QString()
                : which.offline && FreeKnown ? tr("This file is offline: the database does not list its free space.")
                : FreeSaid;
    return toStorageSpace::freeOf(known ? Ranges.value(id) : QList<FreeRange>(), which.blocks, which.bytes, known);
}

void toStorageReader::askLast(int id)
{
    stopLast();
    if (!Where)
        return;
    LastFile = id;
    try
    {
        toEventQuery *query = new toEventQuery(this, *Where, toSQL::string(SQLLast, *Where),
                                               toQueryParams() << QString::number(id), toEventQuery::READ_ALL);
        Last = query;
        connect(query, &toEventQuery::dataAvailable, this, [this, id](toEventQuery *q)
        {
            if (q != Last)
                return;
            try
            {
                QString said;
                while (q->hasMore())
                {
                    const QString owner = text(q), name = text(q), partition = text(q), type = text(q);
                    const qint64 block = whole(q);
                    said = tr("%1.%2%3 (%4) ends at block %L5.")
                           .arg(owner, name, partition.isEmpty() ? QString() : QStringLiteral(" ") + partition,
                                type.toLower()).arg(block);
                }
                if (!said.isEmpty())
                    q->setProperty("said", said);
            }
            catch (...)
            {
            }
        });
        connect(query, &toEventQuery::error, this, [this, id](toEventQuery *q, const toConnection::exception &why)
        {
            q->deleteLater();
            if (q != Last)
                return;
            Last = nullptr;
            LastFile = 0;
            emit lastAnswered(id, QString(why).trimmed());
        });
        connect(query, &toEventQuery::done, this, [this, id](toEventQuery *q)
        {
            q->deleteLater();
            if (q != Last)
                return;
            Last = nullptr;
            LastFile = 0;
            const QString said = q->property("said").toString();
            emit lastAnswered(id, said.isEmpty() ? tr("No segment has an extent in this file.") : said);
        });
        query->start();
    }
    catch (const QString &why)
    {
        Last = nullptr;
        LastFile = 0;
        emit lastAnswered(id, why);
    }
}

void toStorageReader::stopLast()
{
    if (Last)
    {
        toEventQuery *query = Last;
        Last = nullptr;
        query->stop();
        query->deleteLater();
    }
    LastFile = 0;
}
