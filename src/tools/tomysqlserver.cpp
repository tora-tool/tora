// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toeditortheme.h"
#include "tools/tomysqlserver.h"

#include "core/toconnectionsubloan.h"
#include "core/toglobalevent.h"
#include "core/toicons.h"
#include "core/toquery.h"
#include "core/utils.h"
#include "tools/toresultparam.h"
#include "tools/toresulttableview.h"
#include "widgets/torefreshcombo.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QLocale>
#include <QtCore/QSortFilterProxyModel>
#include <QtGui/QFontDatabase>
#include <QtGui/QStandardItemModel>
#include <QComboBox>
#include <QHeaderView>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QTabWidget>
#include <QTableView>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <QtCore/QTimer>

namespace
{

// The reports of the sys schema, by what they answer
struct SysReport
{
    const char *title;
    const char *view;
};

const SysReport Reports[] =
{
    { QT_TRANSLATE_NOOP("toMySqlServer", "Statements: the most time in total"), "statement_analysis" },
    { QT_TRANSLATE_NOOP("toMySqlServer", "Statements that scan whole tables"), "statements_with_full_table_scans" },
    { QT_TRANSLATE_NOOP("toMySqlServer", "Statements with errors or warnings"), "statements_with_errors_or_warnings" },
    { QT_TRANSLATE_NOOP("toMySqlServer", "Statements that make temporary tables"), "statements_with_temp_tables" },
    { QT_TRANSLATE_NOOP("toMySqlServer", "Statements that sort"), "statements_with_sorting" },
    { QT_TRANSLATE_NOOP("toMySqlServer", "Tables: reads, writes and waits"), "schema_table_statistics" },
    { QT_TRANSLATE_NOOP("toMySqlServer", "Tables read by full scans"), "schema_tables_with_full_table_scans" },
    { QT_TRANSLATE_NOOP("toMySqlServer", "Indexes never used since the start"), "schema_unused_indexes" },
    { QT_TRANSLATE_NOOP("toMySqlServer", "Indexes another index makes redundant"), "schema_redundant_indexes" },
    { QT_TRANSLATE_NOOP("toMySqlServer", "Auto-increment columns and how full they are"), "schema_auto_increment_columns" },
    { QT_TRANSLATE_NOOP("toMySqlServer", "Files by I/O"), "io_global_by_file_by_bytes" },
    { QT_TRANSLATE_NOOP("toMySqlServer", "Waits by class"), "wait_classes_global_by_avg_latency" },
    { QT_TRANSLATE_NOOP("toMySqlServer", "Memory by area"), "memory_global_by_current_bytes" },
    { QT_TRANSLATE_NOOP("toMySqlServer", "Users"), "user_summary" },
    { QT_TRANSLATE_NOOP("toMySqlServer", "Hosts"), "host_summary" },
};

QString number(double value, int decimals = 0)
{
    return QLocale().toString(value, 'f', decimals);
}

QString bytes(double value)
{
    if (qint64(value) == 1)
        return QCoreApplication::translate("toMySqlServer", "1 byte");   // Qt writes "1 bytes"
    return QLocale().formattedDataSize(qint64(value), 1, QLocale::DataSizeTraditionalFormat);
}

QString percent(double part, double whole)
{
    return whole > 0 ? number(100.0 * part / whole, 1) + " %" : QString::fromLatin1("-");
}

QString duration(qint64 seconds)
{
    const qint64 days = seconds / 86400, hours = seconds / 3600 % 24, minutes = seconds / 60 % 60;
    if (days > 0)
        return QCoreApplication::translate("toMySqlServer", "%1 d %2 h %3 min").arg(days).arg(hours).arg(minutes);
    if (hours > 0)
        return QCoreApplication::translate("toMySqlServer", "%1 h %2 min").arg(hours).arg(minutes);
    return QCoreApplication::translate("toMySqlServer", "%1 min").arg(minutes);
}

}

toMySqlServer::toMySqlServer(toTool &tool, QWidget *parent, toConnection &connection)
    : toToolWidget(tool, "tuning.html", parent, connection, "toMySqlServer")
{
    QToolBar *toolbar = Utils::toAllocBar(this, tr("Server"));
    layout()->addWidget(toolbar);

    RefreshAct = toolbar->addAction(toIcons::icon("refresh"), tr("Read the server's status again"), this, &toMySqlServer::refresh);
    RefreshAct->setShortcut(QKeySequence::Refresh);
    toolbar->addSeparator();
    toolbar->addWidget(new QLabel(tr("Refresh every") + " ", toolbar));
    Refresh = new toRefreshCombo(toolbar);
    connect(Refresh->timer(), &QTimer::timeout, this, &toMySqlServer::refresh);
    toolbar->addWidget(Refresh);
    toolbar->addWidget(new Utils::toSpacer());
    Since = new QLabel(toolbar);
    toolbar->addWidget(Since);

    Tabs = new QTabWidget(this);
    layout()->addWidget(Tabs);

    Overview = new QTreeWidget(Tabs);
    Overview->setColumnCount(3);
    Overview->setHeaderLabels({ tr("Measure"), tr("Value"), tr("Per second") });
    // the headings of the numbers stand where the numbers do
    for (int i : { 1, 2 })
        Overview->headerItem()->setTextAlignment(i, Qt::AlignRight | Qt::AlignVCenter);
    Overview->setRootIsDecorated(false);
    Overview->setAlternatingRowColors(true);
    // the numbers stay beside their names: the last column is not drawn out to the edge
    Overview->header()->setStretchLastSection(false);
    Overview->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    Tabs->addTab(Overview, tr("Overview"));

    // every counter, with a filter on its name
    QWidget *status = new QWidget(Tabs);
    QVBoxLayout *statusLayout = new QVBoxLayout(status);
    statusLayout->setContentsMargins(0, 0, 0, 0);
    QLineEdit *filter = new QLineEdit(status);
    filter->setPlaceholderText(tr("Show only the counters whose name contains..."));
    filter->setClearButtonEnabled(true);
    statusLayout->addWidget(filter);
    StatusModel = new QStandardItemModel(0, 3, this);
    StatusModel->setHorizontalHeaderLabels({ tr("Name"), tr("Value"), tr("Per second") });
    for (int i : { 1, 2 })
        StatusModel->horizontalHeaderItem(i)->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    StatusFilter = new QSortFilterProxyModel(this);
    StatusFilter->setSourceModel(StatusModel);
    StatusFilter->setFilterCaseSensitivity(Qt::CaseInsensitive);
    StatusFilter->setFilterKeyColumn(0);
    connect(filter, &QLineEdit::textChanged, StatusFilter, &QSortFilterProxyModel::setFilterFixedString);
    QTableView *statusView = new QTableView(status);
    statusView->setModel(StatusFilter);
    statusView->setAlternatingRowColors(true);
    statusView->setSortingEnabled(true);
    statusView->sortByColumn(0, Qt::AscendingOrder);
    statusView->verticalHeader()->hide();
    // each column as wide as what it holds, up to a limit: one very long
    // value (a key in text) would push the numbers out of the window
    statusView->horizontalHeader()->setStretchLastSection(false);
    statusView->horizontalHeader()->setMaximumSectionSize(420);
    statusView->setTextElideMode(Qt::ElideRight);
    statusView->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    statusView->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    statusView->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    statusView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    statusLayout->addWidget(statusView);
    Tabs->addTab(status, tr("Status"));

    Variables = new toResultParam(Tabs, "variables");
    Tabs->addTab(Variables, tr("Variables"));

    InnoDb = new QPlainTextEdit(Tabs);
    InnoDb->setReadOnly(true);
    InnoDb->setLineWrapMode(QPlainTextEdit::NoWrap);
    InnoDb->setFont(toEditorTheme::fixedFont());
    Tabs->addTab(InnoDb, tr("InnoDB"));

    // the sys schema's reports, if the login may read them
    if (readable("SELECT 1 FROM sys.version LIMIT 1"))
    {
        QWidget *reports = new QWidget(Tabs);
        QVBoxLayout *reportsLayout = new QVBoxLayout(reports);
        reportsLayout->setContentsMargins(0, 0, 0, 0);
        // MariaDB switches performance_schema off by default: the views are
        // there, and most of them empty
        bool performanceOn = true;
        try
        {
            toConnectionSubLoan conn(connection);
            toQuery on(conn, QString::fromLatin1("SELECT @@performance_schema"), toQueryParams());
            if (!on.eof())
                performanceOn = on.readValue().toInt() != 0;
        }
        catch (...)
        {
        }
        if (!performanceOn)
        {
            QLabel *off = new QLabel(tr("performance_schema is off on this server (performance_schema = OFF in its "
                                        "configuration), so most of these reports are empty."), reports);
            off->setWordWrap(true);
            off->setMargin(4);
            reportsLayout->addWidget(off);
        }
        ReportChoice = new QComboBox(reports);
        ReportChoice->setObjectName("report");
        for (const SysReport &each : Reports)
            ReportChoice->addItem(tr(each.title), QString::fromLatin1(each.view));
        reportsLayout->addWidget(ReportChoice);
        Report = new toResultTableView(true, false, reports);
        reportsLayout->addWidget(Report);
        connect(ReportChoice, &QComboBox::activated, this, &toMySqlServer::showReport);
        Tabs->addTab(reports, tr("Reports"));
    }
    else
    {
        QLabel *note = new QLabel(tr("The reports read the sys schema, which your login may not read: it needs "
                                     "SELECT and EXECUTE on sys, and SELECT on performance_schema."), Tabs);
        note->setAlignment(Qt::AlignTop | Qt::AlignLeft);
        note->setWordWrap(true);
        note->setMargin(8);
        Tabs->addTab(note, tr("Reports"));
    }
    connect(Tabs, &QTabWidget::currentChanged, this, [this](int)
    {
        if (Tabs->currentWidget() == InnoDb && InnoDb->document()->isEmpty())
            readInnoDb();
        else if (Report && Tabs->currentWidget() == Report->parentWidget() && !Report->model())
            showReport();
    });

    connect(this, qOverload<>(&toToolWidget::connectionChange), this, &toMySqlServer::refresh);
    setFocusProxy(Tabs);
    refresh();
}

bool toMySqlServer::readable(const QString &sql)
{
    try
    {
        toConnectionSubLoan conn(connection());
        toQuery probe(conn, sql, toQueryParams());
        probe.eof();
        return true;
    }
    catch (...)
    {
        return false;
    }
}

void toMySqlServer::refresh()
{
    try
    {
        readStatus();
        showOverview();
        showStatus();
        if (Tabs->currentWidget() == InnoDb)
            readInnoDb();
        else if (Report && Tabs->currentWidget() == Report->parentWidget())
            showReport();
    }
    TOCATCH
}

// SHOW GLOBAL STATUS and SHOW GLOBAL VARIABLES: any login may read them
void toMySqlServer::readStatus()
{
    Previous = Status;
    Seconds = LastRead.isValid() ? LastRead.elapsed() / 1000.0 : 0;
    const auto read = [this](const char *sql, QHash<QString, QString> &into)
    {
        into.clear();
        toConnectionSubLoan conn(connection());
        toQuery query(conn, QString::fromLatin1(sql), toQueryParams());
        while (!query.eof())
        {
            const QString name = (QString)query.readValue();
            into.insert(name, (QString)query.readValue());
        }
    };
    read("SHOW GLOBAL STATUS", Status);
    read("SHOW GLOBAL VARIABLES", Variable);
    LastRead.start();
    if (Seconds > 0 && !Previous.isEmpty())
        Since->setText(tr("Per second: over the last %1 s").arg(number(Seconds, 0)));
    else
        Since->setText(tr("Per second: since the server started"));
}

double toMySqlServer::rateValue(const QString &name, bool *ok) const
{
    const double now = Status.value(name).toDouble(ok);
    if (!*ok)
        return 0;
    if (Seconds > 0 && Previous.contains(name))
        return (now - Previous.value(name).toDouble()) / Seconds;
    const double uptime = Status.value("Uptime").toDouble();
    *ok = uptime > 0;
    return *ok ? now / uptime : 0;
}

QString toMySqlServer::rate(const QString &name) const
{
    bool ok = false;
    const double perSecond = rateValue(name, &ok);
    return ok ? number(perSecond, 1) : QString();
}

void toMySqlServer::showOverview()
{
    const auto value = [this](const char *name) { return Status.value(QString::fromLatin1(name)).toDouble(); };
    // a counter's growth since the last reading, or its total the first time
    const auto delta = [this](const char *name)
    {
        const QString key = QString::fromLatin1(name);
        const double now = Status.value(key).toDouble();
        return Seconds > 0 && Previous.contains(key) ? now - Previous.value(key).toDouble() : now;
    };

    Overview->clear();
    QFont bold = Overview->font();
    bold.setBold(true);
    const auto group = [this, &bold](const QString &title)
    {
        QTreeWidgetItem *item = new QTreeWidgetItem(Overview, { title });
        item->setFont(0, bold);
        item->setFirstColumnSpanned(true);
    };
    const auto row = [this](const QString &measure, const QString &shown, const QString &perSecond = QString(),
                            const QString &tip = QString())
    {
        QTreeWidgetItem *item = new QTreeWidgetItem(Overview, { "    " + measure, shown, perSecond });
        item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
        item->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
        if (!tip.isEmpty())
            for (int c = 0; c < 3; ++c)
                item->setToolTip(c, tip);
    };
    const auto counted = [&](const QString &measure, const char *name, const QString &tip = QString())
    {
        // a counter this server does not keep is not a zero
        if (!Status.contains(QString::fromLatin1(name)))
            row(measure, tr("not kept by this server"), QString(), tip);
        else
            row(measure, number(value(name)), rate(QString::fromLatin1(name)), tip);
    };

    group(tr("Server"));
    row(tr("Version"), Variable.value("version") + " " + Variable.value("version_comment"));
    row(tr("Host and port"), Variable.value("hostname") + ":" + Variable.value("port"));
    row(tr("Up for"), duration(qint64(value("Uptime"))));

    group(tr("Connections"));
    row(tr("Connected"), tr("%1 of %2").arg(number(value("Threads_connected")), number(Variable.value("max_connections").toDouble())));
    row(tr("Running a statement"), number(value("Threads_running")));
    row(tr("Most at once"), number(value("Max_used_connections")), QString(),
        tr("Since the server started, at %1").arg(Status.value("Max_used_connections_time")));
    counted(tr("Failed logins"), "Aborted_connects", tr("Connection attempts that failed: a wrong password, no privilege, a timeout"));
    counted(tr("Sessions ended without closing"), "Aborted_clients", tr("Clients that went away without closing their connection, or timed out"));

    group(tr("Statements"));
    counted(tr("All"), "Questions", tr("Statements sent by clients, not those run inside stored programs"));
    counted(tr("SELECT"), "Com_select");
    counted(tr("INSERT"), "Com_insert");
    counted(tr("UPDATE"), "Com_update");
    counted(tr("DELETE"), "Com_delete");
    counted(tr("COMMIT"), "Com_commit");
    counted(tr("ROLLBACK"), "Com_rollback");
    counted(tr("Slow"), "Slow_queries", tr("Statements that took longer than long_query_time (%1 s)").arg(Variable.value("long_query_time")));
    counted(tr("Joins without an index"), "Select_full_join", tr("Joins that read the whole of a table for each row of another"));
    {
        bool ok = false;
        const double in = rateValue("Bytes_received", &ok);
        row(tr("Received"), bytes(value("Bytes_received")), ok ? bytes(in) : QString());
        const double out = rateValue("Bytes_sent", &ok);
        row(tr("Sent"), bytes(value("Bytes_sent")), ok ? bytes(out) : QString());
    }

    group(tr("InnoDB"));
    row(tr("Buffer pool"), bytes(Variable.value("innodb_buffer_pool_size").toDouble()));
    {
        const double requests = delta("Innodb_buffer_pool_read_requests"), reads = delta("Innodb_buffer_pool_reads");
        // MariaDB counts reads ahead as reads and not as requests: more reads than requests says nothing
        row(tr("Reads served from memory"), requests > 0 && reads <= requests ? percent(requests - reads, requests) : QString::fromLatin1("-"), QString(),
            tr("Of the pages read, those found in the buffer pool. Below 99 % the pool may be too small."));
    }
    row(tr("Pages not yet written"), percent(value("Innodb_buffer_pool_pages_dirty"), value("Innodb_buffer_pool_pages_total")));
    counted(tr("Rows read"), "Innodb_rows_read");
    counted(tr("Rows inserted"), "Innodb_rows_inserted");
    counted(tr("Rows updated"), "Innodb_rows_updated");
    counted(tr("Rows deleted"), "Innodb_rows_deleted");
    counted(tr("Row lock waits"), "Innodb_row_lock_waits");
    row(tr("Average row lock wait"), number(value("Innodb_row_lock_time_avg")) + " ms");
    counted(tr("Deadlocks"), "Innodb_deadlocks");

    group(tr("Other"));
    {
        const double made = delta("Created_tmp_tables"), onDisk = delta("Created_tmp_disk_tables");
        row(tr("Temporary tables on disk"), percent(onDisk, made), QString(),
            tr("Of the temporary tables statements made, those that had to go to disk"));
    }
    {
        const double hits = delta("Table_open_cache_hits"), misses = delta("Table_open_cache_misses");
        row(tr("Tables found open"), percent(hits, hits + misses), QString(),
            tr("Of the tables statements opened, those found in the table cache (table_open_cache = %1)")
            .arg(Variable.value("table_open_cache")));
    }
    counted(tr("Sort merge passes"), "Sort_merge_passes", tr("Sorts too big for sort_buffer_size that went through files"));
}

void toMySqlServer::showStatus()
{
    StatusModel->removeRows(0, StatusModel->rowCount());
    for (auto it = Status.cbegin(); it != Status.cend(); ++it)
    {
        QStandardItem *name = new QStandardItem(it.key());
        QStandardItem *shown = new QStandardItem(it.value());
        QStandardItem *perSecond = new QStandardItem(rate(it.key()));
        bool numeric = false;
        it.value().toDouble(&numeric);
        // whole numbers as the other pages write them
        bool whole = false;
        const qlonglong count = it.value().toLongLong(&whole);
        if (whole)
            shown->setText(QLocale().toString(count));
        if (it.value().size() > 40)
            shown->setToolTip(it.value());
        if (numeric)
        {
            shown->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            perSecond->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        }
        StatusModel->appendRow({ name, shown, perSecond });
    }
}

// The engine's own report; it needs the PROCESS privilege
void toMySqlServer::readInnoDb()
{
    try
    {
        toConnectionSubLoan conn(connection());
        toQuery query(conn, QString::fromLatin1("SHOW ENGINE INNODB STATUS"), toQueryParams());
        QString text;
        while (!query.eof())
        {
            query.readValue(); // Type
            query.readValue(); // Name
            text = (QString)query.readValue();
        }
        InnoDb->setPlainText(text);
    }
    catch (const QString &error)
    {
        InnoDb->setPlainText(tr("The server did not give its InnoDB status (it needs the PROCESS privilege):\n\n%1").arg(error));
    }
}

void toMySqlServer::showReport()
{
    if (!Report || !ReportChoice)
        return;
    // the name comes from the fixed list above, never from what is typed
    Report->query(QString::fromLatin1("SELECT * FROM sys.%1").arg(ReportChoice->currentData().toString()), toQueryParams());
}

void toMySqlServer::slotWindowActivated(toToolWidget *widget)
{
    if (!widget)
        return;
    if (widget == this)
    {
        if (!ToolMenu)
        {
            ToolMenu = new QMenu(tr("&Server"), this);
            ToolMenu->addAction(RefreshAct);
            toGlobalEventSingle::Instance().addCustomMenu(ToolMenu);
        }
    }
    else
    {
        delete ToolMenu;
        ToolMenu = nullptr;
    }
}
