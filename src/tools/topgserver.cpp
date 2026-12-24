// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "tools/topgserver.h"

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
#include <QtCore/QTimer>
#include <QtGui/QStandardItemModel>
#include <QComboBox>
#include <QHeaderView>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QMenu>
#include <QTabWidget>
#include <QTableView>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>

// TOra's binds go through a lexer that takes "::" for a bind: the
// statements here cast with CAST(... AS ...).

namespace
{

enum class Needs { Nothing, Statements };

struct PgReport
{
    const char *title;
    const char *sql;
    Needs needs;
};

const PgReport Reports[] =
{
    { QT_TRANSLATE_NOOP("toPgServer", "Tables: full scans, index scans, rows, vacuum and analyze"),
      "SELECT schemaname AS \"Schema\", relname AS \"Table\",\n"
      "       seq_scan AS \"Full scans\", seq_tup_read AS \"Rows read by full scans\",\n"
      "       idx_scan AS \"Index scans\", n_live_tup AS \"Live rows\", n_dead_tup AS \"Dead rows\",\n"
      "       n_mod_since_analyze AS \"Changed since analyze\",\n"
      "       last_vacuum AS \"Last vacuum\", last_autovacuum AS \"Last autovacuum\",\n"
      "       last_analyze AS \"Last analyze\", last_autoanalyze AS \"Last autoanalyze\"\n"
      "  FROM pg_stat_user_tables\n"
      " ORDER BY seq_tup_read DESC, schemaname, relname",
      Needs::Nothing },
    { QT_TRANSLATE_NOOP("toPgServer", "Tables with the most dead rows"),
      "SELECT schemaname AS \"Schema\", relname AS \"Table\", n_dead_tup AS \"Dead rows\", n_live_tup AS \"Live rows\",\n"
      "       CASE WHEN n_live_tup + n_dead_tup > 0\n"
      "            THEN round(100.0 * n_dead_tup / (n_live_tup + n_dead_tup), 1) END AS \"Dead %\",\n"
      "       last_vacuum AS \"Last vacuum\", last_autovacuum AS \"Last autovacuum\",\n"
      "       vacuum_count AS \"Vacuums\", autovacuum_count AS \"Autovacuums\"\n"
      "  FROM pg_stat_user_tables\n"
      " WHERE n_dead_tup > 0\n"
      " ORDER BY n_dead_tup DESC",
      Needs::Nothing },
    { QT_TRANSLATE_NOOP("toPgServer", "Largest tables"),
      "SELECT n.nspname AS \"Schema\", c.relname AS \"Table\",\n"
      "       pg_size_pretty(pg_total_relation_size(c.oid)) AS \"Total\",\n"
      "       pg_size_pretty(pg_relation_size(c.oid)) AS \"Table only\",\n"
      "       pg_size_pretty(pg_indexes_size(c.oid)) AS \"Indexes\",\n"
      "       pg_total_relation_size(c.oid) AS \"Total bytes\"\n"
      "  FROM pg_class c JOIN pg_namespace n ON n.oid = c.relnamespace\n"
      " WHERE c.relkind IN ('r', 'm', 'p')\n"
      "   AND n.nspname NOT IN ('pg_catalog', 'information_schema') AND n.nspname NOT LIKE 'pg_toast%'\n"
      " ORDER BY pg_total_relation_size(c.oid) DESC\n"
      " LIMIT 200",
      Needs::Nothing },
    { QT_TRANSLATE_NOOP("toPgServer", "Indexes not used since the statistics were reset"),
      "SELECT s.schemaname AS \"Schema\", s.relname AS \"Table\", s.indexrelname AS \"Index\",\n"
      "       pg_size_pretty(pg_relation_size(s.indexrelid)) AS \"Size\",\n"
      "       pg_relation_size(s.indexrelid) AS \"Bytes\"\n"
      "  FROM pg_stat_user_indexes s JOIN pg_index i ON i.indexrelid = s.indexrelid\n"
      " WHERE s.idx_scan = 0 AND NOT i.indisunique AND NOT i.indisprimary\n"
      " ORDER BY pg_relation_size(s.indexrelid) DESC",
      Needs::Nothing },
    { QT_TRANSLATE_NOOP("toPgServer", "Statements: the most time in total"),
      "SELECT round(CAST(total_exec_time AS numeric), 1) AS \"Total ms\", calls AS \"Calls\",\n"
      "       round(CAST(mean_exec_time AS numeric), 2) AS \"Mean ms\", rows AS \"Rows\",\n"
      "       shared_blks_hit AS \"Blocks from memory\", shared_blks_read AS \"Blocks read\",\n"
      "       temp_blks_written AS \"Temp blocks\",\n"
      "       left(regexp_replace(query, '\\s+', ' ', 'g'), 300) AS \"Statement\"\n"
      "  FROM pg_stat_statements\n"
      " ORDER BY total_exec_time DESC\n"
      " LIMIT 200",
      Needs::Statements },
    { QT_TRANSLATE_NOOP("toPgServer", "Statements: the slowest on average"),
      "SELECT round(CAST(mean_exec_time AS numeric), 2) AS \"Mean ms\", calls AS \"Calls\",\n"
      "       round(CAST(max_exec_time AS numeric), 1) AS \"Longest ms\",\n"
      "       round(CAST(total_exec_time AS numeric), 1) AS \"Total ms\", rows AS \"Rows\",\n"
      "       left(regexp_replace(query, '\\s+', ' ', 'g'), 300) AS \"Statement\"\n"
      "  FROM pg_stat_statements\n"
      " ORDER BY mean_exec_time DESC\n"
      " LIMIT 200",
      Needs::Statements },
    { QT_TRANSLATE_NOOP("toPgServer", "Databases: size, sessions, commits"),
      "SELECT d.datname AS \"Database\",\n"
      "       CASE WHEN has_database_privilege(d.datname, 'CONNECT')\n"
      "            THEN pg_size_pretty(pg_database_size(d.datname)) END AS \"Size\",\n"
      "       s.numbackends AS \"Sessions\", s.xact_commit AS \"Commits\", s.xact_rollback AS \"Rollbacks\",\n"
      "       s.deadlocks AS \"Deadlocks\", s.temp_files AS \"Temporary files\",\n"
      "       pg_size_pretty(s.temp_bytes) AS \"Temporary bytes\", s.stats_reset AS \"Statistics reset\"\n"
      "  FROM pg_database d LEFT JOIN pg_stat_database s ON s.datid = d.oid\n"
      " WHERE d.datallowconn\n"
      " ORDER BY d.datname",
      Needs::Nothing },
    { QT_TRANSLATE_NOOP("toPgServer", "Settings changed from the default"),
      "SELECT name AS \"Parameter\", current_setting(name) AS \"Value\", source AS \"Source\",\n"
      "       sourcefile AS \"File\", sourceline AS \"Line\",\n"
      "       CASE WHEN pending_restart THEN 'yes' ELSE '' END AS \"Restart pending\"\n"
      "  FROM pg_settings\n"
      " WHERE source NOT IN ('default', 'override')\n"
      " ORDER BY name",
      Needs::Nothing },
    { QT_TRANSLATE_NOOP("toPgServer", "Vacuum and analyze running now"),
      "SELECT p.pid AS \"SID\", p.datname AS \"Database\", CAST(p.relid AS regclass) AS \"Table\",\n"
      "       p.phase AS \"Phase\", p.heap_blks_total AS \"Blocks\", p.heap_blks_scanned AS \"Scanned\",\n"
      "       p.heap_blks_vacuumed AS \"Vacuumed\", a.query_start AS \"Since\",\n"
      "       left(a.query, 200) AS \"Statement\"\n"
      "  FROM pg_stat_progress_vacuum p LEFT JOIN pg_stat_activity a ON a.pid = p.pid\n"
      " ORDER BY p.pid",
      Needs::Nothing },
    { QT_TRANSLATE_NOOP("toPgServer", "Replication: standbys"),
      "SELECT pid AS \"SID\", usename AS \"User\", application_name AS \"Program\",\n"
      "       client_addr AS \"From\", state AS \"State\", sync_state AS \"Sync\",\n"
      "       sent_lsn AS \"Sent\", replay_lsn AS \"Replayed\",\n"
      "       write_lag AS \"Write lag\", flush_lag AS \"Flush lag\", replay_lag AS \"Replay lag\"\n"
      "  FROM pg_stat_replication\n"
      " ORDER BY application_name",
      Needs::Nothing },
    { QT_TRANSLATE_NOOP("toPgServer", "Replication slots"),
      "SELECT slot_name AS \"Slot\", plugin AS \"Plugin\", slot_type AS \"Type\", database AS \"Database\",\n"
      "       active AS \"Active\", restart_lsn AS \"Restart LSN\",\n"
      "       pg_size_pretty(pg_wal_lsn_diff(pg_current_wal_lsn(), restart_lsn)) AS \"WAL kept\"\n"
      "  FROM pg_replication_slots\n"
      " ORDER BY slot_name",
      Needs::Nothing },
};

QString number(double value, int decimals = 0)
{
    return QLocale().toString(value, 'f', decimals);
}

QString bytes(double value)
{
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
        return QCoreApplication::translate("toPgServer", "%1 d %2 h %3 min").arg(days).arg(hours).arg(minutes);
    if (hours > 0)
        return QCoreApplication::translate("toPgServer", "%1 h %2 min").arg(hours).arg(minutes);
    return QCoreApplication::translate("toPgServer", "%1 min").arg(minutes);
}

}

toPgServer::toPgServer(toTool &tool, QWidget *parent, toConnection &connection)
    : toToolWidget(tool, "tuning.html", parent, connection, "toPgServer")
{
    QToolBar *toolbar = Utils::toAllocBar(this, tr("Server"));
    layout()->addWidget(toolbar);

    RefreshAct = toolbar->addAction(toIcons::icon("refresh"), tr("Read the server's statistics again"), this, &toPgServer::refresh);
    RefreshAct->setShortcut(QKeySequence::Refresh);
    toolbar->addSeparator();
    toolbar->addWidget(new QLabel(tr("Refresh every") + " ", toolbar));
    Refresh = new toRefreshCombo(toolbar);
    connect(Refresh->timer(), &QTimer::timeout, this, &toPgServer::refresh);
    toolbar->addWidget(Refresh);
    toolbar->addWidget(new Utils::toSpacer());
    Since = new QLabel(toolbar);
    toolbar->addWidget(Since);

    // what the server is, and what this login may see of it
    try
    {
        toConnectionSubLoan conn(connection);
        toQuery query(conn, QString::fromLatin1(
                          "SELECT current_setting('server_version_num'),\n"
                          "       r.rolsuper OR pg_has_role(current_user, 'pg_read_all_stats', 'MEMBER')\n"
                          "  FROM pg_roles r WHERE r.rolname = current_user"), toQueryParams());
        if (!query.eof())
        {
            Version = query.readValue().toInt();
            const QString all = (QString)query.readValue();
            AllStats = all == "t" || all == "true" || all == "1";
        }
    }
    TOCATCH
    StatementsProblem = problem(QString::fromLatin1("SELECT 1 FROM pg_stat_statements LIMIT 1"));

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
    // the names get the room: the two numbers are as wide as they are
    statusView->horizontalHeader()->setStretchLastSection(false);
    statusView->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    statusView->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    statusView->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    statusView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    statusLayout->addWidget(statusView);
    Tabs->addTab(status, tr("Statistics"));

    Settings = new toResultParam(Tabs, "settings");
    Tabs->addTab(Settings, tr("Settings"));

    QWidget *reports = new QWidget(Tabs);
    QVBoxLayout *reportsLayout = new QVBoxLayout(reports);
    reportsLayout->setContentsMargins(0, 0, 0, 0);
    ReportChoice = new QComboBox(reports);
    ReportChoice->setObjectName("report");
    for (int i = 0; i < int(std::size(Reports)); ++i)
        ReportChoice->addItem(tr(Reports[i].title), i);
    reportsLayout->addWidget(ReportChoice);
    ReportNote = new QLabel(reports);
    ReportNote->setWordWrap(true);
    ReportNote->setMargin(4);
    ReportNote->hide();
    reportsLayout->addWidget(ReportNote);
    Report = new toResultTableView(true, false, reports);
    reportsLayout->addWidget(Report);
    connect(ReportChoice, &QComboBox::activated, this, &toPgServer::showReport);
    Tabs->addTab(reports, tr("Reports"));

    connect(Tabs, &QTabWidget::currentChanged, this, [this](int)
    {
        if (Tabs->currentWidget() == Report->parentWidget() && !Report->model())
            showReport();
    });

    connect(this, qOverload<>(&toToolWidget::connectionChange), this, &toPgServer::refresh);
    setFocusProxy(Tabs);
    refresh();
}

QString toPgServer::problem(const QString &sql)
{
    try
    {
        toConnectionSubLoan conn(connection());
        toQuery probe(conn, sql, toQueryParams());
        probe.eof();
        return QString();
    }
    catch (const QString &error)
    {
        return error.section('\n', 0, 0);
    }
    catch (...)
    {
        return tr("it could not be read");
    }
}

void toPgServer::refresh()
{
    try
    {
        readStatus();
        showOverview();
        showStatus();
        if (Tabs->currentWidget() == Report->parentWidget())
            showReport();
    }
    TOCATCH
}

void toPgServer::readRow(const QString &prefix, const QString &sql)
{
    toConnectionSubLoan conn(connection());
    toQuery query(conn, sql, toQueryParams());
    const toQColumnDescriptionList columns = query.describe();
    if (query.eof())
        return;
    for (const toCache::ColumnDescription &column : columns)
    {
        const QString value = (QString)query.readValue();
        if (column.Name == "seconds")
            Base.insert(prefix, value.toDouble());
        else
            Status.insert(prefix + "." + column.Name, value);
    }
}

// pg_stat_database and its like: any login may read them
void toPgServer::readStatus()
{
    Previous = Status;
    Seconds = LastRead.isValid() ? LastRead.elapsed() / 1000.0 : 0;
    Status.clear();
    Base.clear();

    readRow("server", QString::fromLatin1(
                "SELECT current_setting('server_version') AS version,\n"
                "       coalesce(host(inet_server_addr()), 'local socket') AS host,\n"
                "       inet_server_port() AS port,\n"
                "       current_database() AS database,\n"
                "       CAST(extract(epoch FROM now() - pg_postmaster_start_time()) AS bigint) AS uptime,\n"
                "       pg_postmaster_start_time() AS started,\n"
                "       current_setting('max_connections') AS max_connections,\n"
                "       current_setting('shared_buffers') AS shared_buffers,\n"
                "       current_setting('work_mem') AS work_mem,\n"
                "       pg_is_in_recovery() AS standby"));
    readRow("sessions", QString::fromLatin1(
                "SELECT count(*) FILTER (WHERE backend_type = 'client backend') AS connected,\n"
                "       count(*) FILTER (WHERE backend_type = 'client backend' AND state = 'active') AS active,\n"
                "       count(*) FILTER (WHERE state LIKE 'idle in transaction%') AS idle_in_transaction,\n"
                "       count(*) FILTER (WHERE wait_event_type = 'Lock') AS waiting_for_lock,\n"
                "       CAST(extract(epoch FROM max(now() - xact_start) FILTER (WHERE backend_type = 'client backend')) AS bigint)\n"
                "         AS longest_transaction\n"
                "  FROM pg_stat_activity"));
    readRow("database", QString::fromLatin1(
                "SELECT sum(xact_commit) AS xact_commit, sum(xact_rollback) AS xact_rollback,\n"
                "       sum(blks_read) AS blks_read, sum(blks_hit) AS blks_hit,\n"
                "       sum(tup_returned) AS tup_returned, sum(tup_fetched) AS tup_fetched,\n"
                "       sum(tup_inserted) AS tup_inserted, sum(tup_updated) AS tup_updated,\n"
                "       sum(tup_deleted) AS tup_deleted, sum(conflicts) AS conflicts,\n"
                "       sum(temp_files) AS temp_files, sum(temp_bytes) AS temp_bytes,\n"
                "       sum(deadlocks) AS deadlocks,\n"
                "       CAST(extract(epoch FROM now() - max(stats_reset)) AS bigint) AS seconds\n"
                "  FROM pg_stat_database"));
    // PostgreSQL 17 moved the checkpoints out of pg_stat_bgwriter
    if (Version >= 170000)
        readRow("checkpointer", QString::fromLatin1(
                    "SELECT num_timed AS checkpoints_timed, num_requested AS checkpoints_requested,\n"
                    "       buffers_written AS buffers_written, write_time AS write_ms, sync_time AS sync_ms,\n"
                    "       CAST(extract(epoch FROM now() - stats_reset) AS bigint) AS seconds\n"
                    "  FROM pg_stat_checkpointer"));
    else
        readRow("checkpointer", QString::fromLatin1(
                    "SELECT checkpoints_timed AS checkpoints_timed, checkpoints_req AS checkpoints_requested,\n"
                    "       buffers_checkpoint AS buffers_written, checkpoint_write_time AS write_ms,\n"
                    "       checkpoint_sync_time AS sync_ms,\n"
                    "       CAST(extract(epoch FROM now() - stats_reset) AS bigint) AS seconds\n"
                    "  FROM pg_stat_bgwriter"));
    readRow("bgwriter", QString::fromLatin1(
                "SELECT buffers_clean, maxwritten_clean, buffers_alloc,\n"
                "       CAST(extract(epoch FROM now() - stats_reset) AS bigint) AS seconds\n"
                "  FROM pg_stat_bgwriter"));
    if (Version >= 140000)
        readRow("wal", QString::fromLatin1(
                    "SELECT wal_records, wal_fpi, wal_bytes, wal_buffers_full,\n"
                    "       CAST(extract(epoch FROM now() - stats_reset) AS bigint) AS seconds\n"
                    "  FROM pg_stat_wal"));

    LastRead.start();
    if (Seconds > 0 && !Previous.isEmpty())
        Since->setText(tr("Per second: over the last %1 s").arg(number(Seconds, 0)));
    else
        // counters outlive a restart: where no reset is recorded their age is
        // not known, and a rate shows from the second reading on
        Since->setText(tr("Per second: since the statistics were reset; where no reset is recorded, from the next reading on"));
}

double toPgServer::rateValue(const QString &name, bool *ok) const
{
    const double now = Status.value(name).toDouble(ok);
    if (!*ok)
        return 0;
    if (Seconds > 0 && Previous.contains(name))
        return (now - Previous.value(name).toDouble()) / Seconds;
    const double base = Base.value(name.section('.', 0, 0));
    *ok = base > 0;
    return *ok ? now / base : 0;
}

QString toPgServer::rate(const QString &name) const
{
    bool ok = false;
    const double perSecond = rateValue(name, &ok);
    return ok ? number(perSecond, 1) : QString();
}

void toPgServer::showOverview()
{
    const auto value = [this](const char *name) { return Status.value(QString::fromLatin1(name)).toDouble(); };
    const auto text = [this](const char *name) { return Status.value(QString::fromLatin1(name)); };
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
        row(measure, number(value(name)), rate(QString::fromLatin1(name)), tip);
    };

    group(tr("Server"));
    row(tr("Version"), text("server.version"));
    row(tr("Host and port"), text("server.host") + ":" + text("server.port"));
    row(tr("Database"), text("server.database"));
    row(tr("Up for"), duration(qint64(value("server.uptime"))), QString(), tr("Started %1").arg(text("server.started")));
    {
        const QString standby = text("server.standby");
        row(tr("Role"), standby == "t" || standby == "true" || standby == "1" ? tr("standby (in recovery)") : tr("primary"));
    }

    group(tr("Sessions"));
    const QString partly = AllStats ? QString()
                           : tr("Your login sees the state of its own sessions only: the count may be low "
                                "(the role pg_read_all_stats shows all)");
    row(tr("Connected"), tr("%1 of %2").arg(number(value("sessions.connected")), text("server.max_connections")));
    row(tr("Running a statement"), number(value("sessions.active")), QString(), partly);
    row(tr("Idle in a transaction"), number(value("sessions.idle_in_transaction")), QString(),
        partly.isEmpty() ? tr("Sessions that opened a transaction and wait: they hold their locks and keep VACUUM "
                              "from removing rows") : partly);
    row(tr("Waiting for a lock"), number(value("sessions.waiting_for_lock")), QString(), partly);
    row(tr("Longest open transaction"), duration(qint64(value("sessions.longest_transaction"))), QString(), partly);

    group(tr("Transactions"));
    counted(tr("Commits"), "database.xact_commit");
    counted(tr("Rollbacks"), "database.xact_rollback");
    counted(tr("Deadlocks"), "database.deadlocks");
    counted(tr("Canceled by recovery conflicts"), "database.conflicts", tr("On a standby: queries canceled because "
            "replaying changes from the primary needed what they used"));

    group(tr("Rows"));
    counted(tr("Returned by full scans"), "database.tup_returned");
    counted(tr("Fetched by index scans"), "database.tup_fetched");
    counted(tr("Inserted"), "database.tup_inserted");
    counted(tr("Updated"), "database.tup_updated");
    counted(tr("Deleted"), "database.tup_deleted");

    group(tr("Memory and disk"));
    row(tr("Shared buffers"), text("server.shared_buffers"));
    row(tr("Work memory per sort or hash"), text("server.work_mem"));
    {
        const double hits = delta("database.blks_hit"), reads = delta("database.blks_read");
        row(tr("Blocks found in memory"), percent(hits, hits + reads), QString(),
            tr("Of the blocks statements read, those found in shared buffers. Below 99 % shared_buffers may be too small "
               "(the operating system's cache may still serve the rest)."));
    }
    counted(tr("Temporary files"), "database.temp_files", tr("Sorts and hashes too big for work_mem that went to disk"));
    {
        bool ok = false;
        const double perSecond = rateValue("database.temp_bytes", &ok);
        row(tr("Written to temporary files"), bytes(value("database.temp_bytes")), ok ? bytes(perSecond) : QString());
    }

    group(tr("Checkpoints"));
    counted(tr("On schedule"), "checkpointer.checkpoints_timed", tr("Checkpoints started by checkpoint_timeout"));
    counted(tr("Requested"), "checkpointer.checkpoints_requested",
            tr("Checkpoints started because WAL reached max_wal_size, or asked for. Many of these: max_wal_size may be too small."));
    counted(tr("Buffers written by checkpoints"), "checkpointer.buffers_written");
    counted(tr("Buffers written by the background writer"), "bgwriter.buffers_clean");
    counted(tr("Background writer stopped at its limit"), "bgwriter.maxwritten_clean",
            tr("Rounds the background writer stopped because it had written bgwriter_lru_maxpages"));

    if (Status.contains("wal.wal_bytes"))
    {
        group(tr("WAL"));
        counted(tr("Records"), "wal.wal_records");
        {
            bool ok = false;
            const double perSecond = rateValue("wal.wal_bytes", &ok);
            row(tr("Written"), bytes(value("wal.wal_bytes")), ok ? bytes(perSecond) : QString());
        }
        counted(tr("Full page images"), "wal.wal_fpi", tr("Whole pages written to WAL after a checkpoint, at the first change of each"));
        counted(tr("WAL buffers full"), "wal.wal_buffers_full", tr("Times WAL had to be written because wal_buffers was full"));
    }
}

void toPgServer::showStatus()
{
    StatusModel->removeRows(0, StatusModel->rowCount());
    for (auto it = Status.cbegin(); it != Status.cend(); ++it)
    {
        if (it.key().startsWith("server."))
            continue;
        QStandardItem *name = new QStandardItem(it.key());
        QStandardItem *shown = new QStandardItem(it.value());
        QStandardItem *perSecond = new QStandardItem(it.key().startsWith("sessions.") ? QString() : rate(it.key()));
        bool numeric = false;
        it.value().toDouble(&numeric);
        // whole numbers as the other pages write them
        bool whole = false;
        const qlonglong count = it.value().toLongLong(&whole);
        if (whole)
            shown->setText(QLocale().toString(count));
        if (numeric)
        {
            shown->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            perSecond->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        }
        StatusModel->appendRow({ name, shown, perSecond });
    }
}

void toPgServer::showReport()
{
    const int index = ReportChoice->currentData().toInt();
    if (index < 0 || index >= int(std::size(Reports)))
        return;
    const PgReport &report = Reports[index];
    if (report.needs == Needs::Statements && !StatementsProblem.isEmpty())
    {
        ReportNote->setText(tr("This report reads pg_stat_statements, which this database does not offer (%1). It needs "
                               "shared_preload_libraries = 'pg_stat_statements' in the server's configuration, a restart, "
                               "and CREATE EXTENSION pg_stat_statements in this database.").arg(StatementsProblem));
        ReportNote->show();
        Report->hide();
        return;
    }
    QString note;
    if (!AllStats && (report.needs == Needs::Statements || QString::fromLatin1(report.sql).contains("pg_stat_replication")))
        note = tr("Your login sees the details of its own sessions and statements only (the role pg_read_all_stats shows all).");
    ReportNote->setText(note);
    ReportNote->setVisible(!note.isEmpty());
    Report->show();
    // the statement comes from the fixed list above, never from what is typed
    Report->query(QString::fromLatin1(report.sql), toQueryParams());
}

void toPgServer::slotWindowActivated(toToolWidget *widget)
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
