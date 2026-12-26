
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

#include "tools/toresultstorage.h"
#include <QtCore/QRegularExpression>
#include <QtCore/QTimer>
#include "core/utils.h"
#include "core/toeventquery.h"
#include "core/toconfiguration.h"
#include "core/toglobalconfiguration.h"

#include <QtGui/QPainter>
#include <QStyledItemDelegate>
#include <QHeaderView>


// columns count
static constexpr int WaitingAfter = 500;    // ms: a list that comes at once says nothing

#define FILECOLUMNS 15
#define COLUMNS (FILECOLUMNS-2)
// order of the result columns
#define COL_NAME 0
#define COL_STATUS 1
#define COL_INFO 2
#define COL_CONTENT 3
#define COL_LOGGING 4
#define COL_SIZE 5
#define COL_FREE_UNIT 6
#define COL_FREE_PERCENT 7
#define COL_AUTOEXT 8
#define COL_USED_FREE_AUTO 9
#define COL_COALESCED 10
#define COL_MAX_FREE 11
#define COL_FREE_FRAGMENTS 12


/*! \brief Item for storage data display and sorting.
*/
class toResultStorageItem : public toResultViewItem
{
        bool AvailableGraph;
    public:
        toResultStorageItem(bool available, toTreeWidget *parent, toTreeWidgetItem *after,
                            const QString &buf = QString())
            : toResultViewItem(parent, after, buf), AvailableGraph(available)
        { }
        toResultStorageItem(bool available, toTreeWidgetItem *parent, toTreeWidgetItem *after,
                            const QString &buf = QString())
            : toResultViewItem(parent, after, buf), AvailableGraph(available)
        { }

        //! Try to guess real type of the value taken from DB
        void setSortValue(int col, const QVariant & v)
        {
            bool ok;
            qulonglong i = v.toULongLong(&ok);
            if (ok)
            {
                m_sortValues[col] = i;
                return;
            }
            double d = v.toDouble(&ok);
            if (ok)
            {
                m_sortValues[col] = d;
                return;
            }
            m_sortValues[col] = v;
        }

        //! See operator<
        QVariant sortValue(int i) const
        {
            return m_sortValues[i];
        }

        /*! Operator used for sorting. Original operator handles
          only string-based sorting. Now it supports int and double
          for numeric columns.
        */
        bool operator<(const QTreeWidgetItem &other) const
        {
            int column = treeWidget()->sortColumn();
            QVariant v(m_sortValues[column]);

            const toResultStorageItem * o = dynamic_cast<const toResultStorageItem*>(&other);
            Q_ASSERT_X(o, "cast", "only toResultStorageItem are supported");

            switch (v.typeId())
            {
                case QMetaType::ULongLong:
                    return v.toULongLong() < o->sortValue(column).toULongLong();
                case QMetaType::Int:
                    return v.toInt() < o->sortValue(column).toInt();
                case QMetaType::Double:
                    return v.toDouble() < o->sortValue(column).toDouble();
                case QMetaType::QString:
                    return v.toString() < o->sortValue(column).toString();
                default:
                    Q_ASSERT_X(0, "compare", "more comparation is not supported now");
                    break;
            };
            // never reached
            return false;
        }

    private:
        //! Store the value used for sorting for every column
        QHash<int, QVariant> m_sortValues;
};

// a styled delegate: the look's row height reaches this list
class toResultStorageItemDelegate: public QStyledItemDelegate
{
    public:
        toResultStorageItemDelegate()
        {
        }

        void paint(QPainter *painter, const QStyleOptionViewItem &option,
                   const QModelIndex & index ) const
        {
            if (index.column() == COL_USED_FREE_AUTO )
            {
                int left   = option.rect.left();
                int top    = option.rect.top();
                int width  = option.rect.width();
                int height = option.rect.height();

                QString str = index.model()->data(index, Qt::DisplayRole).toString();
                QStringList pct = str.split(QRegularExpression("/"));

                if (pct.count() == 2)
                {
                    int w_used = qBound(0, (int) (pct.at(0).toDouble() * width / 100), width);

                    // Used in a quiet color that turns to amber and to red as the
                    // room runs out, free in grey: told apart by more than red
                    // against green, and sitting in a light and a dark list
                    const double used = pct.at(0).toDouble();
                    painter->fillRect(left, top, w_used, height,
                                      QBrush(QColor(used >= 95 ? "#b24a3f" : used >= 85 ? "#b07a1e" : "#3f6f9c")));
                    painter->fillRect(left + w_used, top,
                                      width - w_used, height, QBrush(QColor("#77828f")));
                    painter->setPen(Qt::white);
                    painter->drawText(option.rect.adjusted(6, 0, -6, 0), Qt::TextSingleLine | Qt::AlignVCenter, str);
                }
                else
                {
                    QStyledItemDelegate::paint(painter, option, index);
                }
            }
            else
            {
                QStyledItemDelegate::paint(painter, option, index);
            }
        }
};

bool toResultStorage::canHandle(const toConnection &conn)
{
    return conn.providerIs("Oracle");
}

toResultStorage::toResultStorage(bool available, QWidget *parent, const char *name)
    : toResultView(false, false, parent, name), AvailableGraph(available)
{
    Unit = toConfigurationNewSingle::Instance().option(ToConfiguration::Global::SizeUnit).toString();
    setAllColumnsShowFocus(true);
    setSortingEnabled(false); // enable it after data fetch
    setRootIsDecorated(true);
    addColumn(tr("Name"));
    addColumn(tr("Status"));
    addColumn(tr("Information"));
    addColumn(tr("Contents"));
    addColumn(tr("Logging"));
    addColumn(tr("Size (%1)").arg(Unit));
    addColumn(tr("Free (%1)").arg(Unit));
    addColumn(tr("Free (%)"));
    addColumn(tr("Autoextend (%1)").arg(Unit));
    if (available)
        addColumn(tr("Used/Free"));
    else
        addColumn(tr("Available"));
    addColumn(tr("Coalesced"));
    addColumn(tr("Max free (%1)").arg(Unit));
    addColumn(tr("Free fragments"));
    setSQLName(tr("toResultStorage"));

    setColumnAlignment(COL_SIZE, Qt::AlignRight);
    setColumnAlignment(COL_FREE_UNIT, Qt::AlignRight);
    setColumnAlignment(COL_FREE_PERCENT, Qt::AlignRight);
    setColumnAlignment(COL_AUTOEXT, Qt::AlignRight);
    setColumnAlignment(COL_USED_FREE_AUTO, Qt::AlignCenter);
    setColumnAlignment(COL_COALESCED, Qt::AlignRight);
    setColumnAlignment(COL_MAX_FREE, Qt::AlignRight);
    setColumnAlignment(COL_FREE_FRAGMENTS, Qt::AlignRight);

    ShowCoalesced = false;
    OnlyFiles = false;

    Tablespaces = Files = NULL;

    setItemDelegate(new toResultStorageItemDelegate());
}

toResultStorage::~toResultStorage()
{
    delete Tablespaces;
    delete Files;
}

static toSQL SQLShowCoalesced("toResultStorage:ShowCoalesced",
                              "SELECT d.tablespace_name,\n"
                              "       d.status,\n"
                              "       d.extent_management,\n"
                              "       d.contents,\n"
                              "       d.logging,\n"
                              "       TO_CHAR(ROUND(NVL(a.tbs_size,0) / b.unit,2)),\n"
                              "       TO_CHAR(ROUND(NVL(f.free_size,0) / b.unit,2)),\n"
                              "       TO_CHAR(ROUND(NVL(f.free_size,0)/NVL(a.tbs_size,1)*100)),\n" // free%
                              "       TO_CHAR(ROUND(NVL(a.autoextend_size,0) / b.unit,2)),\n"
                              "       '-',\n"
                              "       TO_CHAR(ROUND(f.percent_extents_coalesced,1))||'%',\n"
                              "       '-',\n"
                              "       TO_CHAR(f.free_extents)\n"
                              "  FROM (SELECT :unt<int> unit FROM sys.dual) b,\n"
                              "       sys.dba_tablespaces d\n"
                              "  LEFT JOIN (SELECT tablespace_name,\n"
                              "                    SUM(bytes) tbs_size,\n"
                              "       SUM(DECODE(autoextensible,'YES',maxbytes,bytes)) autoextend_size\n"
                              "               FROM sys.dba_data_files\n"
                              "        GROUP BY tablespace_name) a\n"
                              "       ON d.tablespace_name = a.tablespace_name\n"
                              "  LEFT JOIN (SELECT tablespace_name,\n"
                              "                    total_bytes free_size,\n"
                              "                    total_extents free_extents,\n"
                              "                    percent_extents_coalesced\n"
                              "               FROM sys.dba_free_space_coalesced) f\n"
                              "       ON d.tablespace_name = f.tablespace_name\n"
                              " WHERE NOT (d.extent_management like 'LOCAL' AND d.contents like 'TEMPORARY')\n"
                              " UNION ALL\n"
                              "SELECT d.tablespace_name,\n"
                              "       d.status,\n"
                              "       d.extent_management,\n"
                              "       d.contents,\n"
                              "       d.logging,\n"
                              "       TO_CHAR(ROUND(NVL(a.tbs_size,0) / b.unit,2)),\n"
                              "       TO_CHAR(ROUND((NVL(a.usable_size,0) - NVL(f.used_size,0)) / b.unit,2)),\n"
                              "       TO_CHAR(ROUND((NVL(a.usable_size,0) - NVL(f.used_size,0))/NVL(a.tbs_size,1)*100)),\n" // free%
                              "       TO_CHAR(ROUND(NVL(a.autoextend_size,0) / b.unit,2)),\n"
                              "       '-',\n"
                              "       '-',\n"
                              "       TO_CHAR(ROUND((NVL(a.usable_size,0) - NVL(f.used_size,0)) / b.unit,2)),\n"
                              "       TO_CHAR(f.total_extents)\n"
                              "  FROM (SELECT :unt<int> unit FROM sys.dual) b,\n"
                              "       sys.dba_tablespaces d\n"
                              "  LEFT JOIN (SELECT tablespace_name,\n"
                              "                    SUM(bytes) tbs_size,\n"
                              "                    SUM(user_bytes) usable_size,\n"
                              "                    SUM(DECODE(autoextensible,'YES',maxbytes,bytes)) autoextend_size\n"
                              "               FROM sys.dba_temp_files\n"
                              "              GROUP BY tablespace_name) a\n"
                              "       ON d.tablespace_name = a.tablespace_name\n"
                              "  LEFT JOIN (SELECT tablespace_name,\n"
                              "                    SUM(bytes_used) used_size,\n"
                              "                    COUNT(1) total_extents,\n"
                              "                    MAX(bytes_cached) max_free\n"
                              "               FROM v$temp_extent_pool\n"
                              "              GROUP BY tablespace_name) f\n"
                              "       ON d.tablespace_name = f.tablespace_name\n"
                              " WHERE d.extent_management = 'LOCAL' AND d.contents = 'TEMPORARY'\n",
                              "Display storage usage of database. This includes the coalesced columns which may make the query sluggish on some DB:s. "
                              "All columns must be present in output (Should be 12)",
                              "0801");

static toSQL SQLNoShowCoalesced(
    "toResultStorage:NoCoalesced",
    "SELECT d.tablespace_name,\n"           /* 1 */
    "       d.status,\n"                /* 2 */
    "       d.extent_management,\n"         /* 3 */
    "       d.CONTENTS,\n"              /* 4 */
    "       d.LOGGING,\n"               /* 5 */
    "       TO_CHAR ( ROUND ( NVL ( s.tbs_size,\n"
    "                               0 ) / b.unit,\n"
    "                         2 ) ),\n"         /* 6 */
    "       TO_CHAR ( ROUND ( NVL ( f.free_size,\n"
    "                               0 ) / b.unit,\n"
    "                         2 ) ),\n"         /* 7 */
    "       TO_CHAR(ROUND(NVL(f.free_size,0)/NVL(s.tbs_size,1)*100)),\n" // free%
    "       TO_CHAR ( ROUND ( NVL ( s.autoextend_size,\n"
    "                               0 ) / b.unit,\n"
    "                         2 ) ),\n"         /* 8 */
    "       '-',\n"                 /* 9 */
    "       '-',\n"                 /* 10 */
    "       TO_CHAR ( ROUND ( NVL ( f.max_free,\n"
    "                               0 ) / b.unit,\n"
    "                         2 ) ),\n"         /* 11 */
    "       TO_CHAR ( f.free_extents )\n"       /* 12 */
    "  FROM ( SELECT :unt<int> unit\n"
    "           FROM sys.dual ) b,\n"
    "       sys.dba_tablespaces d,\n"
    "       ( SELECT tablespace_name,\n"
    "                SUM ( bytes ) tbs_size,\n"
    "                SUM ( DECODE ( autoextensible,\n"
    "                               'YES',\n"
    "                               maxbytes,\n"
    "                               bytes ) ) autoextend_size\n"
    "           FROM sys.dba_data_files\n"
    "          GROUP BY tablespace_name\n"
    "          UNION ALL SELECT tablespace_name,\n"
    "                SUM ( bytes ) tbs_size,\n"
    "                SUM ( DECODE ( autoextensible,\n"
    "                               'YES',\n"
    "                               maxbytes,\n"
    "                               bytes ) ) autoextend_size\n"
    "           FROM sys.dba_temp_files\n"
    "          GROUP BY tablespace_name ) s,\n"
    "       ( SELECT tablespace_name,\n"
    "                SUM ( bytes ) free_size,\n"
    "                MAX ( bytes ) max_free,\n"
    "                COUNT ( 1 ) free_extents\n"
    "           FROM sys.dba_free_space\n"
    "          GROUP BY tablespace_name\n"
    "          UNION ALL SELECT t.tablespace_name,\n"
    "                SUM ( t.user_bytes - NVL ( p.bytes_used, 0 ) ) free_size,\n"
    "                MAX ( t.user_bytes - NVL ( p.bytes_used, 0 ) ) max_free,\n"
    "                COUNT ( 1 ) free_extents\n"
    "           FROM sys.dba_temp_files t,\n"
    // the pool may hold several rows for a file: one sum each, or the file's size counts as often
    "                ( SELECT file_id, SUM ( bytes_used ) bytes_used\n"
    "                    FROM v$temp_extent_pool GROUP BY file_id ) p\n"
    "          WHERE p.file_id ( + ) = t.file_id\n"
    "          GROUP BY t.tablespace_name ) f\n"
    " WHERE d.tablespace_name = s.tablespace_name ( + )\n"
    "   AND d.tablespace_name = f.tablespace_name ( + )",
    "Display storage usage of database. This does not include the coalesced "
    "columns which may make the query sluggish on some DB:s. "
    "All columns must be present in output (Should be 12)",
    "0801");

static toSQL SQLDatafile(
    "toResultStorage:Datafile",
    "SELECT d.tablespace_name,\n"
    "       v.name,\n"
    "       v.status,\n"
    "       v.enabled,\n"
    "       ' ',\n"
    "       ' ',\n"
    "       to_char ( round ( d.bytes / b.unit,\n"
    "                         2 ) ),\n"
    "       to_char ( round ( s.bytes / b.unit,\n"
    "                         2 ) ),\n"
    "       TO_CHAR(ROUND(NVL(s.bytes,0)/NVL(d.bytes,1)*100)),\n" // free%
    "       to_char ( round ( d.maxbytes / b.unit,\n"
    "                         2 ) ),\n"
    "       '-',\n"
    "       ' ',\n"
    "       to_char ( round ( s.maxbytes / b.unit,\n"
    "                         2 ) ),\n"
    "       to_char ( s.num ),\n"
    "       NULL,\n"            // Used to fill in tablespace name
    "       v.file#\n"          // Needed by toStorage to work
    "  FROM ( SELECT :unt<int> unit\n"
    "           FROM sys.dual ) b,\n"
    "       sys.dba_data_files d\n"
    "       JOIN v$datafile v\n"
    "       ON      d.file_id = v.file#\n"
    "       LEFT JOIN\n"
    "       ( SELECT file_id,\n"
    "                NVL ( SUM ( bytes ),\n"
    "                      0 ) bytes,\n"
    "                COUNT ( 1 ) num,\n"
    "                NVL ( MAX ( bytes ),\n"
    "                      0 ) maxbytes\n"
    "           FROM sys.dba_free_space\n"
    "          GROUP BY file_id ) s\n"
    "       ON      s.file_id = d.file_id\n"
    " UNION ALL SELECT d.tablespace_name,\n"
    "       v.name,\n"
    "       v.status,\n"
    "       v.enabled,\n"
    "       ' ',\n"
    "       ' ',\n"
    "       to_char ( round ( d.bytes / b.unit,\n"
    "                         2 ) ),\n"
    "       to_char ( round ( ( d.user_bytes - NVL(t.bytes_used,0) ) / b.unit,\n"
    "                         2 ) ),\n"
    "       TO_CHAR(ROUND(NVL(d.user_bytes - NVL(t.bytes_used,0),0)/NVL(d.bytes,1)*100)),\n" // free%
    "       to_char ( round ( d.maxbytes / b.unit,\n"
    "                         2 ) ),\n"
    "       '-',\n"
    "       ' ',\n"
    "       to_char ( round ( ( d.user_bytes - NVL(t.bytes_used,0) ) / b.unit,\n"
    "                         2 ) ),\n"
    "       '1',\n"
    "       NULL,\n"
    "       v.file#\n"
    "  FROM ( SELECT :unt<int> unit\n"
    "           FROM sys.dual ) b,\n"
    "       sys.dba_temp_files d\n"
    "       JOIN v$tempfile v\n"
    "       ON      d.file_id = v.file#\n"
    "       LEFT JOIN (SELECT file_id, SUM(bytes_used) bytes_used\n"
    "                    FROM v$temp_extent_pool GROUP BY file_id) t\n"
    "       ON      t.file_id = d.file_id",
    "Display information about a datafile in a tablespace. "
    "All columns must be present in the output (Should be 14)",
    "0900");

void toResultStorage::saveSelected(void)
{
    toTreeWidgetItem *item = selectedItem();
    if (item)
    {
        if (item->parent() || OnlyFiles)
        {
            CurrentSpace = item->text(COLUMNS);
            CurrentFile = item->text(0);
        }
        else
        {
            CurrentSpace = item->text(0);
            CurrentFile = QString();
        }
    }
}

void toResultStorage::query(const QString &sql, toQueryParams const& param)
{
    Q_UNUSED(sql);
    Q_UNUSED(param);

    if (!handled() || Tablespaces || Files)
        return ;

    try
    {
        saveSelected();
        clear();

        toConnection &conn = connection();

        toQueryParams args;
        args << toQValue(Utils::toSizeDecode(Unit));

        TablespaceValues.clear();
        FileValues.clear();

        Tablespaces = new toEventQuery(this
                                       , conn
                                       , toSQL::string(ShowCoalesced ? SQLShowCoalesced : SQLNoShowCoalesced, connection())
                                       , args
                                       , toEventQuery::READ_ALL);
        // the tablespaces' data: it was connected from Files, null here, so
        // the rows of the tablespaces were never read and the tool stayed empty
        connect(Tablespaces, &toEventQuery::dataAvailable, this, &toResultStorage::receiveTablespaceData);
        connect(Tablespaces, &toEventQuery::done, this, &toResultStorage::slotDoneTablespaces);
        Tablespaces->start();

        Files = new toEventQuery(this
                                 , conn
                                 , toSQL::string(SQLDatafile, connection())
                                 , args
                                 , toEventQuery::READ_ALL);
        connect(Files, &toEventQuery::dataAvailable, this, &toResultStorage::receiveFilesData);
        connect(Files, &toEventQuery::done, this, &toResultStorage::slotDoneFiles);
        Files->start();
        Since.start();
        // a server without statistics of its dictionary takes minutes for these two
        QTimer::singleShot(WaitingAfter, viewport(), [this] { viewport()->update(); });
    }
    TOCATCH
}

QString toResultStorage::waiting() const
{
    return (Tablespaces || Files) && !topLevelItemCount() && Since.isValid() && Since.elapsed() >= WaitingAfter
           ? tr("Reading the tablespaces and their files...") : QString();
}

void toResultStorage::paintEvent(QPaintEvent *event)
{
    toResultView::paintEvent(event);
    const QString said = waiting();
    if (said.isEmpty())
        return;
    QPainter painter(viewport());
    painter.setPen(palette().color(QPalette::PlaceholderText));
    painter.drawText(viewport()->rect().adjusted(8, 8, -8, -8), Qt::AlignCenter | Qt::TextWordWrap, said);
}

void toResultStorage::updateList(void)
{
    setSortingEnabled(false); // enable it after data fetch
    clear();
    if (!OnlyFiles)
    {
        for (QStringList::iterator j = TablespaceValues.begin(); j != TablespaceValues.end();)
        {
            toResultStorageItem *tablespace = new toResultStorageItem(AvailableGraph, this, NULL);
            for (int i = 0; i < COLUMNS && j != TablespaceValues.end(); i++, j++)
            {
                if (i == COL_USED_FREE_AUTO)
                    continue;
                tablespace->setText(i, *j);
                tablespace->setSortValue(i, *j);
            }

            // The bar is of the size allocated, as Free (%) is. Measured against
            // the size the files may grow to, a full tablespace with a far limit
            // read as empty; that limit has its own column.
            double size = tablespace->text(COL_SIZE).toDouble();
            double free = tablespace->text(COL_FREE_UNIT).toDouble();
            double share = size > 0 ? qBound(0.0, free / size, 1.0) : 0.0;
            tablespace->setText(COL_USED_FREE_AUTO,
                                QString::asprintf("%#5.1f / %#5.1f%%", (1 - share) * 100, share * 100));
            tablespace->setSortValue(COL_USED_FREE_AUTO, (1 - share) * 100);

            if (CurrentSpace == tablespace->text(0))
            {
                if (CurrentFile.isEmpty())
                    tablespace->setSelected(true);
            }
        }
    }

    for (QStringList::iterator k = FileValues.begin(); k != FileValues.end();)
    {
        QString name = *k;
        k++;

        toTreeWidgetItem *file;
        toTreeWidgetItem *tablespace = NULL;
        if (OnlyFiles)
        {
            file = new toResultStorageItem(AvailableGraph, this, NULL);
        }
        else
        {
            for (tablespace = firstChild(); tablespace && tablespace->text(0) != name; tablespace = tablespace->nextSibling())
                ;
            if (!tablespace)
            {
                if (Files)
                    break;
            }
            file = new toResultStorageItem(AvailableGraph, tablespace, NULL);
        }
        for (int i = 0; i < FILECOLUMNS && k != FileValues.end(); i++, k++)
        {
            file->setText(i, *k);
            reinterpret_cast<toResultStorageItem*>(file)->setSortValue(i, *k);
        }

        file->setText(COLUMNS, name);
        reinterpret_cast<toResultStorageItem*>(file)->setSortValue(COLUMNS, name);
        if (CurrentSpace == file->text(COLUMNS) &&
                CurrentFile == file->text(0))
        {
            if (tablespace)
                tablespace->setOpen(true);
            setSelected(file, true);
        }
    }
    // by name from A on the first time; after that as the user sorted it
    if (!property("sortChosen").toBool())
    {
        setProperty("sortChosen", true);
        header()->setSortIndicator(0, Qt::AscendingOrder);
    }
    setSortingEnabled(true);
    // no name cut either
    if (const int wanted = qMin(360, sizeHintForColumn(0)); columnWidth(0) < wanted)
        setColumnWidth(0, wanted);
    // no heading cut: a column is at least as wide as its heading says
    for (int column = 1; column < columnCount(); ++column)
        if (!isColumnHidden(column))
        {
            const int wanted = header()->sectionSizeHint(column) + 8;
            if (columnWidth(column) < wanted)
                setColumnWidth(column, wanted);
        }
}

// TO_CHAR writes a number below one without its zero
static QString withLeadingZero(const QString &value)
{
    if (value.startsWith('.'))
        return '0' + value;
    if (value.startsWith("-."))
        return "-0" + value.mid(1);
    return value;
}

void toResultStorage::receiveTablespaceData(toEventQuery*)
{
    try
    {
        if (!Utils::toCheckModal(this))
            return;

        int cols = Tablespaces->describe().size();
        while (Tablespaces->hasMore())
        {
            for (int i = 0; i < cols && !Tablespaces->eof(); i++)
                TablespaceValues.append(withLeadingZero(QString(Tablespaces->readValue())));
        }
    }
    catch (const QString &exc)
    {
        delete Tablespaces;
        Tablespaces = NULL;
        Utils::toStatusMessage(exc);
    }
} // pollTablespaces

void toResultStorage::slotDoneTablespaces(void)
{
    delete Tablespaces;
    Tablespaces = NULL;

    if (Tablespaces == NULL && Files == NULL)
    {
        updateList();
        viewport()->update();   // no row may have come
    }
} // doneTablespaces

void toResultStorage::receiveFilesData(toEventQuery*)
{
    try
    {
        if (!Utils::toCheckModal(this))
            return;

        int cols = Files->describe().size();
        while (Files->hasMore())
        {
            for (int i = 0; i < cols && !Files->eof(); i++)
                FileValues.append(withLeadingZero(QString(Files->readValue())));
        }
    }
    catch (const QString &exc)
    {
        delete Files;
        Files = NULL;
        Utils::toStatusMessage(exc);
    }
}

void toResultStorage::slotDoneFiles(void)
{
    delete Files;
    Files = NULL;

    if (Tablespaces == NULL && Files == NULL)
    {
        updateList();
        viewport()->update();   // no row may have come
    }
} // pollFiles

QString toResultStorage::currentTablespace(void)
{
    toTreeWidgetItem *item = selectedItem();
    if (!item)
        throw tr("No tablespace selected");
    QString name;
    if (item->parent() || OnlyFiles)
        name = item->text(COLUMNS);
    else
        name = item->text(0);
    if (name.isEmpty())
        throw tr("Weird, empty tablespace name");
    return name;
}

QString toResultStorage::currentFilename(void)
{
    toTreeWidgetItem *item = selectedItem();
    if (!item || (!item->parent() && !OnlyFiles))
        throw tr("No file selected");
    QString name = item->text(0);
    return name;
}

QString toResultStorage::chosenTablespace() const
{
    toTreeWidgetItem *item = const_cast<toResultStorage *>(this)->selectedItem();
    if (!item)
        return QString();
    return (item->parent() || OnlyFiles) ? item->text(COLUMNS) : item->text(0);
}

int toResultStorage::chosenFile() const
{
    toTreeWidgetItem *item = const_cast<toResultStorage *>(this)->selectedItem();
    if (!item || (!item->parent() && !OnlyFiles))
        return 0;
    return item->text(COLUMNS + 1).toInt();
}

void toResultStorage::chooseTablespace(const QString &tablespace)
{
    clearSelection();
    setCurrentItem(nullptr);
    for (int i = 0; !OnlyFiles && i < topLevelItemCount(); ++i)
        if (topLevelItem(i)->text(0) == tablespace)
        {
            setCurrentItem(topLevelItem(i));
            topLevelItem(i)->setSelected(true);
            return;
        }
}

bool toResultStorage::chooseFile(const QString &tablespace, int file)
{
    if (file <= 0)
        return false;
    for (QTreeWidgetItemIterator it(this); *it; ++it)
    {
        QTreeWidgetItem *item = *it;
        if ((item->parent() || OnlyFiles) && item->text(COLUMNS + 1).toInt() == file && item->text(COLUMNS) == tablespace)
        {
            if (item->parent())
                item->parent()->setExpanded(true);
            clearSelection();
            setCurrentItem(item);
            item->setSelected(true);
            return true;
        }
    }
    return false;
}

toTreeWidgetItem *toResultStorage::addRow(toTreeWidgetItem *under, const QString &name, int file)
{
    toTreeWidgetItem *row = under ? new toResultStorageItem(AvailableGraph, under, nullptr)
                            : new toResultStorageItem(AvailableGraph, this, nullptr);
    row->setText(0, name);
    if (under)
    {
        row->setText(COLUMNS, under->text(0));
        row->setText(COLUMNS + 1, QString::number(file));
    }
    return row;
}

void toResultStorage::forget()
{
    // (nothing of theirs may arrive any more)
    for (toEventQuery *query : { Tablespaces, Files })
        if (query)
        {
            query->disconnect(this);
            query->deleteLater();
        }
    Tablespaces = Files = nullptr;
    TablespaceValues.clear();
    FileValues.clear();
    CurrentSpace.clear();
    CurrentFile.clear();
    clear();
}

void toResultStorage::showCoalesced(bool shw)
{
    ShowCoalesced = shw;
    setColumnHidden(COL_COALESCED, !shw);   // without it the statement has nothing to put there
}

void toResultStorage::setOnlyFiles(bool only)
{
    saveSelected();
    if (only && !OnlyFiles)
    {
        addColumn(tr("Tablespace"));
        setRootIsDecorated(false);
    }
    else if (!only && OnlyFiles)
    {
        // removing columns doesn't work with qtreewidget
//         removeColumn(columns() - 1); todo
        setRootIsDecorated(true);
    }
    OnlyFiles = only;
    updateList();
}
