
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

#include "tools/toanalyze.h"
#include "core/toconnectiontraits.h"
#include "core/toicons.h"
#include "core/utils.h"
#include "core/totool.h"
#include "editor/tomemoeditor.h"
#include "widgets/toresultschema.h"
#include "tools/toworksheetstatistic.h"
//#include "core/toconfiguration.h"
#include <QComboBox>
#include <QSpinBox>
#include <QMenu>
#include <QToolBar>
#include <QVBoxLayout>
#include <QPlainTextEdit>


#include "connection/tooracleconfiguration.h"
#include "toresultplan.h"
#include "toresulttableview.h"
#include "parsing/topgnames.h"

class toAnalyzeTool : public toTool
{
        const char *iconName(void) override
        {
            return "toanalyze";
        }
    public:
        toAnalyzeTool()
            : toTool(320, "Statistics Manager") { }

        void closeWindow(toConnection &connection) override {};

        const char *menuItem() override
        {
            return "Statistics Manager";
        }
        toToolWidget* toolWindow(QWidget *parent, toConnection &connection) override
        {
            return new toAnalyze(parent, connection);
        }
        bool canHandle(const toConnection &conn) override
        {
            return conn.providerIs("Oracle") || conn.providerIs("QMYSQL") || conn.providerIs("QPSQL");
        }
};


static toAnalyzeTool AnalyzeTool;

// The type, schema and table first, as for Oracle: the statements are made
// from them. Names in backticks: MySQL reads 'TABLE' "Type" as one text.
static toSQL SQLListTablesMySQL("toAnalyze:ListTables",
                                "SELECT 'TABLE' `Type`,\n"
                                "       table_schema `Schema`,\n"
                                "       table_name `Table`,\n"
                                "       engine `Engine`,\n"
                                "       table_rows `Rows (estimated)`,\n"
                                "       data_length `Data bytes`,\n"
                                "       index_length `Index bytes`,\n"
                                "       data_free `Free bytes`,\n"
                                "       update_time `Changed`,\n"
                                "       check_time `Checked`\n"
                                "  FROM information_schema.tables\n"
                                " WHERE table_type = 'BASE TABLE'\n"
                                "   AND table_schema NOT IN ('mysql', 'sys', 'information_schema', 'performance_schema')",
                                "Get table statistics, first three columns and binds must be same",
                                "0401",
                                "QMYSQL");
static toSQL SQLListTables("toAnalyze:ListTables",
                           "select 'TABLE' \"Type\",\n"
                           "       owner,\n"
                           "       table_name,\n"
                           "       num_rows,\n"
                           "       blocks,\n"
                           "       empty_blocks,\n"
                           "       avg_space \"Free space/block\",\n"
                           "       chain_cnt \"Chained rows\",\n"
                           "       avg_row_len \"Average row length\",\n"
                           "       sample_size,\n"
                           "       last_analyzed\n"
                           "  from sys.all_all_tables\n"
                           " where iot_name is null\n"
                           "   and temporary != 'Y' and secondary = 'N'",
                           "",
                           "0800");
static toSQL SQLListTables7("toAnalyze:ListTables",
                            "select 'TABLE' \"Type\",\n"
                            "       owner,\n"
                            "       table_name,\n"
                            "       num_rows,\n"
                            "       blocks,\n"
                            "       empty_blocks,\n"
                            "       avg_space \"Free space/block\",\n"
                            "       chain_cnt \"Chained rows\",\n"
                            "       avg_row_len \"Average row length\",\n"
                            "       sample_size,\n"
                            "       last_analyzed\n"
                            "  from sys.all_tables\n"
                            " where temporary != 'Y' and secondary = 'N'",
                            "",
                            "0703");

// PostgreSQL may skip maintenance with only a warning. Check table ownership
// before 17 or MAINTAIN from 17 onward. Database owners also qualify for
// nonshared tables.
#define TO_PG_DATABASE_OWNER \
    "(pg_has_role((SELECT d.datdba FROM pg_database d WHERE d.datname = current_database()), 'USAGE')" \
    " AND NOT t.relisshared)"
#define TO_PG_MAY_MAINTAIN_16 \
    "       CASE WHEN pg_has_role(t.relowner, 'USAGE') OR " TO_PG_DATABASE_OWNER "\n" \
    "            THEN 'yes' ELSE 'no' END AS \"May maintain\"\n"
#define TO_PG_MAY_MAINTAIN_17 \
    "       CASE WHEN has_table_privilege(t.oid, 'MAINTAIN') OR " TO_PG_DATABASE_OWNER "\n" \
    "            THEN 'yes' ELSE 'no' END AS \"May maintain\"\n"
#define TO_PG_LIST_TABLES(MAY) \
    "SELECT 'TABLE' AS \"Type\",\n" \
    "       st.schemaname AS \"Schema\",\n" \
    "       st.relname AS \"Table\",\n" \
    "       t.relfrozenxid AS \"Frozen XID\",\n" \
    "       t.relpages AS \"8KB Pages\",\n" \
    "       CASE WHEN t.reltuples >= 0 THEN t.reltuples END AS \"Tuples\",\n" \
    "       st.last_analyze AS \"Last Analyze\",\n" \
    "       st.last_autoanalyze AS \"Last Auto Analyze\",\n" \
    "       st.last_vacuum AS \"Last Vacuum\",\n" \
    "       st.last_autovacuum AS \"Last Auto Vacuum\",\n" \
    MAY \
    "  FROM pg_stat_all_tables st\n" \
    "  JOIN pg_class t ON t.oid = st.relid\n" \
    " ORDER BY 2,\n" \
    "          3"
#define TO_PG_LIST_INDEXES(MAY) \
    "SELECT 'INDEX' AS \"Type\",\n" \
    "       st.schemaname AS \"Schema\",\n" \
    "       st.relname AS \"Table\",\n" \
    "       st.indexrelname AS \"Index\",\n" \
    "       c.relpages AS \"8KB Pages\",\n" \
    "       CASE WHEN c.reltuples >= 0 THEN c.reltuples END AS \"Tuples\",\n" \
    "       st.idx_scan,\n" \
    "       st.idx_tup_read,\n" \
    "       st.idx_tup_fetch,\n" \
    MAY \
    "  FROM pg_stat_all_indexes st\n" \
    "  JOIN pg_class c ON c.oid = st.indexrelid\n" \
    "  JOIN pg_class t ON t.oid = st.relid\n" \
    " ORDER BY 2,\n" \
    "          3, 4"

static toSQL SQLListTablesPg("toAnalyze:ListTables", TO_PG_LIST_TABLES(TO_PG_MAY_MAINTAIN_16), "", "0702", "QPSQL");
static toSQL SQLListTablesPg17("toAnalyze:ListTables", TO_PG_LIST_TABLES(TO_PG_MAY_MAINTAIN_17), "", "1700", "QPSQL");

static toSQL SQLListIndex("toAnalyze:ListIndex",
                          "SELECT 'INDEX' \"Type\",\n"
                          "       Owner,\n"
                          "       Index_Name,\n"
                          "       Num_rows,\n"
                          "       Distinct_Keys,\n"
                          "       Leaf_Blocks,\n"
                          "       Avg_Leaf_Blocks_Per_Key,\n"
                          "       Avg_Data_Blocks_Per_Key,\n"
                          "       Clustering_Factor,\n"
                          "       Sample_Size,\n"
                          "       Last_Analyzed\n"
                          "  FROM SYS.ALL_INDEXES\n"
                          " WHERE 1 = 1",
                          "List the available indexes, first three column and binds must be same");

static toSQL SQLListIndexPg("toAnalyze:ListIndex", TO_PG_LIST_INDEXES(TO_PG_MAY_MAINTAIN_16), "", "0702", "QPSQL");
static toSQL SQLListIndexPg17("toAnalyze:ListIndex", TO_PG_LIST_INDEXES(TO_PG_MAY_MAINTAIN_17), "", "1700", "QPSQL");

static toSQL SQLListPlans("toAnalyze:ListPlans",
                          "SELECT DISTINCT\n"
                          "       statement_id \"Statement\",\n"
                          "       MAX(timestamp) \"Timestamp\",\n"
                          "       MAX(remarks) \"Remarks\" FROM %1\n"
                          " GROUP BY statement_id",
                          "Display available saved statements. Must have same first "
                          "column and %1");


toAnalyze::toAnalyze(QWidget *main, toConnection &connection)
    : toToolWidget(AnalyzeTool, "analyze.html", main, connection, "toAnalyze")
{

    Tabs = new QTabWidget(this);
    layout()->addWidget(Tabs);

    QWidget *container = new QWidget(Tabs);
    QVBoxLayout *box = new QVBoxLayout;
    Tabs->addTab(container, tr("Analyze"));

    QToolBar *toolbar = Utils::toAllocBar(container, tr("Statistics Manager"));
    box->addWidget(toolbar);

    toolbar->addAction(toIcons::icon("refresh"),
                       tr("Refresh"),
                       this,
                       &toAnalyze::slotRefresh);

    toolbar->addSeparator();

    Analyzed = NULL;
    if (connection.providerIs("Oracle"))
    {
        Analyzed = new QComboBox(toolbar);
        Analyzed->addItem(tr("All"));
        Analyzed->addItem(tr("Not analyzed"));
        Analyzed->addItem(tr("Analyzed"));
        Analyzed->setToolTip(tr("Show all objects, or only those with or without statistics"));
        toolbar->addWidget(Analyzed);
    }

    Schema = new toResultSchema(toolbar);
    // "All" stays a choice; the list opens on the connection's own schema,
    // as Toad's does
    Schema->additionalItem(tr("All"));
    toolbar->addWidget(Schema);
    Schema->refresh();

    if (connection.providerIs("Oracle"))
    {
        Type = new QComboBox(toolbar);
        Type->addItem(tr("Tables"));
        Type->addItem(tr("Indexes"));
        Type->setToolTip(tr("Kind of object to work on"));
        toolbar->addWidget(Type);

        toolbar->addSeparator();

        Operation = new QComboBox(toolbar);
        Operation->addItem(tr("Compute statistics"));
        Operation->addItem(tr("Estimate statistics"));
        Operation->addItem(tr("Delete statistics"));
        Operation->addItem(tr("Validate references"));
        Operation->setToolTip(tr("Operation to run on the selected objects"));
        toolbar->addWidget(Operation);
        connect(Operation,
                &QComboBox::activated,
                this,
                &toAnalyze::slotChangeOperation);

        toolbar->addWidget(
            new QLabel(" " + tr("for") + " ", toolbar));

        For = new QComboBox(toolbar);
        For->addItem(tr("All"));
        For->addItem(tr("Table"));
        For->addItem(tr("Indexed columns"));
        For->addItem(tr("Local indexes"));
        For->setToolTip(tr("What to gather statistics for"));
        toolbar->addWidget(For);

        toolbar->addSeparator();

        toolbar->addWidget(new QLabel(tr("Sample") + " ",
                                      toolbar));

        Sample = new QSpinBox(toolbar);
        Sample->setMinimum(1);
        Sample->setMaximum(100);
        Sample->setValue(100);
        Sample->setSuffix(" " + tr("%"));
        Sample->setEnabled(false);
        Sample->setToolTip(tr("Share of the rows to sample when estimating"));
        toolbar->addWidget(Sample);
    }
    else if (connection.providerIs("QPSQL"))
    {
        Type = new QComboBox(toolbar);
        Type->addItem(tr("Tables"));
        Type->addItem(tr("Indexes"));
        Type->setToolTip(tr("Kind of object to work on"));
        toolbar->addWidget(Type);

        toolbar->addSeparator();

        // VACUUM FULL rewrites the table under an exclusive lock: named for
        // what it does, and never the first choice (it was, as "Vacuum table")
        Operation = new QComboBox(toolbar);
        Operation->addItem(tr("Analyze"));
        Operation->addItem(tr("Vacuum"));
        Operation->addItem(tr("Vacuum and analyze"));
        Operation->addItem(tr("Vacuum full (rewrites the table, locking it)"));
        Operation->addItem(tr("Reindex (indexes)"));
        Operation->setToolTip(tr("Operation to run on the selected objects; on indexes, all but Reindex work on their table"));
        toolbar->addWidget(Operation);
        connect(Operation,
                &QComboBox::activated,
                this,
                &toAnalyze::slotChangeOperation);

        Sample = NULL;
        For    = NULL;
    }
    else
    {
        Operation = new QComboBox(toolbar);
        Operation->addItem(tr("Analyze table"));
        Operation->addItem(tr("Optimize table"));
        Operation->setToolTip(tr("Operation to run on the selected objects"));
        toolbar->addWidget(Operation);
        connect(Operation,
                &QComboBox::activated,
                this,
                &toAnalyze::slotChangeOperation);

        Type   = NULL;
        Sample = NULL;
        For    = NULL;
    }

    toolbar->addSeparator();

    toolbar->addWidget(new QLabel(tr("Parallel") + " ",
                                  toolbar));
    Parallel = new QSpinBox(toolbar);
    Parallel->setMinimum(1);
    Parallel->setMaximum(100);
    Parallel->setToolTip(tr("Number of statements to run at the same time"));
    toolbar->addWidget(Parallel);

    toolbar->addSeparator();

    toolbar->addAction(toIcons::icon("execute"),
                       tr("Start analyzing"),
                       this,
                       &toAnalyze::slotExecute);

    toolbar->addAction(toIcons::icon("sql"),
                       tr("Display SQL"),
                       this,
                       &toAnalyze::slotDisplaySQL);

    Current = new QLabel(toolbar);
    Current->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    toolbar->addWidget(Current);
    Current->setSizePolicy(QSizePolicy(QSizePolicy::MinimumExpanding,
                                       QSizePolicy::Minimum));

    Stop = new QToolButton(this);
    Stop->setIcon(toIcons::icon("stop"));
    Stop->setText(tr("Stop current run"));
    Stop->setEnabled(false);
    connect(Stop, &QToolButton::clicked, this, &toAnalyze::slotStop);
    Stop->setToolTip(tr("Stop current run"));
    toolbar->addWidget(Stop);

    Statistics = new toResultTableView(true, false, container);
    // known by what it lists, not by its first column ("Type")
    Statistics->setObjectName("statisticsObjects");
    Statistics->setSelectionMode(QAbstractItemView::ExtendedSelection);
    Statistics->setReadAll(true);
    box->addWidget(Statistics);
    connect(Statistics, &toResultTableView::done, this, &toAnalyze::slotFillOwner);

    if (Analyzed)
        connect(Analyzed, &QComboBox::activated, this, &toAnalyze::slotRefresh);
    connect(Schema, &QComboBox::activated, this, &toAnalyze::slotRefresh);
    if (Type)
        connect(Type, &QComboBox::activated, this, &toAnalyze::slotRefresh);

    box->setSpacing(0);
    box->setContentsMargins(0, 0, 0, 0);
    container->setLayout(box);

#ifndef TO_NO_ORACLE
    if (connection.providerIs("Oracle"))
    {
        container = new QWidget(Tabs);
        box = new QVBoxLayout;
        toolbar = Utils::toAllocBar(container, tr("Explain plans"));
        box->addWidget(toolbar);

        Tabs->addTab(container, tr("Explain plans"));
        QSplitter *splitter = new QSplitter(Qt::Horizontal, container);
        box->addWidget(splitter);
        Plans = new toResultTableView(false, false, splitter);
        try
        {
            Plans->query(toSQL::string(SQLListPlans, connection).arg(ToConfiguration::Oracle::planTable(connection.user())), toQueryParams());
        }
        TOCATCH;

        connect(Plans,
                qOverload<>(&toResultTableView::selectionChanged),
                this,
                &toAnalyze::slotSelectPlan);

        toolbar->addAction(toIcons::icon("refresh"),
                           tr("Refresh"),
                           Plans,
                           &toResultTableView::refresh);

        QLabel *s = new QLabel(toolbar);
        s->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        s->setSizePolicy(QSizePolicy(QSizePolicy::MinimumExpanding,
                                     QSizePolicy::Minimum));
        toolbar->addWidget(s);

        CurrentPlan = new toResultPlanSaved(splitter);

        Worksheet = new toWorksheetStatistic(Tabs);
        Tabs->addTab(Worksheet, tr("Worksheet statistics"));

        box->setSpacing(0);
        box->setContentsMargins(0, 0, 0, 0);
        container->setLayout(box);
    }
    else
#endif
    {
        Plans       = NULL;
        CurrentPlan = NULL;
        Worksheet   = NULL;
    }

    slotRefresh();
    setFocusProxy(Tabs);
}

void toAnalyze::createTool(void)
{
    AnalyzeTool.createWindow();
}

toWorksheetStatistic *toAnalyze::worksheet(void)
{
    Tabs->setCurrentIndex(Tabs->indexOf(Worksheet));
    return Worksheet;
}


void toAnalyze::startQuery(toEventQuery * q)
{
    connect(q, &toEventQuery::dataAvailable, this, &toAnalyze::receiveData);
    connect(q, &toEventQuery::done, this, &toAnalyze::queryDone);
    // PostgreSQL: ANALYZE and REINDEX run in a transaction, and the session
    // goes back to the pool when the statement is done
    if (connection().providerIs("QPSQL"))
        q->setCommitWhenDone();
    q->start();
} // connectSlots


QStringList toAnalyze::getSQL(void)
{
    QStringList ret;
    // PostgreSQL: the tables the login may not maintain are left out, and named
    QStringList refused;
    int maintain = -1;
    for (int c = 0; Statistics->model() && c < Statistics->model()->columnCount(); ++c)
        if (Statistics->model()->headerData(c, Qt::Horizontal).toString().compare("May maintain", Qt::CaseInsensitive) == 0)
            maintain = c;
    for (toResultTableView::iterator it(Statistics); (*it).isValid(); it++)
    {
        if (Statistics->isRowSelected((*it)))
        {
            if (connection().providerIs("Oracle"))
            {
                QString sql = QString::fromLatin1("ANALYZE %3 %1.%2 ");
                QString forc;
                if ((*it).data(Qt::EditRole) == QString::fromLatin1("TABLE"))
                {
                    switch (For->currentIndex())
                    {
                        case 0:
                            forc = QString();
                            break;
                        case 1:
                            forc = QString::fromLatin1(" FOR TABLE");
                            break;
                        case 2:
                            forc = QString::fromLatin1(" FOR ALL INDEXED COLUMNS");
                            break;
                        case 3:
                            forc = QString::fromLatin1(" FOR ALL LOCAL INDEXES");
                            break;
                    }
                }

                switch (Operation->currentIndex())
                {
                    case 0:
                        sql += QString::fromLatin1("COMPUTE STATISTICS");
                        sql += forc;
                        break;
                    case 1:
                        sql += QString::fromLatin1("ESTIMATE STATISTICS");
                        sql += forc;
                        sql += QString::fromLatin1(" SAMPLE %1 PERCENT").arg(Sample->value());
                        break;
                    case 2:
                        sql += QString::fromLatin1("DELETE STATISTICS");
                        break;
                    case 3:
                        sql += QString::fromLatin1("VALIDATE REF UPDATE");
                        break;
                }
                // the names quoted where they need it: SCOTT."Emp" went as
                // SCOTT.Emp, which is the table EMP. In one step, so that a
                // "%2" in a name is not a place to fill
                ret.append(
                    sql.arg(connection().getTraits().quote(Statistics->model()->data((*it).row(), 2).toString()),
                            connection().getTraits().quote(Statistics->model()->data((*it).row(), 3).toString()),
                            Statistics->model()->data((*it).row(), 1).toString()));

            }
            else if (connection().providerIs("QPSQL"))
            {
                if (maintain >= 0 && Statistics->model()->data((*it).row(), maintain).toString() == "no")
                {
                    const QString name = Statistics->model()->data((*it).row(), 2).toString() + "."
                                         + Statistics->model()->data((*it).row(), 3).toString();
                    if (!refused.contains(name))
                        refused << name;
                    continue;
                }
                // schema, table and (for indexes) the index: columns 2, 3 and 4
                const QString schema = toPgNames::quote(Statistics->model()->data((*it).row(), 2).toString());
                const QString table = toPgNames::quote(Statistics->model()->data((*it).row(), 3).toString());
                const bool index = Type && Type->currentIndex() == 1;
                switch (Operation->currentIndex())
                {
                    case 0:
                        ret.append(QString("ANALYZE %1.%2").arg(schema, table));
                        break;
                    case 1:
                        ret.append(QString("VACUUM %1.%2").arg(schema, table));
                        break;
                    case 2:
                        ret.append(QString("VACUUM (ANALYZE) %1.%2").arg(schema, table));
                        break;
                    case 3:
                        ret.append(QString("VACUUM FULL %1.%2").arg(schema, table));
                        break;
                    case 4:
                        if (index)
                            ret.append(QString("REINDEX INDEX %1.%2")
                                       .arg(schema, toPgNames::quote(Statistics->model()->data((*it).row(), 4).toString())));
                        else
                            ret.append(QString("REINDEX TABLE %1.%2").arg(schema, table));
                        break;
                }
                // the same table once, from the rows of several of its indexes
                ret.removeDuplicates();
            }
            else
            {
                QString sql;
                switch (Operation->currentIndex())
                {
                    case 0:
                        sql = QString::fromLatin1("ANALYZE TABLE %1.%2");
                        break;
                    case 1:
                        sql = QString::fromLatin1("OPTIMIZE TABLE %1.%2");
                        break;
                }
                // MySQL: schema and table, columns 2 and 3 as for Oracle, in backticks
                const auto quoted = [](QString name) { return '`' + name.replace('`', "``") + '`'; };
                ret.append(sql.arg(quoted(Statistics->model()->data((*it).row(), 2).toString()),
                                   quoted(Statistics->model()->data((*it).row(), 3).toString())));
            }
        }
    }
    if (!refused.isEmpty())
        Utils::toStatusMessage(tr("Left out, as your login may not analyze, vacuum or reindex them (it needs to own them, "
                                  "or the MAINTAIN privilege on PostgreSQL 17 and later): %1").arg(refused.join(", ")));
    return ret;
}

void toAnalyze::slotDisplaySQL(void)
{
    QStringList sql = getSQL();
    new toMemoEditor(this, sql.join(";\n"), -1, -1, true);
}

void toAnalyze::slotChangeOperation(int op)
{
    if (Sample)
        Sample->setEnabled(op == 1);
    if (For)
        For->setEnabled(op == 0 || op == 1);
}

void toAnalyze::slotExecute(void)
{
    slotStop();

    Pending = getSQL();
    Finished = 0;
    Said.clear();

    if (Pending.isEmpty())
        return;

    try
    {
        for (int i = 0; i < Parallel->value(); i++)
        {
            if (!Pending.isEmpty())
            {
                QString sql = Pending.takeFirst();
                toEventQuery * q = new toEventQuery(this, connection(), sql, toQueryParams(), toEventQuery::READ_ALL);
                Running.append(q);
                startQuery(q);
            }
        }
        Stop->setEnabled(true);
    }
    TOCATCH;
}

void toAnalyze::receiveData(toEventQuery* q)
{
    // Oracle and PostgreSQL answer with nothing. MySQL and MariaDB answer
    // with a row for each table: Table, Op, Msg_type, Msg_text, and say there
    // what went wrong or what was done in its place.
    try
    {
        const int cols = int(q->describe().size());
        while (cols > 0 && q->hasMore())
        {
            QStringList row;
            for (int j = 0; j < cols; j++)
                row << QString(q->readValue());
            if (cols == 4 && !(row.at(2).compare("status", Qt::CaseInsensitive) == 0 && row.at(3).compare("OK", Qt::CaseInsensitive) == 0))
                Said << QString("%1: %2").arg(row.at(0), row.at(3));
        }

        Current->setText(tr("Running %1 Pending %2").arg(Running.size()).arg(Pending.size()));
    }
    TOCATCH;
}

void toAnalyze::queryDone(toEventQuery* q)
{
    Running.removeOne(q);
    delete q;
    Finished++;

    if (!Pending.isEmpty())
    {
        QString sql = Pending.takeFirst();
        toEventQuery * q = new toEventQuery(this, connection(), sql, toQueryParams(), toEventQuery::READ_ALL);
        startQuery(q);
        Running.append(q);
        Current->setText(tr("Running %1 Pending %2").arg(Running.size()).arg(Pending.size()));
    }
    else
    {
        if (Running.isEmpty())
        {
            const int finished = Finished;
            const QStringList said = Said;
            slotRefresh();
            slotStop();
            // what was done: nothing else on the screen tells
            Utils::toStatusMessage(said.isEmpty() ? tr("Done: %n statement(s).", nullptr, finished)
                                   : tr("Done: %n statement(s). The server said: %1", nullptr, finished).arg(said.join("; ")),
                                   false, false);
        }
    }
} // queryDone

void toAnalyze::slotStop(void)
{
    QList<toEventQuery*>::iterator i;
    for (i = Running.begin(); i != Running.end(); i++)
        delete *i;
    Running.clear();
    Pending.clear();
    Stop->setEnabled(false);
    Current->setText(QString());
    //    if (!connection().needCommit())
    //    {
    //        try
    //        {
    //            try
    //            {
    //                connection().rollback();
    //            }
    //            catch (...)
    //            {
    //                TLOG(1, toDecorator, __HERE__) << "	Ignored exception." << std::endl;
    //            }
    //        }
    //        catch (...) { }
    //    }
} // stop

void toAnalyze::slotRefresh(void)
{
    try
    {
        Statistics->removeSQL();
        toQueryParams par;
        QString sql;
        if (!Type || Type->currentIndex() == 0)
            sql = toSQL::string(SQLListTables, connection());
        else
            sql = toSQL::string(SQLListIndex, connection());
        if (Schema->selected() != tr("All"))
        {
            par.insert(par.end(), Schema->selected());
            if (connection().providerIs("Oracle"))
                sql += "\n   AND owner = :own<char[100]>";
            else if (connection().providerIs("QPSQL"))
            {
                sql =
                    QString(" SELECT * FROM ( %1 ) sub\n"
                            "  WHERE \"Schema\" = :own<char[100]>").arg(sql);
            }
            else
                sql += "\n   AND table_schema = :own<char[100]>";
        }
        if (Analyzed)
        {
            switch (Analyzed->currentIndex())
            {
                default:
                    break;
                case 1:
                    sql += QString::fromLatin1("\n  AND Last_Analyzed IS NULL");
                    break;
                case 2:
                    sql += QString::fromLatin1("\n  AND Last_Analyzed IS NOT NULL");
                    break;
            }
        }

        // by owner and name, as the lists of the other databases are
        if (connection().providerIs("Oracle"))
            sql += QString::fromLatin1("\n ORDER BY 2, 3");
        Statistics->query(sql, par);
    }
    TOCATCH;
}

void toAnalyze::slotSelectPlan(void)
{
    QModelIndex index = Plans->selectedIndex();
    if (index.isValid())
        CurrentPlan->query("SAVED:" + index.data(Qt::EditRole).toString(), toQueryParams() << QString("SAVED") << index.data(Qt::EditRole).toString());
}

void toAnalyze::slotFillOwner(void)
{
    for (toResultTableView::iterator it(Statistics); (*it).isValid(); it++)
    {
        if ((*it).data(Qt::EditRole).isNull())
        {
            Statistics->model()->setData(
                (*it),
                Schema->selected(),
                Qt::EditRole);
        }
    }
}

void toAnalyze::slotDisplayMenu(QMenu *menu)
{
    QAction *before = menu->actions()[0];

    menu->insertSeparator(before);

    QAction *action;

    action = new QAction(toIcons::icon("sql"),
                         tr("Display SQL"),
                         menu);
    connect(action, &QAction::triggered, this, &toAnalyze::slotDisplaySQL);
    menu->insertAction(before, action);

    action = new QAction(toIcons::icon("execute"),
                         tr("Execute"),
                         menu);
    connect(action, &QAction::triggered, this, &toAnalyze::slotExecute);
    menu->insertAction(before, action);

    menu->insertSeparator(before);
}
