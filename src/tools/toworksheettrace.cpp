// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "tools/toworksheettrace.h"
#include "tools/toworksheet.h"
#include "tools/toresulttableview.h"
#include "core/toconnectionsub.h"
#include "core/toconnectionsubloan.h"
#include "core/tolooktokens.h"
#include "core/toquery.h"
#include "core/toquestion.h"
#include "core/utils.h"
#include "widgets/tooutput.h"
#include "widgets/toworkspace.h"
#include "widgets/toresultschema.h"
#include "widgets/toresultmodel.h"
#include "widgets/totabwidget.h"

#include <QAbstractTableModel>
#include <QApplication>
#include <QLocale>
#include <functional>
#include <utility>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QFile>
#include <QFileDialog>
#include <QFrame>
#include <QScrollArea>
#include <QGridLayout>
#include <QFontDatabase>
#include <QHeaderView>
#include <QLabel>
#include <QProgressDialog>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QSplitter>
#include <QStyle>
#include <QThreadPool>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QUuid>
#include <QVBoxLayout>

namespace
{
using namespace toSqlTrace;

const QLocale reportLocale(QLocale::English, QLocale::UnitedStates);

QString number(qint64 n)
{
    return reportLocale.toString(n);
}

QString ms(double us)
{
    QString text = reportLocale.toString(us / 1000, 'f', 3);
    while (text.endsWith('0'))
        text.chop(1);
    if (text.endsWith('.'))
        text.chop(1);
    return text;
}

QString errorText()
{
    try { throw; }
    catch (const QString &message) { return message; }
    catch (...) { return QObject::tr("An unexpected database or file error occurred."); }
}

QString value(toQuery &query)
{
    return static_cast<QString>(query.readValue());
}

void retire(QSharedPointer<toConnectionSubLoan> loan, toQueryAbstr::RowList rows = {})
{
    if (loan || !rows.isEmpty())
        QThreadPool::globalInstance()->start([held = std::move(loan), rows = std::move(rows)]() mutable {
            // Destruction can free temporary LOBs through the session.
            rows.clear();
            held.clear();
        });
}
}

// Only the worker touches the run during a database call. The reply transfers
// it back to the worksheet. An orphaned loan is always returned off-thread.
struct TraceRun
{
    QSharedPointer<toConnectionSubLoan> loan;
    Capture capture;
    Report result;
    QString schema, location, plan, error, path, warning, started, ended;
    QStringList ids;
    bool waits = true, binds = false, fresh = false, needsTab = false;
    bool uncertain = false, lost = false, reserved = false;
    // Until the reader has checked, a forced close must assume pending work.
    std::atomic_bool preserve{true};

    // Written only by the closing tab. Destruction waits for both the
    // worker and the tab to drop their references to this run.
    toQueryAbstr::RowList retiredRows;
    ~TraceRun() { retire(std::move(loan), std::move(retiredRows)); }

    QString details() const
    {
        return QObject::tr("%1 · SID %2 · Serial %3\n%4 — %5\nWaits %6 · Binds %7 · %8\n%9")
            .arg(location, ids.value(0), ids.value(1), started, ended,
                 waits ? "on" : "off", binds ? "on" : "off", plan, path);
    }

    void begin(toConnection &database)
    {
        fresh = !loan;
        if (fresh)
        {
            loan.reset(new toConnectionSubLoan(database, schema, toConnectionSubLoan::Source::Fresh));
            (*loan)->setAltered();
        }
        reserved = loan->reserveForTrace();
        if (!reserved)
            throw QObject::tr("This session is still being checked. Try again when the check finishes.");
        for (const toQValue &id : (*loan)->sessionId())
            ids << id.displayData();
        {
            toQuery info(*loan, QStringLiteral(
                "select sys_context('USERENV','DB_NAME'), sys_context('USERENV','INSTANCE_NAME'), "
                "sys_context('USERENV','CON_NAME'), sys_context('USERENV','CURRENT_SCHEMA') from dual"), {});
            for (int i = 0; i < 4; ++i)
                location += (i ? " / " : "") + value(info);
        }
        try
        {
            toQuery check(*loan, QStringLiteral(
                "select sql_trace, sql_trace_waits, sql_trace_binds from v$session "
                "where sid=to_number(sys_context('USERENV','SID'))"), {});
            if (check.eof())
                throw QObject::tr("Oracle did not identify this session.");
            if (value(check) != "DISABLED")
            {
                const QString w = value(check);
                throw QObject::tr("Already tracing. Waits %1 · Binds %2. The existing trace was left alone.")
                    .arg(w, value(check));
            }
        }
        catch (const QString &problem)
        {
            if (!problem.contains("ORA-00942") && !problem.contains("ORA-01031"))
                throw;
            if (!fresh)
            {
                needsTab = true;
                throw QObject::tr("Cannot read V$SESSION. This tab has a session to keep. Open a new SQL Editor to trace a fresh session.");
            }
            warning = QObject::tr("Cannot read V$SESSION. Tracing a fresh session for this tab. ");
        }
        (*loan)->setAltered();
        if (fresh)
            loan->execute(QStringLiteral("alter session set tracefile_identifier='TORA_%1'")
                          .arg(QUuid::createUuid().toString(QUuid::Id128).left(16)));
        uncertain = true;
        try
        {
            try
            {
                loan->execute(QStringLiteral("begin dbms_session.session_trace_enable(waits=>%1, binds=>%2, plan_stat=>'%3'); end;")
                              .arg(waits ? "true" : "false", binds ? "true" : "false", plan));
            }
            catch (const QString &reason)
            {
                // Oracle refused enable itself. A later marker failure still
                // needs disable, even if it reports the same Oracle error.
                if (reason.contains("ORA-01031"))
                    uncertain = false;
                throw;
            }
            toQuery marker(*loan, capture.startSql(), {});
            if (marker.eof() || value(marker) != "1")
                throw QObject::tr("The trace start marker failed.");
            started = QDateTime::currentDateTime().toString(Qt::ISODate);
        }
        catch (...)
        {
            const QString problem = errorText();
            if (uncertain)
                disable();
            throw problem;
        }
    }

    void disable()
    {
        toTestBarrier::at("trace.disable");
        toTestBarrier::failAt("trace.stop");
        loan->execute(capture.stopSql());
        uncertain = false;
        ended = QDateTime::currentDateTime().toString(Qt::ISODate);
    }

    void readServer(toSqlTrace::StopToken token)
    {
        toTestBarrier::at("trace.reading");
        preserve = (*loan)->hasTransaction();
        toTestBarrier::at("trace.read");
        QString home;
        {
            toQuery info(*loan, QStringLiteral("select name, value from v$diag_info "
                                               "where name in ('Default Trace File','ADR Home')"), {});
            while (!info.eof())
            {
                const QString key = value(info);
                (key == "ADR Home" ? home : path) = value(info);
            }
        }
        const QString file = QString(path).replace('\\', '/').section('/', -1);
        if (home.isEmpty() || file.isEmpty())
            throw QObject::tr("Oracle did not supply a trace file location.");
        // The view returns the rows as the file has them. ROWNUM keeps that
        // order between rows that share a line number.
        toQuery rows(*loan, QStringLiteral(
            "select line_number, own, payload from (select rownum place, line_number, "
            "case when session_id=to_number(sys_context('USERENV','SID')) then 1 else 0 end own, payload "
            "from v$diag_trace_file_contents "
            "where trace_filename=:fn<char[1024]> and adr_home=:home<char[2048]>) order by line_number, place"),
            toQueryParams() << file << home);
        while (!token.stop_requested() && !capture.finished() && !rows.eof())
        {
            bool valid;
            const auto number = value(rows).toLongLong(&valid);
            const bool own = value(rows) == "1";
            // PAYLOAD includes the line terminator on some servers. Strip
            // just that terminator, preserving SQL indentation and spaces.
            // A SQL text is one row, with its line breaks. Of every 4096 bytes
            // of a longer one the view returns the first 4000, and the
            // terminator only with the last piece.
            auto payload = value(rows);
            const bool cut = !payload.endsWith('\n') && payload.toUtf8().size() >= 4000;
            if (payload.endsWith('\n'))
                payload.chop(1);
            if (payload.endsWith('\r'))
                payload.chop(1);
            capture.append(valid ? number : -1, own, payload, cut);
        }
        result = capture.report(token);
    }
};

namespace
{
// The toolbar creates its own button for the same action. Give both
// locations the recording colors without changing Stop execution.
void styleTraceStop(QToolButton *button)
{
    const bool dark = toLook::dark();
    button->setObjectName("traceStop");
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setStyleSheet(QStringLiteral(
        "QToolButton#traceStop { background: %1; color: %2; border: 2px solid %1;"
        " border-radius: 4px; font-weight: 600; padding: 4px 10px; }"
        "QToolButton#traceStop:hover { background: %3; }"
        "QToolButton#traceStop:pressed { background: %4; }"
        "QToolButton#traceStop:focus { border-color: %2; }"
        "QToolButton#traceStop:disabled { background: transparent; color: %5; border-color: %5; }")
        .arg(dark ? "#ff9588" : "#b3261e", dark ? "#32110e" : "#ffffff",
             dark ? "#ffb4aa" : "#971f18", dark ? "#ff786a" : "#791812",
             dark ? "#daa29c" : "#8a4540"));
}

QLabel *label(const QString &text)
{
    auto *item = new QLabel(text);
    item->setTextFormat(Qt::PlainText);
    item->setWordWrap(true);
    return item;
}

void setupGrid(QTreeView *tree)
{
    tree->setRootIsDecorated(false);
    tree->setUniformRowHeights(true);
    tree->setAlternatingRowColors(true);
    tree->header()->setStretchLastSection(false);
    tree->header()->setSectionResizeMode(QHeaderView::Interactive);
    tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree->header()->setMinimumSectionSize(64);
    tree->header()->setDefaultSectionSize(85);
    tree->setMinimumHeight(95);
    tree->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
}

// The reader can return hundreds of thousands of rows. Format only
// visible cells. In particular, do not allocate a widget item per row.
class TraceTable final : public QAbstractTableModel
{
public:
    using Cell = std::function<QVariant(int, int, int)>;
    TraceTable(QTreeView *view, QStringList labels, int firstNumber)
        : QAbstractTableModel(view), labels(std::move(labels)), firstNumber(firstNumber) {}

    void replace(int rows, Cell cell)
    {
        beginResetModel();
        count = rows;
        read = std::move(cell);
        endResetModel();
    }
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : count; }
    int columnCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : labels.size(); }
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override
    {
        if (orientation == Qt::Horizontal)
        {
            if (role == Qt::DisplayRole)
                return labels.value(section);
            if (role == Qt::TextAlignmentRole)
                return alignment(section);
        }
        return {};
    }
    QVariant data(const QModelIndex &index, int role) const override
    {
        if (!index.isValid() || index.row() >= count)
            return {};
        if (role == Qt::TextAlignmentRole)
            return alignment(index.column());
        if (role == Qt::DisplayRole || role == Qt::ToolTipRole)
            return read(index.row(), index.column(), role);
        return {};
    }

private:
    int alignment(int column) const
    {
        return (column >= firstNumber ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter;
    }
    QStringList labels;
    int firstNumber;
    int count = 0;
    Cell read;
};

QTreeView *table(const QStringList &titles, int firstNumber)
{
    auto *view = new QTreeView;
    view->setModel(new TraceTable(view, titles, firstNumber));
    setupGrid(view);
    return view;
}


QTreeWidget *grid(const QStringList &titles)
{
    auto *tree = new QTreeWidget;
    tree->setHeaderLabels(titles);
    setupGrid(tree);
    for (int col = 1; col < tree->columnCount(); ++col)
        tree->headerItem()->setTextAlignment(col, Qt::AlignRight | Qt::AlignVCenter);
    return tree;
}
}

toWorksheetTrace::toWorksheetTrace(toWorksheet &owner) : QWidget(owner.ResultTab), sheet(owner)
{
    setObjectName("sqlTrace");
    auto *bar = sheet.m_worksheetToolbar;
    pageAction = new QAction(style()->standardIcon(QStyle::SP_MediaPlay), tr("SQL Trace"), this);
    pageAction->setObjectName("worksheet.sql_trace");
    pageAction->setProperty("barRole", "sqlTrace");
    bar->insertAction(sheet.lockConnectionAct, pageAction);
    if (auto *button = qobject_cast<QToolButton *>(bar->widgetForAction(pageAction)))
        button->setToolButtonStyle(Qt::ToolButtonTextOnly);
    connect(pageAction, &QAction::triggered, this, &toWorksheetTrace::showPage);
    QPixmap square(8, 8);
    square.fill(toLook::dark() ? QColor("#32110e") : QColor(Qt::white));
    stop = new QAction(QIcon(square), tr("Stop trace"), this);
    stop->setObjectName("worksheet.stop_trace");
    connect(stop, &QAction::triggered, this, &toWorksheetTrace::requestStop);
    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(8, 4, 8, 4);
    auto *top = new QHBoxLayout;
    column->addLayout(top);
    identity = label({});
    auto heading = identity->font();
    heading.setBold(true);
    identity->setFont(heading);
    top->addWidget(identity, 1);
    newTab = new QPushButton(tr("New SQL Editor"));
    top->addWidget(newTab);
    connect(newTab, &QPushButton::clicked, &sheet, &toWorksheet::newTraceTab);
    copy = new QPushButton(tr("Copy details"));
    top->addWidget(copy);
    connect(copy, &QPushButton::clicked, this, [this] {
        if (run && !busy())
            QApplication::clipboard()->setText(run->details());
    });
    open = new QPushButton(tr("Open local trace…"));
    connect(open, &QPushButton::clicked, this, &toWorksheetTrace::loadFile);
    top->addWidget(open);
    start = new QPushButton(tr("Start trace"));
    start->setObjectName("traceStart");
    connect(start, &QPushButton::clicked, this, &toWorksheetTrace::begin);
    top->addWidget(start);
    status = label({});
    status->setObjectName("traceStatus");
    statusStrip = new QFrame;
    statusStrip->setObjectName("traceBanner");
    auto *strip = new QHBoxLayout(statusStrip);
    strip->setContentsMargins(0, 0, 0, 0);
    strip->addWidget(status, 1);
    bannerStop = new QToolButton;
    bannerStop->setDefaultAction(stop);
    styleTraceStop(bannerStop);
    strip->addWidget(bannerStop);
    column->addWidget(statusStrip);
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    column->addWidget(scroll, 1);
    auto *body = new QWidget;
    scroll->setWidget(body);
    auto *layout = new QVBoxLayout(body);
    layout->setContentsMargins(0, 0, 0, 0);
    options = new QWidget;
    auto *form = new QVBoxLayout(options);
    form->setAlignment(Qt::AlignTop);
    waits = new QCheckBox(tr("Wait events"));
    waits->setChecked(true);
    binds = new QCheckBox(tr("Bind values"));
    form->addWidget(label(tr("Oracle may not show tracing enabled by ALTER SESSION or event 10046. "
                             "Starting and stopping here could end that trace. Use a new SQL Editor if unsure.")));
    form->addWidget(waits);
    form->addWidget(binds);
    form->addWidget(label(tr("SQL text can contain private values. Recording binds also writes actual parameter values on the server.")));
    auto *row = new QHBoxLayout;
    row->addWidget(label(tr("Row source statistics")));
    plans = new QComboBox;
    plans->addItem(tr("First execution"), "FIRST_EXECUTION");
    plans->addItem(tr("Never"), "NEVER");
    plans->addItem(tr("Every execution"), "ALL_EXECUTIONS");
    row->addWidget(plans);
    row->addStretch();
    form->addLayout(row);
    auto *volume = label(tr("Every execution can generate a large trace file."));
    form->addWidget(volume);
    volume->hide();
    connect(plans, &QComboBox::currentIndexChanged, volume, [volume](int i) { volume->setVisible(i == 2); });
    form->addWidget(label(tr("Start reserves this editor’s session. Run statements as usual, then choose Stop trace. "
                             "The trace includes TOra’s own SQL in that session.")));
    layout->addWidget(options);
    recordingHint = label(tr("Run SQL in this tab. Stop trace waits for the current operation to finish and opens the report here. "
                             "If a result is paused, finish reading it or close it first."));
    recordingHint->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    layout->addWidget(recordingHint, 1);
    reportPane = new QWidget;
    auto *detail = new QGridLayout(reportPane);
    detail->setContentsMargins(0, 0, 0, 0);
    summary = label({});
    summary->setObjectName("traceSummary");
    detail->addWidget(summary, 0, 0, 1, 2);
    statements = table({tr("SQL"), tr("SQL ID"), tr("Execs"), tr("Parses"), tr("Elapsed ms ↓"), tr("CPU ms"),
                       tr("Wait ms"), tr("Buffer gets"), tr("Reads"), tr("Rows")}, 2);
    statements->setObjectName("traceStatements");
    statements->setColumnWidth(1, 142);
    statements->setColumnWidth(4, 112);
    statements->setColumnWidth(7, 100);
    statements->setMinimumWidth(920);
    detail->addWidget(statements, 1, 0, 1, 2);
    connect(statements->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &toWorksheetTrace::selectStatement);
    sql = new QPlainTextEdit;
    sql->setReadOnly(true);
    sql->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    sql->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
    sql->setMinimumHeight(100);
    operations = table({tr("Execution plan · Operation"), tr("Rows"), tr("Time ms")}, 1);
    operations->setObjectName("tracePlan");
    operations->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    auto *statementDetail = new QHBoxLayout;
    statementDetail->addWidget(sql, 4);
    statementDetail->addWidget(operations, 6);
    detail->addLayout(statementDetail, 2, 0, 1, 2);
    calls = grid({tr("Database calls"), tr("Count"), tr("Elapsed ms"), tr("CPU ms"), tr("Rows")});
    events = grid({tr("Non-idle waits"), tr("Count"), tr("Total ms"), tr("Avg ms"), tr("Max ms")});
    calls->setColumnWidth(2, 105);
    detail->addWidget(calls, 3, 0);
    detail->addWidget(events, 3, 1);
    other = grid({tr("Excluded from summary"), tr("Count"), tr("Total ms"), tr("Avg ms"), tr("Max ms")});
    other->setMinimumHeight(68);
    detail->addWidget(other, 4, 0, 1, 2);
    for (auto *tree : {calls, events, other})
        connect(tree->model(), &QAbstractItemModel::rowsInserted, tree, [tree](const QModelIndex &, int first, int last) {
            for (int row = first; row <= last; ++row)
                for (int col = 1; col < tree->columnCount(); ++col)
                    tree->topLevelItem(row)->setTextAlignment(col, Qt::AlignRight | Qt::AlignVCenter);
        });
    for (int i = 1; i <= 4; ++i)
        detail->setRowStretch(i, i == 2 ? 5 : i == 4 ? 1 : 3);
    detail->setColumnStretch(0, 1);
    detail->setColumnStretch(1, 1);
    layout->addWidget(reportPane);
    reportPane->hide();
    sheet.ResultTab->addTab(this, tr("SQL Trace"));
    timer = new QTimer(this);
    timer->setInterval(250);
    connect(timer, &QTimer::timeout, this, &toWorksheetTrace::tick);
    connect(sheet.EditSplitter, &QSplitter::splitterMoved, this, &toWorksheetTrace::updateStop);
    connectionChanged();
}

toWorksheetTrace::~toWorksheetTrace()
{
    cancel.request_stop();
}

void toWorksheetTrace::connectionChanged()
{
    const bool oracle = sheet.connection().providerIs("Oracle");
    pageAction->setVisible(oracle);
    sheet.ResultTab->setTabVisible(sheet.ResultTab->indexOf(this), oracle);
    ++generation;
    run.reset();
    reportPane->hide();
    identity->setText(tr("SQL Trace · %1 · %2").arg(sheet.connection().label(), sheet.schema()));
    transition(State::Ready, tr("Start records this session without running the editor text."));
}

void toWorksheetTrace::showPage()
{
    sheet.slotUnhideResults();
    sheet.ResultTab->setCurrentWidget(this);
    if (sheet.EditSplitter->sizes().value(1) < 240)
        sheet.EditSplitter->setSizes({2, 3});
    updateStop();
}

void toWorksheetTrace::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (state == State::Ready && reportPane->isHidden())
        identity->setText(tr("SQL Trace · %1 · %2 · %3").arg(sheet.connection().label(), sheet.schema(), sheet.windowTitle()));
    updateStop();
}

void toWorksheetTrace::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    updateStop();
}

bool toWorksheetTrace::holds() const
{
    return state != State::Ready && state != State::Local;
}

bool toWorksheetTrace::busy() const
{
    return state == State::Starting || state == State::Stopping || state == State::Reading
        || state == State::Checking || state == State::Committing || state == State::RollingBack;
}

bool toWorksheetTrace::blocksCommand() const
{
    if (!busy())
        return false;
    Utils::toStatusMessage(tr("SQL Trace is using this session. Wait for it to finish, then try again."), false, false);
    return true;
}

bool toWorksheetTrace::recording() const
{
    return state == State::Recording || state == State::Pending || state == State::Unconfirmed;
}

QToolButton *toWorksheetTrace::createToolbarStop(QWidget *parent)
{
    auto *button = new QToolButton(parent);
    button->setDefaultAction(stop);
    styleTraceStop(button);
    button->setVisible(sheet.m_worksheetToolbar->actions().contains(stop));
    connect(this, &toWorksheetTrace::stopOnToolbar, button, &QWidget::setVisible);
    return button;
}

void toWorksheetTrace::updateStop()
{
    auto *bar = sheet.m_worksheetToolbar;
    const bool here = isVisible() && sheet.EditSplitter->sizes().value(1) > 0;
    bannerStop->setVisible(recording() && here);
    if (recording() && !here)
    {
        if (!bar->actions().contains(stop))
        {
            bar->insertAction(bar->actions().value(0), stop);
            if (auto *button = qobject_cast<QToolButton *>(bar->widgetForAction(stop)))
                styleTraceStop(button);
            emit stopOnToolbar(true);
        }
    }
    else if (bar->actions().contains(stop))
    {
        bar->removeAction(stop);
        emit stopOnToolbar(false);
    }
}

void toWorksheetTrace::transition(State next, const QString &message)
{
    const bool wasBusy = busy();
    const bool wasRecording = recording();
    state = next;
    // The user can work in the session again: what the last look for a
    // transaction found no longer holds.
    if (run && recording())
        run->preserve = true;
    if (wasRecording != recording())
    {
        const bool dark = toLook::dark();
        statusStrip->layout()->setContentsMargins(recording() ? QMargins(14, 7, 10, 7) : QMargins());
        statusStrip->setStyleSheet(recording() ? QStringLiteral(
            "QFrame#traceBanner { background: %1; border: 1px solid %2; border-left: 4px solid %3;"
            " border-radius: 4px; }"
            "QLabel#traceStatus { background: transparent; color: %3; font-weight: 600; }")
            .arg(dark ? "#462023" : "#ffe9e7", dark ? "#944343" : "#ec9d96",
                 dark ? "#ffaba0" : "#a01c16") : QString());
    }
    if (wasBusy != busy())
    {
        sheet.Output->traceBusy = busy();
        // Painting, copying or opening a LOB can read its locator through
        // the same session, even after the last fetch has finished.
        if (auto *model = sheet.Result->model())
            model->setProperty("traceBusy", busy());
        sheet.Result->setEnabled(!busy());
        if (!busy())
            sheet.Result->viewport()->update();
        sheet.Schema->setEnabled(!busy());
        sheet.outputAct->setEnabled(!busy());
        sheet.lockConnectionAct->setEnabled(!busy());
    }
    start->setVisible(state == State::Ready);
    start->setText(reportPane->isHidden() ? tr("Start trace") : tr("New trace…"));
    open->setVisible(state == State::Ready);
    copy->setVisible(run && !busy() && !run->ids.isEmpty());
    newTab->setVisible(run && !busy() && run->needsTab);
    options->setVisible(state == State::Ready && reportPane->isHidden());
    recordingHint->setVisible(state == State::Recording);
    status->setText(message);
    stop->setEnabled(state == State::Recording || state == State::Unconfirmed);
    stop->setText(state == State::Pending ? tr("Stopping after this operation")
                  : state == State::Unconfirmed ? tr("Retry Stop trace") : tr("Stop trace"));
    updateStop();
    if (sheet.Trace)
        sheet.slotSetCaption();
    if (recording())
        timer->start();
    else
        timer->stop();
}

bool toWorksheetTrace::occupied() const
{
    return sheet.working() || sheet.Result->running() || !sheet.assistantUse.isNull()
        || sheet.Result->fetchState() == toEventQuery::Fetch::Reading
        || (sheet.LockedConnection && (*sheet.LockedConnection)->query());
}

void toWorksheetTrace::begin()
{
    if (state != State::Ready || closing)
        return;
    if (!reportPane->isHidden())
    {
        reportPane->hide();
        connectionChanged();
        identity->setText(tr("SQL Trace · %1 · %2").arg(sheet.connection().label(), sheet.schema()));
        return;
    }
    if (binds->isChecked() && QMessageBox::warning(this, tr("Record bind values?"),
            tr("Actual parameter values, including sensitive data, may be written to the server trace file. Record binds for this trace?"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    if (occupied() || sheet.Closing)
    {
        status->setText(tr("Finish the current operation or close the result before starting SQL Trace."));
        return;
    }
    cancel = {};
    run = std::make_shared<TraceRun>();
    run->loan = sheet.LockedConnection;
    run->schema = sheet.schema();
    run->plan = plans->currentData().toString();
    run->waits = waits->isChecked();
    run->binds = binds->isChecked();
    binds->setChecked(false);
    transition(State::Starting, tr("Checking this session and starting SQL Trace…"));
    dispatch();
}

void toWorksheetTrace::requestStop()
{
    if (state != State::Recording && state != State::Unconfirmed)
        return;
    transition(State::Pending, tr("Stopping after this operation. Finish reading or close any paused result."));
    tick();
}

bool toWorksheetTrace::closeAfterStop()
{
    if (!holds())
        return true;

    // A close, unlike Stop trace, also closes a read-only result that
    // has returned its first rows. A running statement is never
    // interrupted without asking.
    if (!busy() && !sheet.working() && sheet.Result->running() && sheet.m_FirstDataReceived)
        sheet.resultGivesWay();

    // The tab's own statement can be stopped with the tab. Run Script and
    // the assistant's queue go on by themselves, so they end first.
    const auto running = [this] {
        return !sheet.m_scriptProgress && sheet.assistantUse.isNull() && (sheet.working() || sheet.Result->running());
    };
    // An earlier close can still wait for a keep-alive that owns the
    // session. The session is then ended when that call returns.
    const bool checked = closing && state == State::Pending && !run->reserved && !occupied();
    if (busy() || running() || checked)
    {
        const auto pending = run;
        const State phase = state;
        // Cancel declines only the forced close. deliver() waits for
        // this question before continuing any earlier close request.
        if (phase != State::Reading || pending->preserve.load())
        {
            const QString reason = busy() || checked
                ? tr("Oracle is still working. Close this tab and end its session when the call returns? "
                     "Cancel to wait. Pending changes will be rolled back unless a commit already in progress succeeds.")
                : tr("A statement is still running. Stop it, close this tab and end its session? "
                     "Cancel keeps the tab open. Pending changes will be rolled back unless a commit already in progress succeeds.");
            if (Utils::toAskUser(this, QMessageBox::Warning, tr("End traced session?"), reason,
                                 {tr("End session"), tr("Cancel")}, 1, 1, { 0 }) != 0)
                return false;
        }
        if (!holds())
            return true;
        if (pending != run || (!busy() && !running() && occupied()))
            return false;
        // The worker owns its reference until the call returns. Invalidate
        // its reply without reading mutable fields or touching its session.
        ++generation;
        cancel.request_stop();
        if (auto *model = sheet.Result->model())
            pending->retiredRows.swap(model->getRawData());
        sheet.LockedConnection.clear();
        sheet.Output->setConnection(sheet.LockedConnection);
        // Start can still be writing the session identifiers. Do not
        // let transition inspect them while it updates the controls.
        run.reset();
        transition(State::Ready, {});
        // The canceled statement holds the session until the tab is gone.
        // Let go after it, so that the rollback stays out of this thread.
        QTimer::singleShot(0, qApp, [pending] {});
        return true;
    }
    if (!occupied())
    {
        closing = true;
        closeFrom = state == State::Unconfirmed ? State::Unconfirmed : State::Recording;
        if (state == State::Pending)
            tick();
        else
            requestStop();
        Utils::toStatusMessage(tr("Closing this tab after SQL Trace stops. If disconnecting or exiting, try again once the tab closes."), false, false);
    }
    else
        Utils::toStatusMessage(tr("SQL Trace is still active. Finish the current operation before closing this tab."));
    return false;
}


void toWorksheetTrace::tick()
{
    if (!run || !run->loan)
        return;
    const bool idle = !occupied();
    // Reserve only across trace calls. An in-flight keep-alive owns the
    // session until it returns, so retry on the next tick without waiting.
    if (idle && !run->reserved)
    {
        run->reserved = run->loan->reserveForTrace();
        if (!run->reserved)
            return;
    }
    if (idle && (*run->loan)->isBroken())
    {
        closing = false;
        run->lost = true;
        transition(State::Ready, tr("Stop unconfirmed. The session was lost. Any uncommitted work in it was lost. Open a local trace if available."));
        release();
        showPage();
        return;
    }
    if (state == State::Pending && idle)
    {
        if (closing)
            transition(State::Checking, tr("Checking for uncommitted changes…"));
        else
            transition(State::Stopping, tr("Stopping SQL Trace…"));
        dispatch();
    }
    else if (run->reserved)
    {
        run->loan->releaseTrace();
        run->reserved = false;
    }
    if (state == State::Recording)
        status->setText(run->warning + tr("● Tracing · %1 s · Waits %2 · Binds %3 · %4")
                        .arg(elapsed.elapsed() / 1000).arg(run->waits ? tr("on") : tr("off"),
                         run->binds ? tr("on") : tr("off"), plans->currentText()));
}

// One call at a time, with a connection use acquired before scheduling.
// Workers never dereference a widget, even to test whether it is still alive.
void toWorksheetTrace::dispatch()
{
    auto &database = sheet.connection();
    auto use = toConnectionUse::ifOpen(database);
    auto task = run;
    const auto serial = ++generation;
    const auto phase = state;
    QTimer::singleShot(30000, this, [this, serial] {
        if (generation == serial && busy())
            status->setText(state == State::Reading
                ? tr("Trace stopped. Oracle is still reading the file. Other tabs remain available.")
                : tr("Still waiting for Oracle. This session is reserved until the call returns."));
    });
    QPointer<toWorksheetTrace> target(this);
    QThreadPool::globalInstance()->start([task, phase, serial, target, use, &database,
                                         before = std::exchange(beforeTraceCall, {}), token = cancel.get_token()] {
        task->error.clear();
        try
        {
            if (!use.held())
                throw tr("The connection is closing.");
            if (before)
                before();
            if (phase == State::Starting)
                task->begin(database);
            else if (phase == State::Checking)
            {
                toTestBarrier::at("trace.check");
                task->preserve = (*task->loan)->hasTransaction();
            }
            else if (phase == State::Committing)
                (*task->loan)->commit();
            else if (phase == State::RollingBack)
                (*task->loan)->rollback();
            else if (phase == State::Stopping)
                task->disable();
            else
                task->readServer(token);
        }
        catch (...)
        {
            task->error = errorText();
        }
        task->lost = task->reserved && (*task->loan)->isBroken();
        QMetaObject::invokeMethod(qApp, [target, serial, task] {
            if (target && target->generation == serial && target->run == task)
                target->deliver(serial);
        }, Qt::QueuedConnection);
    });
}

void toWorksheetTrace::finishClose()
{
    // The user resolved the transaction. Even a manual lock or DBMS
    // Output must now let the worker retire the altered session.
    transition(State::Ready, {});
    sheet.LockedConnection.clear();
    sheet.Output->setConnection(sheet.LockedConnection);
    run.reset();
    QTimer::singleShot(0, this, &toWorksheetTrace::closeWhenFree);
}

// A question, a menu and a drag each run their own event loop, which can
// belong to a widget of this tab. Neither start a transaction question
// inside one nor change tabs behind its owner's back.
static bool interrupts()
{
    return toQuestion::waiting() || QApplication::activeModalWidget() || QApplication::activePopupWidget()
        || QApplication::mouseButtons() != Qt::NoButton;
}

void toWorksheetTrace::deliver(quint64 serial)
{
    if (serial != generation || !run)
        return;
    if (interrupts())
    {
        QTimer::singleShot(50, this, [this, serial] { deliver(serial); });
        return;
    }
    complete();
}

void toWorksheetTrace::closeWhenFree()
{
    if (interrupts())
    {
        QTimer::singleShot(50, this, &toWorksheetTrace::closeWhenFree);
        return;
    }
    QPointer<toWorksheet> tab(&sheet);
    auto &workspace = toWorkSpaceSingle::Instance();
    if (workspace.toolWindowList().contains(tab))
        workspace.closeToolWidget(tab);
    else
        tab->slotClose();
    if (tab)
        tab->Trace->closing = false;
}

void toWorksheetTrace::complete()
{
    if ((state == State::Checking || state == State::Committing || state == State::RollingBack) && !run->lost)
    {
        const auto resume = [this] {
            closing = false;
            run->loan->releaseTrace();
            run->reserved = false;
            transition(closeFrom, closeFrom == State::Unconfirmed
                       ? tr("Stop unconfirmed. Retry Stop or close the tab to end this session.")
                       : tr("Close canceled. SQL Trace is still active."));
        };
        if (!closing || !run->error.isEmpty())
        {
            resume();
            if (!run->error.isEmpty())
                Utils::toStatusMessage(run->error);
            return;
        }
        if (state == State::Checking && run->preserve)
        {
            const int answer = Utils::toAskUser(this, QMessageBox::Warning, tr("Uncommitted changes"),
                tr("This session has uncommitted changes.\n\nCommit saves them, Rollback discards them, Cancel leaves the session open."),
                {tr("&Commit"), tr("&Rollback"), tr("Cancel")}, 2, 2, { 1 });
            if (answer != 0 && answer != 1)
                return resume();
            transition(answer == 0 ? State::Committing : State::RollingBack, tr("Finishing the transaction…"));
            dispatch();
            return;
        }
        sheet.m_transactionSeen = false;
        sheet.setNeedCommit(false);
        if (closeFrom != State::Unconfirmed)
        {
            transition(State::Stopping, tr("Stopping SQL Trace…"));
            dispatch();
            return;
        }
        if (Utils::toAskUser(this, QMessageBox::Warning, tr("End traced session?"),
                             tr("Oracle did not confirm Stop. End this session and close the tab? "
                                "Cancel keeps the session open for another Stop attempt."),
                             {tr("End session"), tr("Cancel")}, 1, 1, { 0 }) != 0)
            return resume();
        finishClose();
        return;
    }
    if (state == State::Starting && run->loan && run->uncertain)
    {
        sheet.LockedConnection = run->loan;
        sheet.m_sessionIds = run->ids;
        identity->setText(tr("SQL Trace · %1 · SID %2 / %3").arg(run->location, run->ids.value(0), run->ids.value(1)));
    }
    if (closing && state == State::Stopping && run->error.isEmpty() && !run->lost)
        return finishClose();
    if (state == State::Reading)
    {
        if (run->lost)
            run->error.prepend(tr("The session was lost. Any uncommitted work in it was lost. "));
        transition(State::Ready, tr("Trace stopped. %1").arg(run->error));
        release();
        if (run->error.isEmpty())
            showReport(std::move(run->result));
        else
            status->setText(tr("Trace stopped. %1 Open a local trace file.").arg(run->error));
        return;
    }
    if (run->lost || !run->error.isEmpty())
    {
        closing = false;
        const bool retry = run->uncertain && !run->lost;
        QString loss;
        if (run->lost)
            loss = state == State::Committing
                 ? tr("The session was lost during Commit. The outcome is unknown. Verify the changes before repeating them. ")
                 : tr("The session was lost. Any uncommitted work in it was lost. ");
        transition(retry ? State::Unconfirmed : State::Ready,
                   (run->uncertain ? tr("Stop unconfirmed. ") : tr("Could not start SQL Trace. ")) + loss + run->error);
        if (!retry)
            release();
        else if (run->reserved)
        {
            run->loan->releaseTrace();
            run->reserved = false;
        }
        showPage();
        return;
    }
    if (state == State::Starting)
    {
        elapsed.start();
        transition(State::Recording, {});
        tick();
        return;
    }
    transition(State::Reading, tr("Trace stopped. Reading trace…"));
    showPage();
    dispatch();
}

void toWorksheetTrace::release()
{
    if (run->reserved)
        run->loan->releaseTrace();
    if (run->loan && run->loan == sheet.LockedConnection
        && (run->lost || (!run->preserve && !sheet.lockConnectionActClicked && !sheet.outputAct->isChecked())))
    {
        sheet.LockedConnection.clear();
        sheet.Output->setConnection(sheet.LockedConnection);
        sheet.outputAct->setChecked(false);
        sheet.m_transactionSeen = false;
        sheet.m_sessionIds.clear();
        sheet.lockConnectionActClicked = false;
        QSignalBlocker block(sheet.lockConnectionAct);
        sheet.lockConnectionAct->setChecked(false);
        sheet.showKept();
        sheet.setNeedCommit(false);
    }
    if (run->reserved && run->loan == sheet.LockedConnection)
        kept = run->loan;
    retire(std::move(run->loan));
}

void toWorksheetTrace::retireKeptSession()
{
    // A later Commit or Unlock can be the last owner of a traced session.
    // Closing that physical connection can take a network round trip.
    if (sheet.LockedConnection && sheet.LockedConnection == kept.toStrongRef())
    {
        kept.clear();
        retire(std::move(sheet.LockedConnection));
    }
}

void toWorksheetTrace::loadFile()
{
    if (state != State::Ready || closing)
        return;
    const QString file = QFileDialog::getOpenFileName(this, tr("Open local SQL trace"), {}, tr("Oracle trace (*.trc *.TRC);;All files (*)"));
    if (file.isEmpty() || state != State::Ready)
        return;
    readLocalFile(file);
}

void toWorksheetTrace::readLocalFile(const QString &file)
{
    reportPane->hide();
    run.reset();
    identity->setText(tr("Local trace · %1").arg(QFileInfo(file).fileName()));
    transition(State::Local, tr("Reading trace…"));
    QPointer<toWorksheetTrace> target(this);
    QThreadPool::globalInstance()->start([file, target, serial = ++generation, token = cancel.get_token()] {
        QFile input(file);
        Report result;
        if (input.open(QIODevice::ReadOnly))
            result = toSqlTrace::read(input, token);
        else
            result.error = input.errorString();
        QMetaObject::invokeMethod(qApp, [target, serial, result = std::move(result)]() mutable {
            if (target && target->generation == serial)
                target->showReport(std::move(result));
        }, Qt::QueuedConnection);
    });
}

namespace
{
QString idOf(const Statement &statement)
{
    return statement.sqlId.isEmpty() ? QObject::tr("Unknown") : statement.sqlId;
}

QString summaryOf(const Report &report)
{
    if (report.partial())
    {
        QStringList parts{QObject::tr("Partial report")};
        if (report.truncated)
            parts << QObject::tr("Trace cut off");
        if (report.skipped)
            parts << QObject::tr("Lines skipped %1 (first at %2)").arg(number(report.skipped)).arg(number(report.firstSkipped));
        if (!report.error.isEmpty())
            parts << report.error;
        parts << QObject::tr("%1 ms recorded. Ranking withheld.").arg(ms(report.elapsed));
        return parts.join(" · ");
    }
    if (!report.elapsed || report.statements.isEmpty())
        return QObject::tr("No measured top-level statement time.");
    const auto &lead = report.statements.first();
    QString result = QObject::tr("%1 took %2 of %3 ms (%4%).")
        .arg(idOf(lead), ms(lead.total.elapsed), ms(report.elapsed))
        .arg(qRound(100.0 * lead.total.elapsed / report.elapsed));
    QString name;
    qint64 longest = 0;
    for (auto i = lead.waits.cbegin(); i != lead.waits.cend(); ++i)
        if (i->total > longest)
        {
            name = i.key();
            longest = i->total;
        }
    if (longest)
        result += QObject::tr(" Largest non-idle wait for this SQL was %1 at %2 ms.").arg(name, ms(longest));
    return result;
}

void fillWaits(QTreeWidget *tree, const QMap<QString, Wait> &list, const QString &prefix = {})
{
    auto names = list.keys();
    std::stable_sort(names.begin(), names.end(), [&](const auto &a, const auto &b) {
        return list[a].total > list[b].total;
    });
    for (const QString &name : names)
    {
        const auto w = list[name];
        new QTreeWidgetItem(tree, {prefix + name, number(w.count), ms(w.total),
                                   ms(double(w.total) / w.count), ms(w.maximum)});
    }
}
}

void toWorksheetTrace::showReport(Report result)
{
    report = std::move(result);
    const QString source = run ? tr("Trace stopped · Server trace") : tr("Local file");
    if (report.statements.isEmpty())
    {
        transition(State::Ready, source + " · " + (report.partial() ? summaryOf(report) : tr("No complete SQL found.")));
        return;
    }
    reportPane->show();
    if (run)
        identity->setText(tr("Trace report · %1 · SID %2 / %3 · %4 – %5")
                          .arg(run->location, run->ids.value(0), run->ids.value(1),
                               run->started.section('T', 1), run->ended.section('T', 1)));
    transition(State::Ready, source + tr(" · Plan times include child operations. Waits may overlap elapsed time."));
    const auto unnamed = std::count_if(report.statements.cbegin(), report.statements.cend(),
                                      [](const Statement &s) { return s.sql.isEmpty(); });
    summary->setText(summaryOf(report) + (unnamed ? tr(" SQL text unavailable for %1 cursor(s).").arg(number(unnamed)) : QString())
                     + (report.cuts ? tr(" Oracle left out part of SQL text longer than 4,000 bytes in %1 place(s), marked \u2026")
                                      .arg(number(report.cuts)) : QString()));
    other->clear();
    fillWaits(other, report.idle, tr("Idle · "));
    fillWaits(other, report.unclassified, tr("Unclassified · "));
    fillWaits(other, report.outside, tr("No statement · "));
    other->setVisible(other->topLevelItemCount() > 0);
    auto *model = static_cast<TraceTable *>(statements->model());
    model->replace(report.statements.size(), [rows = report.statements](int i, int col, int role) -> QVariant {
        const auto &s = rows.at(i);
        if (role == Qt::ToolTipRole)
        {
            if (col == 0 && !s.sql.isEmpty())
                return QStringLiteral("<pre>%1</pre>").arg(s.sql.toHtmlEscaped());
            if (col == 1)
                return tr("Lines %1–%2 · Depth %3").arg(number(s.firstLine), number(s.lastLine), number(s.depth))
                       + (s.plan ? tr(" · Plan hash value %1").arg(s.plan) : QString());
            return {};
        }
        switch (col)
        {
            case 0:
            {
                const QString text = s.sql.isEmpty() ? tr("SQL text unavailable") : s.sql.simplified();
                return s.error ? QStringLiteral("ORA-%1 · %2").arg(s.error, 5, 10, QChar('0')).arg(text) : text;
            }
            case 1: return idOf(s);
            case 2: return number(s.calls[Execute].count);
            case 3: return number(s.calls[Parse].count);
            case 4: return ms(s.total.elapsed);
            case 5: return ms(s.total.cpu);
            case 6:
            {
                double waited = 0;
                for (const auto &event : s.waits)
                    waited += event.total;
                return s.waits.isEmpty() ? QStringLiteral("—") : ms(waited);
            }
            case 7: return number(s.total.gets);
            case 8: return number(s.total.reads);
            case 9: return number(s.total.rows);
        }
        return {};
    });
    statements->setCurrentIndex(model->index(0, 0));
}


void toWorksheetTrace::selectStatement()
{
    const int index = statements->currentIndex().row();
    if (index < 0 || index >= report.statements.size())
        return;
    const auto &s = report.statements.at(index);
    sql->setPlainText(s.sql.isEmpty() ? tr("The trace supplied no SQL text for this cursor.") : s.sql);
    calls->clear();
    const QStringList phases{tr("Parse"), tr("Execute"), tr("Fetch")};
    for (int i = 0; i < 3; ++i)
    {
        const auto &c = s.calls[i];
        new QTreeWidgetItem(calls, {phases[i], number(c.count), ms(c.elapsed), ms(c.cpu), number(c.rows)});
    }
    events->clear();
    fillWaits(events, s.waits);
    if (s.waits.isEmpty())
        new QTreeWidgetItem(events, QStringList{run && !run->waits ? tr("Wait events were off") : tr("No non-idle waits recorded")});
    struct PlanRow { int plan, step, depth; };
    QList<PlanRow> rows;
    for (int i = 0; i < s.plans.size(); ++i)
    {
        const auto &plan = s.plans[i];
        if (s.plans.size() > 1)
            rows.append({i, -1, 0});
        QHash<qint64, int> depths;
        for (int j = 0; j < plan.operations.size(); ++j)
        {
            const auto &op = plan.operations[j];
            const int depth = qMin(32, depths.value(op.parent, -1) + 1);
            depths[op.id] = depth;
            rows.append({i, j, depth});
        }
    }
    const QString missing = run && run->plan == "NEVER" ? tr("Row statistics were off") : tr("No plan recorded");
    auto *model = static_cast<TraceTable *>(operations->model());
    model->replace(rows.isEmpty() ? 1 : rows.size(), [rows, plans = s.plans, missing](int i, int col, int role) -> QVariant {
        if (role != Qt::DisplayRole)
            return {};
        if (rows.isEmpty())
            return col == 0 ? missing : QString();
        const auto row = rows.at(i);
        if (row.step < 0)
            return col == 0 ? tr("Plan %1").arg(row.plan + 1) : QString();
        const auto &op = plans.at(row.plan).operations.at(row.step);
        if (col == 0)
            return QString(2 * row.depth, ' ') + QString::number(op.id) + "  " + op.operation;
        if (col == 1)
            return number(op.rows);
        return op.elapsed < 0 ? QStringLiteral("—") : ms(op.elapsed);
    });
}
