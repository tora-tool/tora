// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include <QtCore/QPointer>
#include <QtCore/QSaveFile>
#include "parsing/toscriptsplit.h"
#include "core/toimportcheck.h"
#include "core/tosubstitution.h"
#include "core/toquestion.h"
#include "core/toglobalevent.h"
#include "core/toraversion.h"
#include "assistant/toassistantsession.h"
#include "debugger/todebugwindow.h"
#include "core/toshellpart.h"
#include "core/torowsmessage.h"

#include "assistant/toassistantgui.h"

#include "core/toconfiguration.h"
#include "core/todatabaseconfig.h"
#include "core/toconnection.h"
#include "core/toconnectionsubloan.h"
#include "core/tosessionstate.h"
#include "core/totool.h"
#include "core/toglobalconfiguration.h"
#include "core/toconnectionregistry.h"
#include "core/toeventquery.h"
#include "core/tometadataindexer.h"
#include "editor/toworksheettext.h"
#include "tools/toworksheet.h"
#include "result/toresulttabledata.h"
#include "widgets/toresultmodeledit.h"
#include "tools/toresulttableviewedit.h"
#include "tools/toimportassist.h"
#include "tools/toimportassisttools.h"
#include "tools/toimportdata.h"
#include "core/topolicy.h"
#include "assistant/toassistantlog.h"
#include "tools/toplsqltext.h"
#include "tools/toplsqleditor.h"
#include "widgets/toworkspace.h"

#include <QtWidgets/QDialog>
#include <Qsci/qsciscintilla.h>
#include <QtCore/QCoreApplication>
#include <QtGui/QTextDocument>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QTextEdit>
#include <QtCore/QDateTime>
#include <algorithm>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QRegularExpression>
#include <QtCore/QSettings>
#include <QtCore/QStandardPaths>
#include <QtCore/QTimer>
#include <QtCore/QElapsedTimer>
#include <QtGui/QAction>
#include <QtCore/QEvent>
#include <QtWidgets/QApplication>
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>

#include <algorithm>
#include <memory>

// Text of one answer kept while a query of the assistant's is read, in
// characters; with it a query of wide rows ends before its limit of rows.
static const qint64 MostCharacters = 16 * 1000 * 1000;

namespace
{
    const char *const PreviousSql = "select dbms_metadata.get_ddl(:1, :2, :3) from dual";
    const char *const ListedSql = "select count(*) from sys.all_objects where owner = :1 and object_name = :2 and object_type = :3";
    const char *const ErrorsSql = "select line, position, text, attribute from sys.all_errors"
                                  " where owner = :1 and name = :2 and type = :3 order by sequence";
    const char *const StatusSql = "select status from sys.all_objects where owner = :1 and object_name = :2 and object_type = :3";
    // The INSTEAD OF triggers of a view
    const char *const ViewTriggersSql = "select owner, trigger_name from sys.all_triggers"
                                        " where table_owner = :1 and table_name = :2 and base_object_type = 'VIEW' order by owner, trigger_name";
    // ENABLED or DISABLED
    const char *const TriggerStateSql = "select status from sys.all_triggers where owner = :1 and trigger_name = :2";
    // What the session wrote with DBMS_OUTPUT, as one text
    const char *const OutputSql =
        "with function tora_output return clob is\n"
        "  line varchar2(32767); status integer; result clob;\n"
        "begin\n"
        "  loop\n"
        "    dbms_output.get_line(line, status);\n"
        "    exit when status <> 0;\n"
        "    result := result || line || chr(10);\n"
        "  end loop;\n"
        "  return result;\n"
        "end;\n"
        "select tora_output from dual";
}

toAssistantSession::toAssistantSession(toConnection &connection, QObject *parent)
    : QObject(parent)
    , m_connection(&connection)
    , m_server(*this, this)
{
    connectTo(connection);
}

// Sessions borrowed from the connection go back to it while it is still
// there: the queries running (each holds one) and the session kept for the
// tools. What waits is answered as failed.
void toAssistantSession::connectTo(toConnection &connection)
{
    disconnect(m_closingWatch);
    m_closingWatch = connect(&connection, &toConnection::closing, this, [this]()
    {
        m_closing = true;
        const QList<Job> waiting = m_jobs;
        dropWork();
        withdrawQuestions(true);
        Rows gone;
        gone.ok = false;
        gone.error = "the connection was closed";
        for (const Job &job : waiting)
            job.done(gone);
        emit connectionClosing();
    });
}

void toAssistantSession::dropWork()
{
    m_jobs.clear();
    m_stopScriptAt.reset();
    for (toEventQuery *query : findChildren<toEventQuery*>())
    {
        disconnect(query, nullptr, this, nullptr);
        delete query;
    }
    m_loan.reset();
    m_running = false;
}

void toAssistantSession::end(bool now)
{
    if (m_ended)
        return;
    m_ended = true;
    m_closing = true;
    disconnect(this, nullptr, nullptr, nullptr);
    setParent(nullptr);
    m_server.close();
    dropWork();
    withdrawQuestions(true);
    if (m_stays)
        return; // the last one to return sees to it
    if (now)
        delete this;
    else
        deleteLater();
}

void toAssistantSession::withdrawQuestions(bool all)
{
    const QList<Question> open = m_questions;
    for (auto each = open.crbegin(); each != open.crend(); ++each)
        if (each->box && (all || each->agents))
            each->box->reject();
}

std::shared_ptr<void> toAssistantSession::stay()
{
    ++m_stays;
    return std::shared_ptr<void>(nullptr, [here = QPointer<toAssistantSession>(this)](void *)
    {
        // (from here the event loop deletes it once this code has returned)
        if (here && --here->m_stays == 0 && here->m_ended)
            here->deleteLater();
    });
}

bool toAssistantSession::askUser(QMessageBox &box, bool agents)
{
    const std::shared_ptr<void> here = stay();
    m_questions << Question { &box, agents };
    toQuestion::exec(&box);
    m_questions.removeIf([&box](const Question &each) { return !each.box || each.box == &box; });
    return !m_closing;
}

bool toAssistantSession::busy() const
{
    return m_running || !m_jobs.isEmpty() || m_stopScriptAt;
}

void toAssistantSession::follow(toConnection &connection)
{
    if (m_closing)
        return;
    if (&connection == m_connection)
    {
        m_following.clear();
        return;
    }
    m_following = &connection;
    if (!busy())
        switchNow();
}

// Over to the connection followed. The agent learns of it at its next call,
// which is refused: a plan made on one database is not to go on unannounced
// on another, of another type perhaps.
void toAssistantSession::switchNow()
{
    if (!m_following || m_following.data() == m_connection || m_closing)
    {
        m_following.clear();
        return;
    }
    toConnection *before = m_connection;
    bool uncommitted = false;
    // any tool of the connection that holds work: a SQL Editor, or the
    // Schema Browser with rows posted on its Data tab
    for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
        if (&tool->connection() == before)
            try
            {
                uncommitted = uncommitted || tool->hasTransaction();
            }
            catch (...)
            {
            }
    const QString previous = before->description(true);
    m_connection = m_following.data();
    m_following.clear();
    m_loan.reset();
    connectTo(*m_connection);
    const toAssistantPermissions permissions = toAssistantPermissions::of(*m_connection);
    static const char *const types[] = { "Development", "Test", "Production" };
    // what was told before and not read yet stays: its "from" is where the agent last was
    if (m_changed.isEmpty())
        m_changed.insert("from", previous);
    else if (m_changed.value("from").toString() == m_connection->description(true))
    {
        // back where the agent was before it heard of the change: nothing changed for it
        m_changed = QJsonObject();
        emit connectionChanged(m_connection->description(false), permissions.type);
        return;
    }
    m_changed.insert("to", m_connection->description(true));
    m_changed.insert("connection_type", QString::fromLatin1(types[permissions.type]));
    m_changed.insert("uncommitted_on_previous", uncommitted);
    emit connectionChanged(m_connection->description(false), permissions.type);
}

QJsonObject toAssistantSession::intercept(const QString &name)
{
    if (m_changed.isEmpty())
        return QJsonObject();
    // the type as it is when the notice is read: the user may have set it since the switch
    static const char *const types[] = { "Development", "Test", "Production" };
    m_changed.insert("connection_type", QString::fromLatin1(types[qBound(0, toAssistantPermissions::of(*m_connection).type, 2)]));
    QJsonObject changed = m_changed;
    if (name == "get_context")
    {
        // it reads where it is now: told, in its answer (see amend)
        m_toldInContext = m_changed;
        m_changed = QJsonObject();
        return QJsonObject();
    }
    QJsonObject answer
    {
        { "error", QString("The connection in front changed: TOra's tools work on %1 now, no longer on %2. "
                           "This call was not run.").arg(changed.value("to").toString(), changed.value("from").toString()) },
        { "connection_changed", changed },
        { "next", QString("Call get_context to see the new connection, its type and its tabs, before anything else. "
                          "If you were in the middle of something on %1 (a change not yet committed, a compile and fix), "
                          "do not carry it over: tell the user, and ask before going on here.").arg(changed.value("from").toString()) },
    };
    if (changed.value("uncommitted_on_previous").toBool())
        answer.insert("note", QString("The worksheet on %1 has uncommitted changes. They stay there, for the user to commit or roll back.")
                      .arg(changed.value("from").toString()));
    return answer;
}

QJsonObject toAssistantSession::amend(const QString &name, const QJsonObject &result)
{
    if (name != "get_context" || m_toldInContext.isEmpty() || result.contains("error"))
        return result;
    QJsonObject answer = result;
    answer.insert("connection_changed", m_toldInContext);
    if (m_toldInContext.value("uncommitted_on_previous").toBool())
        answer.insert("note_on_previous", QString("The user went over from %1, whose worksheet has uncommitted changes. They stay "
                                                  "there, for the user to commit or roll back; do not carry work over without asking.")
                      .arg(m_toldInContext.value("from").toString()));
    m_toldInContext = QJsonObject();
    return answer;
}

toAssistantSession::~toAssistantSession()
{
}

bool toAssistantSession::listen()
{
    return m_server.listen();
}

QString toAssistantSession::socketName() const
{
    return m_server.socketName();
}

QString toAssistantSession::error() const
{
    return m_server.error();
}

void toAssistantSession::run(const toAssistantStatement &statement, const QString &statementText, const QStringList &binds,
                             int maxRows, std::function<void(const Rows &)> done)
{
    Job job;
    job.sql = toAssistantTools::positionalBinds(statementText, binds, job.values);
    job.maxRows = maxRows;
    job.one = statement.one;
    job.done = std::move(done);
    m_jobs << job;
    if (!m_running)
        next();
}

void toAssistantSession::next()
{
    if (m_closing)
    {
        m_jobs.clear();
        m_running = false;
        return;
    }
    if (m_jobs.isEmpty())
    {
        m_running = false;
        releaseOwnSession();
        // the user went to another connection while this ran: now that it is over
        if (m_following && !busy())
            QMetaObject::invokeMethod(this, &toAssistantSession::switchNow, Qt::QueuedConnection);
        return;
    }
    m_running = true;
    const Job job = m_jobs.takeFirst();
    // a script stops at its first failure: what follows of it is passed
    // over, but for its last job, which reads the output and reports
    if (m_stopScriptAt && *m_stopScriptAt && job.loan && !job.output)
    {
        next();
        return;
    }
    if (job.scriptEnd)
        m_stopScriptAt.reset();
    // a job that must not run without the one before it having worked
    if (job.unless && *job.unless)
    {
        Rows rows;
        rows.ok = false;
        rows.error = QStringLiteral("not run");
        job.done(rows);
        next();
        return;
    }
    // a step with no statement: what it reports, at its place in the queue
    if (job.sql.isEmpty())
    {
        // (it may ask the user, and the session may be gone after that)
        const QPointer<toAssistantSession> self(this);
        job.done(Rows());
        if (self)
            next();
        return;
    }
    const auto failed = [this, job](const QString &why)
    {
        Rows rows;
        rows.ok = false;
        rows.error = why;
        job.done(rows);
        next();
    };
    try
    {
        if (!job.loan && !m_loan)
        {
            m_loan = QSharedPointer<toConnectionSubLoan>(new toConnectionSubLoan(*m_connection));
            m_loanChanged = false;
        }
        QSharedPointer<toConnectionSubLoan> loan = job.loan ? job.loan : m_loan;
        // The agent's text can leave something in the session too: a
        // setting, a variable, a lock that outlives the transaction
        const toScriptSplit::Dialect reads = dialect() == MySql ? toScriptSplit::MySql : dialect() == Postgres ? toScriptSplit::Postgres : toScriptSplit::Oracle;
        const bool changes = job.one && toSessionState::changes(job.sql, reads);
        if (changes && loan == m_loan)
            m_loanChanged = true;
        if (job.alters || changes)
            (*loan)->setAltered();
        toQueryParams params;
        for (const QString &value : job.values)
            params << value;
        toEventQuery *query = new toEventQuery(this, loan, job.sql, params, toEventQuery::READ_ALL);
        if (job.one)
            query->setOneStatement();
        auto values = std::make_shared<QStringList>();
        // Reading ends at the limit of rows when there is a row more, or
        // at the row that would take the text kept past its limit: the
        // statement is stopped, and neither that row nor what follows is
        // kept. Whole rows only, but for a first row that is too long by
        // itself: its values are cut to what fits.
        auto full = std::make_shared<bool>(false);
        auto kept = std::make_shared<qint64>(0);
        const int maxRows = job.maxRows;
        // Qt's MySQL driver has the whole result in memory when the statement
        // returns: stopping saves nothing there, and the stop can hold the
        // window while it waits for the worker
        const bool stopAtLimit = !m_connection->providerIs("QMYSQL");
        const auto read = [values, full, kept, maxRows, stopAtLimit](toEventQuery *q)
        {
            const qint64 width = qint64(q->columnCount());
            const auto stop = [q, full, stopAtLimit]()
            {
                *full = true;
                if (stopAtLimit)
                    QTimer::singleShot(0, q, &toEventQuery::stop);
            };
            while (q->hasMore())
            {
                if (*full)
                {
                    q->readValue();
                    continue;
                }
                const bool rowStarts = width > 0 && values->size() % width == 0;
                if (rowStarts && ((maxRows > 0 && values->size() / width >= maxRows) || *kept >= MostCharacters))
                {
                    stop();
                    continue;
                }
                const toQValue value = q->readValue();
                // Read LOB contents while the query is alive. Render nontext
                // MySQL bytes as hexadecimal literals such as 0xCAFE.
                QString text = value.isNull() ? QString()
                               : value.isComplexType() ? value.userData()
                               : value.isBinary() ? QString::fromLatin1("0x" + value.toByteArray().toHex().toUpper())
                               : (QString) value;
                const bool firstRow = width <= 0 || values->size() < width;
                qint64 room = MostCharacters - *kept;
                // each value of the first row gets its share, so that a long
                // one leaves room for those after it
                if (firstRow && width > 0)
                    room /= width - values->size();
                if (text.size() > room)
                {
                    if (!firstRow)
                    {
                        // the row it belongs to goes, with what was kept of it
                        const qsizetype rowAt = values->size() - values->size() % width;
                        for (qsizetype i = rowAt; i < values->size(); i++)
                            *kept -= values->at(i).size();
                        values->resize(rowAt);
                        stop();
                        continue;
                    }
                    // (the tools cut long values much shorter, and say so)
                    text.truncate(room);
                }
                *kept += text.size();
                *values << text;
            }
        };
        // A statement with a limit of time is canceled when that is over
        auto timedOut = std::make_shared<bool>(false);
        QTimer *limit = nullptr;
        if (job.timeoutSeconds > 0)
        {
            limit = new QTimer(query);
            limit->setSingleShot(true);
            connect(limit, &QTimer::timeout, query, [query, timedOut]()
            {
                *timedOut = true;
                query->stop();
            });
            limit->start(job.timeoutSeconds * 1000);
        }
        connect(query, &toEventQuery::dataAvailable, this, read);
        const auto give = [values, full, job](toEventQuery *q, qint64 processed)
        {
            Rows rows;
            const qsizetype width = qsizetype(q->columnCount());
            for (const auto &column : q->describe())
                rows.columns << column.Name;
            rows.processed = processed;
            if (width > 0)
                for (qsizetype i = 0; i + width <= values->size(); i += width)
                {
                    if (job.maxRows > 0 && rows.rows.size() >= job.maxRows)
                    {
                        rows.truncated = true;
                        break;
                    }
                    rows.rows << values->mid(i, width);
                }
            if (*full)
                rows.truncated = true;
            return rows;
        };
        connect(query, &toEventQuery::error, this, [this, query, failed, timedOut, job](toEventQuery *, const toConnection::exception &problem)
        {
            disconnect(query, nullptr, this, nullptr);
            query->deleteLater();
            // (an error that comes after the statement was stopped at its
            // limit is not passed on by toEventQuery: this one is the
            // statement's own)
            failed(*timedOut ? tr("canceled: it ran longer than %1 seconds. Narrow the query or ask for a longer limit.").arg(job.timeoutSeconds)
                   : QString(problem));
        });
        connect(query, &toEventQuery::done, this, [this, query, read, give, full, job, timedOut](toEventQuery *q, unsigned long processed)
        {
            read(q);
            disconnect(query, nullptr, this, nullptr);
            query->deleteLater();
            Rows rows;
            if (*timedOut)
            {
                rows.ok = false;
                rows.error = tr("canceled: it ran longer than %1 seconds. Narrow the query or ask for a longer limit.").arg(job.timeoutSeconds);
                job.done(rows);
                next();
                return;
            }
            rows = give(q, *full ? -1 : qint64(processed));
            rows.remarks = q->remarks();
            if (job.remarkTexts && rows.remarks.warnings > 0 && rows.remarks.texts.isEmpty() && !rows.remarks.listedBy.isEmpty())
            {
                // by the statement the provider names, as the next one of the session
                Job list;
                list.loan = job.loan;
                list.sql = rows.remarks.listedBy;
                list.maxRows = 20;
                list.done = [rows, job](const Rows &listed) mutable
                {
                    // (level, code, message)
                    for (const QStringList &each : listed.rows)
                        if (listed.ok && !each.isEmpty() && !each.last().isEmpty())
                            rows.remarks.texts << each.last();
                    rows.remarks.listedBy.clear();
                    job.done(rows);
                };
                m_jobs.prepend(list);
                next();
                return;
            }
            job.done(rows);
            next();
        });
        query->start();
    }
    catch (const QString &problem)
    {
        failed(problem);
    }
    catch (...)
    {
        failed(tr("the statement could not be started"));
    }
}

QString toAssistantSession::currentSchema() const
{
    // Resolve names in the worksheet's schema or the login default (connection
    // database on MySQL). Other tools' schema selections are unrelated.
    if (dialect() == MySql)
        return m_connection->database();
    // PostgreSQL: current_schema() of the login, as stored
    if (dialect() == Postgres)
        return m_connection->ownSchema();
    return m_connection->user().toUpper();
}

bool toAssistantSession::mariaDb() const
{
    return m_connection && m_connection->mariaDb();
}

QString toAssistantSession::databaseKind() const
{
    return dialect() == MySql ? (m_connection && m_connection->mariaDb() ? QString("MariaDB") : QString("MySQL"))
           : dialect() == Postgres ? QString("PostgreSQL") : QString("Oracle");
}

// What a block runs as dynamic SQL that the database commits at once, with
// all that waits in the session; empty for none, and for a statement that
// is no block
QString toAssistantSession::commitsInside(const QString &sql) const
{
    if (dialect() == Postgres || toAssistantTools::classify(sql, dialect()) != toAssistantTools::Block)
        return QString();
    toAssistantLoss::Session where;
    where.dialect = dialect();
    where.mariaDb = mariaDb();
    where.textModes = textModes();
    const toAssistantLoss::Reading reading = toAssistantLoss::read({ sql }, where);
    return reading.parts.isEmpty() ? QString() : reading.parts.first().commits;
}

int toAssistantSession::textModes() const
{
    if (toWorksheet *sheet = worksheet())
        return sheet->textModes();
    return m_connection ? m_connection->textModes() : 0;
}

toAssistantContext::Dialect toAssistantSession::dialect() const
{
    return m_connection->providerIs("QMYSQL") ? MySql : m_connection->providerIs("QPSQL") ? Postgres : Oracle;
}

// The agent's own session on MySQL holds the metadata locks of all it read
// until its transaction ends (autocommit is off): a DDL of the user's
// waited behind them. Ended whenever the session has nothing more to do.
void toAssistantSession::releaseOwnSession()
{
    if (dialect() != MySql || !m_loan)
        return;
    try
    {
        if ((*m_loan)->transactionOpen())
            (*m_loan)->rollback();
    }
    catch (...)
    {
    }
}

QString toAssistantSession::connectionLabel() const
{
    return m_connection->description(true);
}

// Expose only worksheets belonging to this connection. Use a consistent busy
// message for tools that share the worksheet session.
static QString sessionTaken()
{
    return "not run: the session of the worksheet is running a statement of the user's, or holds one whose rows wait "
           "for the user's choice on the line under them. Nothing was started, "
           "and the statement was not touched: stopping it or waiting for it is not yours to do. Your reading tools "
           "work meanwhile, in a session of their own (running_statement shows what the user's statement is doing). "
           "Tell the user, and run this when their statement is done.";
}

toWorksheet *toAssistantSession::worksheet() const
{
    toWorksheet *sheet = qobject_cast<toWorksheet*>(toWorkSpaceSingle::Instance().currentTool());
    return sheet && &sheet->connection() == m_connection ? sheet : nullptr;
}

// The editor of the PL/SQL Editor, if that tool is in front on this
// connection: it is read and written like a worksheet's. Compiling goes
// through compile_object, which keeps the source the unit had before.
toPLSQLEditor *toAssistantSession::plsqlEditor() const
{
    toPLSQL *tool = qobject_cast<toPLSQL*>(toWorkSpaceSingle::Instance().currentTool());
    if (!tool || &tool->connection() != m_connection || !tool->currentEditor())
        return nullptr;
    return tool->currentEditor()->editor();
}

QString toAssistantSession::lastStatement() const
{
    // the later of what the worksheet ran into its grid and what a script ran there
    QDateTime sheetAt;
    const toWorksheet *sheet = worksheet();
    const QString sheetLast = sheet ? sheet->lastStatement(&sheetAt) : QString();
    if (sheetLast.isEmpty() || (!m_lastScriptStatement.isEmpty() && m_lastScriptAt > sheetAt))
        return m_lastScriptStatement;
    return sheetLast;
}

QString toAssistantSession::editorStatement() const
{
    toWorksheet *sheet = worksheet();
    if (!sheet)
    {
        // a unit of code is one statement
        toPLSQLEditor *code = plsqlEditor();
        return code ? (code->hasSelectedText() ? code->selectedText() : code->text()) : QString();
    }
    if (sheet->editor()->hasSelectedText())
        return sheet->editor()->selectedText();
    return sheet->editor()->currentStatementWaited().sql;
}

QString toAssistantSession::editorText() const
{
    toWorksheet *sheet = worksheet();
    if (sheet)
        return sheet->editor()->text();
    toPLSQLEditor *code = plsqlEditor();
    return code ? code->text() : QString();
}

QString toAssistantSession::editorSelection() const
{
    toWorksheet *sheet = worksheet();
    if (sheet)
        return sheet->editor()->hasSelectedText() ? sheet->editor()->selectedText() : QString();
    toPLSQLEditor *code = plsqlEditor();
    return code && code->hasSelectedText() ? code->selectedText() : QString();
}

toSubstitution::State toAssistantSession::editorSubstitution() const
{
    // only the SQL Editor replaces substitution variables
    if (toWorksheet *sheet = worksheet())
        return sheet->substitutionState();
    return toAssistantContext::editorSubstitution();
}

// The user types now, somewhere else than to the assistant: what is typed
// into the assistant's own panel stays there (see toolCalled).
bool toAssistantSession::userTypes()
{
    if (!toTyping::lately())
        return false;
    for (const QWidget *at = toTyping::where(); at; at = at->parentWidget())
        if (at->inherits("toAssistantDock"))
            return false;
    return true;
}

// Whatever a tool does on the screen waits for the user's typing to stop,
// and does nothing while a row of the Data tab in front is typed into.
void toAssistantSession::whenFree(std::function<void()> run, std::function<void(const QString &)> refuse)
{
    const auto busy = [this]() { return m_closing ? QString() : rowBeingTyped(); };
    if (!userTypes())
    {
        if (const QString row = busy(); !row.isEmpty())
            refuse(row);
        else
            run();
        return;
    }
    emit activity(tr("Waiting until you have stopped typing ..."));
    // (the agent's own wait for a tool is longer than this)
    static const int Longest = 20000;
    QTimer *wait = new QTimer(this);
    wait->setInterval(100);
    const std::shared_ptr<void> here = stay();
    QElapsedTimer since;
    since.start();
    connect(wait, &QTimer::timeout, this, [wait, since, here, busy, run, refuse]()
    {
        if (userTypes() && !since.hasExpired(Longest))
            return;
        wait->stop();
        wait->deleteLater();
        if (userTypes())
            refuse("the user is typing in TOra and did not stop for 20 seconds: nothing was done, so that nothing moves under their "
                   "hands. Call again later, or tell the user what you are waiting to do.");
        else if (const QString row = busy(); !row.isEmpty())
            refuse(row);
        else
            run();
    });
    wait->start();
}

namespace
{
    // What stands between the text of an editor and a block added below it:
    // the end that the last statement lacks, where one is given, and a
    // blank line. (Behind a comment that runs to the end of its line the end
    // would be part of the comment: there it gets a line of its own.)
    QString leadBelow(const QString &had, const QString &end, toScriptSplit::Dialect cut)
    {
        if (had.trimmed().isEmpty())
            return QString();
        if (end.isEmpty())
            return had.endsWith('\n') ? "\n" : "\n\n";
        const QString lastLine = had.mid(had.lastIndexOf('\n', had.endsWith('\n') ? -2 : -1) + 1);
        const bool commentBehind = lastLine.contains("--") || lastLine.contains("*/") || (cut == toScriptSplit::MySql && lastLine.contains('#'));
        if (end == ";" && !commentBehind && !had.endsWith('\n') && !had.at(had.size() - 1).isSpace())
            return ";\n\n";
        return (had.endsWith('\n') ? QString() : QString("\n")) + end + "\n\n";
    }
}

// The text of an SQL Editor is the user's. The assistant adds below it,
// and only where that changes nothing of theirs: the text is ended in
// writing, or its last statement was run as it stands. TOra's own end
// goes behind such a statement only (end). Else: why not, for the agent.
QString toAssistantSession::notBelow(toWorksheet *sheet, QString &end) const
{
    end.clear();
    const QString had = sheet->editor()->text();
    if (had.trimmed().isEmpty())
        return QString();
    const toScriptSplit::Dialect cut = dialect() == MySql ? toScriptSplit::MySql : dialect() == Postgres ? toScriptSplit::Postgres : toScriptSplit::Oracle;
    const QList<toScriptSplit::Statement> above = toScriptSplit::splitUnrun(had, cut, sheet->textModes());
    if (above.isEmpty())
        return QString();
    const toScriptSplit::Statement &last = above.last();
    static const QString unfinished("the editor in front ends in a statement the user has not finished (it has no written end and was not run as "
                                    "it stands), and TOra does not end the user's statement for them");
    if (last.undecided)
        return unfinished;
    // the end the statement lacks
    QString lacks;
    if (!last.sqlplus && last.to > 0)
    {
        const QString behind = had.mid(last.to);
        static const QRegularExpression slashLine("^[ \\t]*/[ \\t]*$", QRegularExpression::MultilineOption);
        if (slashLine.match(behind).hasMatch())
            lacks.clear();
        else if (cut == toScriptSplit::Oracle && (last.block || last.unit))
            lacks = "/";
        else if (!last.block && !last.unit)
        {
            // nothing behind it, or only a comment: no end of any kind was written
            const QString rest = behind.trimmed();
            if (rest.isEmpty() || rest.startsWith("--") || rest.startsWith("/*") || (cut == toScriptSplit::MySql && rest.startsWith('#')))
                lacks = ";";
        }
    }
    // The proof: read with a statement below it, the text must give that
    // statement by itself. (An end written inside a comment on the last
    // line is one only while nothing follows it.)
    const auto apart = [&](const QString &with)
    {
        const QList<toScriptSplit::Statement> read = toScriptSplit::splitUnrun(had + leadBelow(had, with, cut) + "select 1;\n", cut, sheet->textModes());
        return !read.isEmpty() && toScriptSplit::bare(read.last().sql, cut).simplified().compare("select 1", Qt::CaseInsensitive) == 0;
    };
    if (lacks.isEmpty() && apart(QString()))
        return QString();
    if (lacks.isEmpty())
        lacks = ";";
    // the end is TOra's to write only behind what the user ran as it stands
    if (!sheet->ranAsItStands(last.sql) || !apart(lacks))
        return unfinished;
    end = lacks;
    return QString();
}

void toAssistantSession::placeBelow(toWorksheet *sheet, const QString &sql, const QString &note, const QString &end)
{
    toWorksheetText *editor = sheet->editor();
    const toScriptSplit::Dialect cut = dialect() == MySql ? toScriptSplit::MySql : dialect() == Postgres ? toScriptSplit::Postgres : toScriptSplit::Oracle;
    // apart from what is there, with the note above it as a comment
    QString lead = leadBelow(editor->text(), end, cut);
    for (const QString &line : note.split('\n', Qt::SkipEmptyParts))
        lead += "-- " + line.trimmed() + "\n";
    QString statement = sql.trimmed();
    if (!statement.endsWith(';') && !statement.endsWith('/'))
        statement += ";";
    // (append leaves the user's cursor and selection where they are)
    const bool theirs = toTyping::in(editor);
    if (!lead.isEmpty())
        editor->append(lead);
    const int from = editor->lines() - 1;
    editor->append(statement + "\n");
    // where the user is in the editor, their cursor, their selection and
    // what they see of the text stay as they are
    if (theirs)
        return;
    const int to = qMax(from, editor->lines() - 2);
    editor->setSelection(from, 0, to, qMax(0, editor->lineLength(to) - 1));
    editor->ensureLineVisible(to);
    // the keyboard stays where the user put it
    if (!QApplication::focusWidget())
        editor->setFocus();
}

// The SQL goes to the end of the editor as a block of its own, selected, for
// the user to read: below the text of the tab in front, or into a tab of its
// own where that text ends in a statement the user has not left. Nothing is
// run.
toAssistantContext::Placed toAssistantSession::proposeSql(const QString &sql, const QString &note)
{
    Placed placed;
    toWorksheet *sheet = worksheet();
    if (!sheet)
        return placed;
    QString end;
    const QString why = notBelow(sheet, end);
    if (why.isEmpty())
    {
        placeBelow(sheet, sql, note, end);
        placed.written = true;
        emit activity(tr("SQL was put into the editor; nothing was run."));
        return placed;
    }
    QString text;
    for (const QString &line : note.split('\n', Qt::SkipEmptyParts))
        text += "-- " + line.trimmed() + "\n";
    text += sql.trimmed();
    if (!text.endsWith(';') && !text.endsWith('/'))
        text += ";";
    if (!openTab(text + "\n"))
    {
        placed.note = why + ": nothing was written, and a new tab could not be opened";
        return placed;
    }
    placed.written = true;
    placed.note = why + ". Yours went into a new editor tab, which is in front now; the user's tab is as it was.";
    emit activity(tr("SQL was put into a new editor tab (your tab ends in a statement that is not finished); nothing was run."));
    return placed;
}

// Require a read-only transaction before sending the agent's query. Roll it back
// on success or failure.
void toAssistantSession::runQuery(const QString &sql, int maxRows, int timeoutSeconds, std::function<void(const Rows &)> done)
{
    const QString statement = toAssistantTools::withoutEnd(sql.trimmed(), dialect(), textModes(), true);
    Job query;
    query.sql = statement;
    query.one = true;
    query.maxRows = maxRows;
    query.timeoutSeconds = timeoutSeconds;
    emit activity(tr("Query running (read only) ..."));
    guarded(query, false, std::move(done));
}

// The statement that asks for the plan of the agent's text. The server may
// run a function of that text while it plans, so it is sent as a query is.
// Oracle writes the plan into a table, which a read-only transaction
// refuses: there the session only refuses commits inside a function, and
// the caller reads the plan and rolls back.
void toAssistantSession::runPlan(const toAssistantStatement &statement, const QString &statementText, const QStringList &binds,
                                 int maxRows, std::function<void(const Rows &)> done)
{
    Job query;
    query.sql = toAssistantTools::positionalBinds(statementText, binds, query.values);
    query.one = statement.one;
    query.maxRows = maxRows;
    guarded(query, true, std::move(done));
}

void toAssistantSession::guarded(Job query, bool plan, std::function<void(const Rows &)> done)
{
    Job readOnly, end;
    const int timeoutSeconds = query.timeoutSeconds;
    auto result = std::make_shared<Rows>();
    const bool mysql = dialect() == MySql;
    // MySQL reads can start a transaction, making SET TRANSACTION invalid. START
    // TRANSACTION READ ONLY ends the previous one. Use max_execution_time for
    // server-side SELECT cancellation.
    Job limit, unlimit;
    if (mysql)
    {
        limit.sql = QString("set session max_execution_time = %1").arg(qMax(0, timeoutSeconds) * 1000);   // 0: none
        limit.done = [](const Rows &) {};
        unlimit.sql = "set session max_execution_time = default";
        unlimit.done = [](const Rows &) {};
    }
    // Oracle's read-only transaction holds back what the query does itself. A
    // function it calls may commit, or run DDL, in a transaction of its own:
    // that the session refuses while this is set (ORA-00034).
    Job noCommits, commits;
    const bool oracle = dialect() == Oracle;
    auto refused = std::make_shared<bool>(false);
    if (oracle)
    {
        noCommits.sql = "alter session disable commit in procedure";
        noCommits.alters = true;
        noCommits.done = [result, refused](const Rows &rows)
        {
            if (!rows.ok)
            {
                *result = rows;
                *refused = true;
            }
        };
        commits.sql = "alter session enable commit in procedure";
        // the smoke test can have this fail
        if (QCoreApplication::arguments().contains(QStringLiteral("--smoke-test")) && qEnvironmentVariableIsSet("TORA_TEST_ASSISTANT_COMMITS_STAY_OFF"))
            commits.sql += QStringLiteral(" tora_test_fails");
        commits.done = [this, result, done](const Rows &rows)
        {
            // Back as it was, by Oracle's own word; else the session is
            // closed, and the next tool gets another
            if (rows.ok && m_loan)
                (*m_loan)->setAltered(m_loanChanged);
            else
                m_loan.reset();
            done(*result);
        };
    }
    readOnly.sql = mysql ? "start transaction read only" : "set transaction read only";
    // the smoke test can have this fail
    if (QCoreApplication::arguments().contains(QStringLiteral("--smoke-test")) && qEnvironmentVariableIsSet("TORA_TEST_ASSISTANT_READONLY_FAILS"))
        readOnly.sql += QStringLiteral(" tora_test_fails");
    readOnly.unless = refused;
    readOnly.done = [result, refused](const Rows &rows)
    {
        if (!rows.ok && !*refused)
        {
            *result = rows; // then the query is not to count,
            *refused = true; // and is not sent
        }
    };
    query.unless = refused;
    query.remarkTexts = true;
    query.done = [result, oracle, plan](const Rows &rows)
    {
        if (result->ok)
            *result = rows;
        else
        {
            // no guard, so the query was not sent
            result->rows.clear();
            result->error = (oracle && plan ? "commits inside functions could not be refused, so nothing was sent: "
                             : "the read-only transaction could not be started: ") + result->error;
        }
    };
    end.sql = "rollback";
    if (mysql)
    {
        end.done = [](const Rows &) {};
        unlimit.done = [result, done](const Rows &)
        {
            done(*result);
        };
        m_jobs << limit << readOnly << query << end << unlimit;
    }
    else if (oracle && plan)
        m_jobs << noCommits << query << commits;
    else if (oracle)
    {
        end.done = [](const Rows &) {};
        m_jobs << noCommits << readOnly << query << end << commits;
    }
    else
    {
        end.done = [result, done](const Rows &)
        {
            done(*result);
        };
        m_jobs << readOnly << query << end;
    }
    if (!m_running)
        next();
}

// ---- what could be lost for good

// A list in a question shows so many lines; the rest is under Show Details
static const int MostLosses = 10;
// and so many lines of a statement
static const int MostLines = 12;

void toAssistantSession::lookUp(const QList<toAssistantLoss::Wanted> &wanted, std::function<void(const toAssistantLoss::Answers &)> then)
{
    const auto answers = std::make_shared<toAssistantLoss::Answers>();
    const Dialect on = dialect();
    // A name without a schema is one of the schema the session of the
    // worksheet is in, which a USE or ALTER SESSION may have changed; without
    // a worksheet in front, one of the login's. Where the worksheet's cannot be
    // read, it stays empty and is not known.
    toWorksheet *const sheet = worksheet();
    const auto schema = std::make_shared<QString>(on == Postgres || sheet ? QString() : currentSchema());
    if (on != Postgres && sheet && std::any_of(wanted.begin(), wanted.end(), [](const toAssistantLoss::Wanted &one) { return one.schema.isEmpty(); }))
    {
        Job where;
        try
        {
            where.loan = sheet->assistantLoan();
        }
        catch (...)
        {
        }
        if (where.loan)
        {
            where.sql = on == MySql ? "select database()" : "select sys_context('userenv', 'current_schema') from dual";
            // the smoke test can have this fail
            if (QCoreApplication::arguments().contains(QStringLiteral("--smoke-test")) && qEnvironmentVariableIsSet("TORA_TEST_ASSISTANT_SCHEMA_FAILS"))
                where.sql = "tora_test_fails";
            where.maxRows = 1;
            where.done = [schema](const Rows &rows)
            {
                if (rows.ok && !rows.rows.value(0).value(0).isEmpty())
                    *schema = rows.rows.first().first();
            };
            m_jobs << where;
        }
    }
    Job ask;
    ask.done = [this, wanted, answers, schema, on, then](const Rows &)
    {
        for (const toAssistantLoss::Wanted &one : wanted)
        {
            toAssistantLoss::Wanted full = one;
            if (full.schema.isEmpty())
                full.schema = *schema;
            // a database is in no schema; PostgreSQL looks in all of them
            if (full.schema.isEmpty() && on != Postgres && full.type != "DATABASE" && full.type != "SCHEMA")
                continue; // not known
            const QString query = full.query(on);
            if (query.isEmpty())
                continue; // not known
            Job job;
            job.sql = toAssistantTools::positionalBinds(query, { full.schema, full.name }, job.values);
            job.maxRows = 50;
            job.done = [answers, full, key = one.key()](const Rows &rows)
            {
                if (rows.ok)
                    answers->insert(key, toAssistantLoss::Answer::of(full, rows.rows));
            };
            m_jobs << job;
        }
        Job tell;
        tell.done = [answers, then](const Rows &) { then(*answers); };
        m_jobs << tell;
    };
    m_jobs << ask;
    if (!m_running)
        next();
}

void toAssistantSession::findLosses(const QStringList &statements, bool autoCommit, std::function<void(const QList<toAssistantLoss::Loss> &)> then)
{
    if (!m_connection || toAssistantPermissions::of(*m_connection).production())
        return then({});
    toAssistantLoss::Session where;
    where.dialect = dialect();
    where.mariaDb = mariaDb();
    where.textModes = textModes();
    where.autoCommit = autoCommit && toConfigurationNewSingle::Instance().option(ToConfiguration::Database::AutoCommitBool).toBool();
    // (autocommit switched on in the session itself, by a text or a routine)
    if (const toWorksheet *sheet = worksheet())
        where.sessionCommits = sheet->sessionCommits();
    const toAssistantLoss::Reading reading = toAssistantLoss::read(statements, where);
    const QList<toAssistantLoss::Wanted> wanted = toAssistantLoss::wanted(reading);
    if (wanted.isEmpty())
        return then(toAssistantLoss::losses(reading, {}));
    lookUp(wanted, [reading, then](const toAssistantLoss::Answers &answers) { then(toAssistantLoss::losses(reading, answers)); });
}

void toAssistantSession::findEngine(const QString &schema, const QString &table, std::function<void(const QString &)> then)
{
    if (!m_connection || dialect() != MySql || toAssistantPermissions::of(*m_connection).production())
        return then(QString());
    toAssistantLoss::Wanted wanted;
    wanted.schema = schema;
    wanted.name = table;
    lookUp({ wanted }, [wanted, table, then](const toAssistantLoss::Answers &answers)
    {
        const toAssistantLoss::Answer engine = answers.value(wanted.key());
        then(engine.state == toAssistantLoss::Answer::Yes ? QString()
             : engine.state == toAssistantLoss::Answer::No
             ? tr("%1 is a %2 table, which does not support transactions: this takes effect at once and cannot be rolled back.").arg(table, engine.engine)
             : tr("TOra could not find out whether %1 supports transactions. If it does not, this cannot be rolled back.").arg(table));
    });
}

toAssistantSession::Answered toAssistantSession::askLosses(const LossQuestion &question, QWidget *parent)
{
    const bool script = question.statements.size() > 1;
    int left = 0;
    bool shortened = false;
    QStringList lines = toAssistantLoss::shown(question.losses, MostLosses, left, script, &shortened);
    const bool list = script || lines.size() > 1 || left;
    QString html = question.before;
    // one statement above what it does; a long one is cut here and whole below
    bool whole = true;
    if (!script && !question.statements.isEmpty() && !question.shown)
    {
        QStringList rows = question.statements.first().trimmed().split('\n');
        whole = rows.size() <= MostLines && question.statements.first().size() <= 2000;
        if (!whole)
            rows = rows.mid(0, MostLines - 1) << QStringLiteral("...");
        html += QString("<pre style=\"white-space: pre-wrap;\">%1</pre>").arg(rows.join('\n').left(2000).toHtmlEscaped());
    }
    if (script)
        html += "<p><b>" + tr("These can lose data or code for good:").toHtmlEscaped() + "</b></p>";
    if (list)
    {
        if (left)
            lines << tr("and %1 more").arg(left);
        html += "<ul style=\"margin-left: 16px; -qt-list-indent: 0;\">";
        for (const QString &line : lines)
            html += "<li>" + (script ? line.toHtmlEscaped() : "<b>" + line.toHtmlEscaped() + "</b>") + "</li>";
        html += "</ul>";
    }
    else
        html += "<p><b>" + lines.join(' ').toHtmlEscaped() + "</b></p>";
    if (!question.reason.isEmpty())
        html += "<p>" + tr("Its reason: %1").arg(question.reason).toHtmlEscaped() + "</p>";
    if (!question.after.isEmpty())
        html += "<p>" + question.after.toHtmlEscaped() + "</p>";

    QMessageBox box(QMessageBox::Warning, question.title, question.text.toHtmlEscaped(), QMessageBox::NoButton, parent);
    box.setProperty("assistantGate", true);   // the user's to answer, never the agent's
    box.setTextFormat(Qt::RichText);
    box.setInformativeText(html);
    // what runs; above it the list in full, where the one of the question is not
    if (script || left || !whole)
    {
        int none = 0;
        QString details;
        if (left || shortened)
            details = tr("These can lose data or code for good:") + "\n"
                      + toAssistantLoss::shown(question.losses, 0, none, script).join('\n') + "\n\n";
        if (script)
            for (qsizetype i = 0; i < question.statements.size(); ++i)
                details += "-- " + tr("statement %1").arg(i + 1) + "\n" + question.statements.at(i).trimmed() + "\n\n";
        else
            details += question.statements.join('\n').trimmed();
        box.setDetailedText(details.trimmed());
    }
    QPushButton *yes = box.addButton(question.yes, QMessageBox::ActionRole);
    QPushButton *no = box.addButton(question.no, QMessageBox::RejectRole);
    box.setDefaultButton(no);
    box.setEscapeButton(no);
    emit activity(question.waiting);
    if (!askUser(box))
        return NobodyThere;
    return box.clickedButton() == yes ? Agreed : Declined;
}

void toAssistantSession::runWithConsent(const QString &sql, int kind, const QString &reason, std::function<void(const Outcome &)> done)
{
    const int modes = toAssistantTools::TextModes::active();
    findLosses({ sql }, true, [this, sql, kind, reason, done, modes](const QList<toAssistantLoss::Loss> &losses)
    {
        // (the answers of the database came after the tool's call returned)
        const toAssistantTools::TextModes reading(modes);
        runJudged(sql, kind, reason, losses, done);
    });
}

void toAssistantSession::runJudged(const QString &sql, int kind, const QString &reason, const QList<toAssistantLoss::Loss> &losses,
                                   std::function<void(const Outcome &)> done)
{
    Outcome outcome;
    // what the gate would see, in a refusal as well
    outcome.connectionType = toAssistantPermissions::of(*m_connection).type;
    toWorksheet *sheet = worksheet();
    if (!sheet)
    {
        outcome.message = "there is no worksheet of this connection in front in TOra to run it in; ask the user to open one";
        done(outcome);
        return;
    }
    // Hands off a statement of the user's that runs: this would run in the
    // same session, and starting it stopped theirs. Not waited for either.
    if (sheet->working())
    {
        outcome.message = sessionTaken();
        done(outcome);
        return;
    }
    // A statement the database commits at once commits with it whatever
    // waits in that session: the user's work, ended without their word.
    // (PostgreSQL's own commands for outside a transaction are refused by
    // its session, with its words.)
    // (a block that runs DDL as dynamic SQL commits as the DDL does)
    const QString inside = commitsInside(sql);
    outcome.commitsInside = !inside.isEmpty();
    const auto commitsTheirs = [&]()
    {
        if (dialect() == Postgres || (!toAssistantTools::commitsAtOnce(sql, dialect()) && inside.isEmpty()))
            return false;
        bool pending = false;
        try
        {
            pending = sheet->hasTransaction();
        }
        catch (...)
        {
        }
        if (!pending)
            return false;
        outcome.message = QString("not run: the session of the tab \"%1\" has uncommitted work, and %2 commits %3 "
                                  "at once, together with that work. Committing or rolling back is the user's to do: tell them, and "
                                  "call again when the tab has nothing uncommitted.")
                          .arg(sheet->windowTitle().remove('&'), databaseKind(),
                               inside.isEmpty() ? QString("a statement like this") : QString("what this block runs (%1)").arg(inside));
        emit activity(tr("A statement was not run: it would have committed the uncommitted work in %1.").arg(sheet->windowTitle().remove('&')));
        return true;
    };
    if (commitsTheirs())
    {
        done(outcome);
        return;
    }

    // The ceiling of the connection's type: on production TOra asks, whatever
    // the agent's own mode; elsewhere before what could be lost for good, and
    // the rest is the agent's business. What it saw goes into the outcome,
    // so that the result says it.
    const toAssistantPermissions permissions = toAssistantPermissions::of(*m_connection);
    outcome.connectionType = permissions.type;
    const bool loses = !losses.isEmpty() && !permissions.production();
    QString agreedOnce;
    // Test: code is made on MySQL, MariaDB and PostgreSQL by a statement, not
    // by compile_object. The user is asked as there: once for each object.
    if (permissions.type == Test)
    {
        const QString object = toAssistantTools::madeCode(sql);
        const QString agreed = m_connection->description(true) + " " + object;
        // (one question: what could be lost says more than this one)
        if (!object.isEmpty() && loses)
            agreedOnce = agreed;
        else if (!object.isEmpty() && !m_agreed.contains(agreed))
        {
            QMessageBox box(QMessageBox::Warning, tr("The assistant asks to create code"),
                            tr("The assistant wants to create or replace %1 on %2.").arg(object, m_connection->description(false)),
                            QMessageBox::NoButton, sheet->window());
            box.setProperty("assistantGate", true);   // the user's to answer, never the agent's
            box.setInformativeText((reason.isEmpty() ? QString() : tr("Its reason: %1").arg(reason) + "\n\n")
                                   + tr("It runs in the session of your worksheet. You are asked once for this object in this session."));
            box.setDetailedText(sql);
            QPushButton *yes = box.addButton(tr("Create"), QMessageBox::ActionRole);
            QPushButton *no = box.addButton(tr("Don't create"), QMessageBox::RejectRole);
            box.setDefaultButton(no);
            box.setEscapeButton(no);
            emit activity(tr("Waiting for your answer about creating %1 ...").arg(object));
            if (!askUser(box))
                return;
            outcome.askedUser = true;
            if (box.clickedButton() != yes)
            {
                outcome.declined = true;
                emit activity(tr("You declined to create %1.").arg(object));
                done(outcome);
                return;
            }
            m_agreed << agreed;
        }
    }
    if (loses)
    {
        LossQuestion question;
        question.title = tr("The assistant asks to run a statement");
        question.text = tr("The assistant wants to run this on %1:").arg(m_connection->description(false));
        question.statements << sql;
        question.losses = losses;
        question.reason = reason;
        question.yes = tr("Run it");
        question.no = tr("Don't run");
        question.waiting = tr("Waiting for your answer about a statement ...");
        const QPointer<toWorksheet> asked(sheet);
        const Answered answer = askLosses(question, sheet->window());
        if (answer == NobodyThere)
            return;
        outcome.askedUser = true;
        if (answer == Declined)
        {
            outcome.declined = true;
            emit activity(tr("You declined a statement; it was not run."));
            done(outcome);
            return;
        }
        // while the question was open the tab may have closed, or taken up work of the user's
        if (!asked)
            outcome.message = "not run: the worksheet it was for was closed while the user was asked";
        else if (sheet->working())
            outcome.message = sessionTaken();
        if (!outcome.message.isEmpty() || commitsTheirs())
        {
            done(outcome);
            return;
        }
        if (!agreedOnce.isEmpty() && !m_agreed.contains(agreedOnce))
            m_agreed << agreedOnce;
    }
    if (permissions.production())
    {
        outcome.askedUser = true;
        QString what;
        switch (kind)
        {
            case toAssistantTools::Change:
                what = toConfigurationNewSingle::Instance().option(ToConfiguration::Database::AutoCommitBool).toBool()
                       ? tr("This changes data. Your setting \"auto commit\" is on: it will be committed at once.")
                       : tr("This changes data. It runs in the session of your worksheet and is not committed: "
                            "afterwards it is yours to Commit or Roll back.");
                break;
            case toAssistantTools::Block:
                what = dialect() != Oracle ? tr("This calls a stored routine or runs a block of code. It can change anything it has the rights for, and may commit by itself.")
                       : tr("This is PL/SQL. It can change anything it has the rights for, and may commit by itself.");
                break;
            default:
                if (toAssistantTools::definitionWaits(sql, dialect()))
                {
                    what = toConfigurationNewSingle::Instance().option(ToConfiguration::Database::AutoCommitBool).toBool()
                           ? tr("This changes what is defined in the database. Your setting \"auto commit\" is on: it will be committed at once.")
                           : tr("This changes what is defined in the database. It runs in the session of your worksheet and is not committed: "
                                "afterwards it is yours to Commit or Roll back. Until then it may hold a lock that makes others wait.");
                    break;
                }
                if (!toAssistantTools::commitsAtOnce(sql, dialect()))
                {
                    what = tr("This changes a setting of the session of your worksheet. It commits nothing.");
                    break;
                }
                what = dialect() == Postgres
                       ? tr("PostgreSQL runs this outside a transaction: it takes effect at once and cannot be rolled back. "
                            "It is not run while the session of your worksheet has uncommitted work.")
                       : tr("%1 commits this at once, together with anything uncommitted in the session of your worksheet. "
                            "It cannot be rolled back.").arg(databaseKind());
        }
        // What may end the transaction behind the user's back
        const QStringList risks = toAssistantTools::mayCommit(sql, dialect());
        if (!risks.isEmpty() && kind != toAssistantTools::Definition)
            what += " " + tr("It may commit on its own: it has %1.").arg(risks.join(", "));
        const bool production = true;
        // This dialog is the one gate: an agent may be set to run its tools
        // without asking. There is no way to switch it off, on any connection.
        QMessageBox box(production ? QMessageBox::Critical : QMessageBox::Warning, tr("The assistant asks to run a statement"),
                        production ? tr("The assistant wants to run this on %1, %2:").arg(m_connection->description(false), permissions.whyProduction())
                        : tr("The assistant wants to run this on %1:").arg(m_connection->description(false)),
                        QMessageBox::NoButton, sheet->window());
        box.setProperty("assistantGate", true);   // the user's to answer, never the agent's
        box.setInformativeText(QString("<pre>%1</pre><p>%4</p><p><b>%2</b></p>%3")
                               .arg(sql.toHtmlEscaped(), what.toHtmlEscaped(),
                                    reason.isEmpty() ? QString() : tr("<p>Its reason: %1</p>").arg(reason.toHtmlEscaped()),
                                    tr("It runs exactly as shown; there are no bind values.")));
        box.setTextFormat(Qt::RichText);
        QPushButton *run = box.addButton(tr("Run it"), QMessageBox::ActionRole);
        QPushButton *no = box.addButton(tr("Don't run"), QMessageBox::RejectRole);
        box.setDefaultButton(no);
        box.setEscapeButton(no);
        emit activity(tr("Waiting for your answer about a statement ..."));
        if (!askUser(box))
            return;
        if (box.clickedButton() != run)
        {
            outcome.declined = true;
            emit activity(tr("You declined a statement; it was not run."));
            done(outcome);
            return;
        }
    }

    // into the editor, so that what ran is there to see, then run as the user
    // would; not into the source of a PL/SQL unit, which compile_object would
    // then compile with the statement in it: the activity log has it
    toAssistantContext::Unit inEditor;
    if (toAssistantTools::compileTarget(sheet->editor()->text().trimmed(), inEditor))
        emit activity(tr("Running: %1 (not written into the editor, which holds %2 %3)")
                      .arg(sql.simplified().left(200), inEditor.type, inEditor.name));
    else if (QString end; !notBelow(sheet, end).isEmpty())
        // nor behind a statement the user has not finished: it is theirs to end
        emit activity(tr("Running: %1 (not written into the editor, whose last statement is not finished)").arg(sql.simplified().left(200)));
    else
        placeBelow(sheet, sql, reason, end);
    emit activity(tr("Statement running in your worksheet ..."));
    const QPointer<toAssistantSession> self(this);
    // what kind of statement it is, in the worksheet's terms; and without the
    // semicolon that ends a statement but is no part of it
    QString statement = sql.trimmed();
    toAssistantContext::Unit unit;
    const bool code = kind == toAssistantTools::Block || (toAssistantTools::compileTarget(statement, unit) && unit.type != "VIEW");
    if (!code)
        while (statement.endsWith(';'))
            statement.chop(1);
    const toSyntaxAnalyzer::statementClassEnum type = kind == toAssistantTools::Change ? toSyntaxAnalyzer::DML
            : kind == toAssistantTools::Block ? toSyntaxAnalyzer::PLSQL : toSyntaxAnalyzer::DDL;
    // what the statement does to the transaction is seen, whatever it says it does
    const QPointer<toWorksheet> shownSheet(sheet);
    bool before = false;
    try
    {
        before = sheet->hasTransaction();
    }
    catch (...)
    {
    }
    const int seenType = outcome.connectionType;
    const bool asked = outcome.askedUser;
    const bool insideCommits = outcome.commitsInside;
    sheet->runForAssistant(statement, type, [self, done, shownSheet, before, seenType, asked, kind, insideCommits](bool error, const QString &message)
    {
        // a CREATE, ALTER or DROP changed the dictionary: the local index is
        // to know, as after compile_object, or it lists what is gone
        if (!error && kind == toAssistantTools::Definition && self)
        {
            toMetadataIndexer &indexer = toMetadataIndexer::of(*self->m_connection);
            // (while a refresh runs this asks for one more behind it: what the
            // running one read may be older than this statement)
            if (indexer.index())
                indexer.refresh();
        }
        Outcome ran;
        ran.commitsInside = insideCommits;
        ran.connectionType = seenType;
        ran.askedUser = asked;
        ran.ran = !error;
        ran.message = message;
        try
        {
            ran.transactionEnded = before && shownSheet && !shownSheet->hasTransaction();
        }
        catch (...)
        {
        }
        ran.autoCommitted = !error && shownSheet && shownSheet->autoCommitted();
        if (self)
            emit self->activity(error ? tr("The statement failed.")
                                : ran.autoCommitted ? tr("The statement ran, and your setting \"auto commit\" committed it.")
                                : tr("The statement ran; nothing was committed for you."));
        done(ran);
    });
}

bool toAssistantSession::sampleRowsAllowed() const
{
    // run_query reads rows as well; whether to ask is the agent's own mode
    return !toPolicy::isSet(QStringLiteral("DisableAssistantRowData"));
}

bool toAssistantSession::hasTransaction() const
{
    return false; // the session of the tools is the assistant's own
}

toAssistantContext::UserStatement toAssistantSession::userStatement() const
{
    UserStatement now;
    if (const toWorksheet *sheet = worksheet())
    {
        const toWorksheet::Work work = sheet->work();
        now.running = work.working;
        now.session = work.session;
        now.sql = work.sql;
        now.seconds = int(work.seconds);
    }
    return now;
}

// Any tool of the connection that holds work: a SQL Editor, or the Schema
// Browser with rows posted on its Data tab. A worksheet whose statement
// still runs answers with what it last knew, without asking its session.
bool toAssistantSession::userHasUncommitted() const
{
    for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
        if (&tool->connection() == m_connection)
            try
            {
                if (tool->hasTransaction())
                    return true;
            }
            catch (...)
            {
            }
    return false;
}

const toMetadataIndex *toAssistantSession::index() const
{
    const toMetadataIndexer *indexer = m_connection->findChild<toMetadataIndexer*>(QString(), Qt::FindDirectChildrenOnly);
    return indexer ? indexer->index() : nullptr;
}

namespace
{
    // One login to one server: the provider, the host with its port and the
    // database are all in it. A MySQL, a MariaDB and a PostgreSQL server may
    // each have the same user and database name.
    struct Login
    {
        QString provider, user, host, database;
    };
    Login loginOf(const toConnection &connection)
    {
        return { connection.provider(), connection.user(), connection.host(), connection.database() };
    }
    Login loginOf(const toConnectionOptions &options)
    {
        return { options.provider, options.username, options.host, options.database };
    }
    QString permissionsKey(const Login &login, const char *name)
    {
        QString id = login.provider + ":" + login.user.toUpper() + "@" + login.host + "|" + login.database;
        id.replace('/', '_').replace('\\', '_');
        return "Assistant/" + id + "/" + QLatin1String(name);
    }
    // As it was written before: user and database alone. Read where the
    // login has no entry of its own yet, never written.
    QString earlierKey(const Login &login, const char *name)
    {
        QString id = login.user.toUpper() + "@" + login.database;
        id.replace('/', '_').replace('\\', '_');
        return "Assistant/" + id + "/" + QLatin1String(name);
    }
    // What the user said, -1 as long as they have not
    int typeAt(const QSettings &settings, const QString &key)
    {
        return key.isEmpty() || !settings.contains(key) ? -1 : qBound(0, settings.value(key).toInt(), 2);
    }
    int typeOfLogin(const QSettings &settings, const Login &login)
    {
        const int own = typeAt(settings, permissionsKey(login, "type"));
        return own >= 0 ? own : typeAt(settings, earlierKey(login, "type"));
    }
    QString environmentKey(const QString &database)
    {
        return database.isEmpty() ? QString() : "Assistant/Database/" + database + "/type";
    }
    toAssistantPermissions permissionsFrom(int type)
    {
        toAssistantPermissions permissions;
        permissions.known = type >= 0;
        if (permissions.known)
            permissions.type = type;
        return permissions;
    }
}

namespace
{
    // The database itself, whoever connects to it and by which name: what
    // the user said of one login holds for every other. Empty until the
    // connection's index has found out which database it is.
    QString databaseOf(const toConnection &connection)
    {
        const toMetadataIndexer *indexer = connection.findChild<toMetadataIndexer*>(QString(), Qt::FindDirectChildrenOnly);
        if (!indexer)
            return QString();
        QString id = indexer->database();
        id.replace('/', '_').replace('\\', '_');
        return id;
    }
}

// Use the stricter login or database classification so an alternate connection
// cannot downgrade a production database.
toAssistantPermissions toAssistantPermissions::of(const toConnection &connection)
{
    QSettings settings;
    const Login login = loginOf(connection);
    int type = typeOfLogin(settings, login);
    const QString database = databaseOf(connection), environment = environmentKey(database);
    if (!environment.isEmpty())
    {
        // which database the login is to: a later change of the database's type reaches it
        const QString key = permissionsKey(login, "database");
        const bool found = settings.value(key).toString() != database;
        settings.setValue(key, database);
        const int said = typeAt(settings, environment);
        // said of the login before the database was known: now it is, for every login
        if (type > said)
            settings.setValue(environment, type);
        // said of the database by another login: what is shown of this one is out of date
        else if (found && said > type)
            toGlobalEventSingle::Instance().connectionTypeChanged();
        type = std::max(type, said);
    }
    return permissionsFrom(type);
}

toAssistantPermissions toAssistantPermissions::of(const toConnectionOptions &options)
{
    const QSettings settings;
    const Login login = loginOf(options);
    // the database it was a login to when it was last connected
    const QString database = settings.value(permissionsKey(login, "database")).toString();
    return permissionsFrom(std::max(typeOfLogin(settings, login), typeAt(settings, environmentKey(database))));
}

namespace
{
    // every login known to be to this database says the same: else the
    // stricter type of another login would come back at the next look
    void storeForDatabase(QSettings &settings, const QString &database, int type)
    {
        settings.setValue(environmentKey(database), type);
        settings.beginGroup("Assistant");
        for (const QString &login : settings.childGroups())
            // not an entry of the earlier form: other servers may still read it
            if (login != "Database" && login.contains('|') && settings.value(login + "/database").toString() == database)
                settings.setValue(login + "/type", type);
        settings.endGroup();
    }
}

void toAssistantPermissions::store(const toConnection &connection) const
{
    // the index does not know its database just now: what this login was
    // seen to be a login to. Else the database's stricter type came back.
    const QString database = databaseOf(connection);
    if (database.isEmpty())
    {
        store(connection.connectionOptions());
        return;
    }
    QSettings settings;
    settings.setValue(permissionsKey(loginOf(connection), "type"), type);
    storeForDatabase(settings, database, type);
    toGlobalEventSingle::Instance().connectionTypeChanged();
}

void toAssistantPermissions::store(const toConnectionOptions &options) const
{
    QSettings settings;
    const Login login = loginOf(options);
    settings.setValue(permissionsKey(login, "type"), type);
    const QString database = settings.value(permissionsKey(login, "database")).toString();
    if (!database.isEmpty())
        storeForDatabase(settings, database, type);
    toGlobalEventSingle::Instance().connectionTypeChanged();
}

QString toAssistantPermissions::whyProduction() const
{
    return known ? tr("which you have marked as PRODUCTION") : tr("whose type you have not set, so TOra treats it as PRODUCTION");
}

bool toAssistantPermissions::mayLower(QWidget *parent, const QString &connection, int type)
{
    QMessageBox box(QMessageBox::Warning, tr("Connection type"),
                    tr("%1 is marked as PRODUCTION. Mark it as %2?")
                    .arg(connection, type == toAssistantContext::Test ? tr("test") : tr("development")),
                    QMessageBox::NoButton, parent);
    box.setProperty("assistantGate", true);   // the user's to answer, never the agent's
    box.setInformativeText(type == toAssistantContext::Test
                           ? tr("TOra will no longer show you every change the assistant makes there. It will then ask once for each object compiled, "
                                "and before something that could lose data or code for good.")
                           : tr("TOra will then ask only before something that could lose data or code for good."));
    QPushButton *lower = box.addButton(tr("Change it"), QMessageBox::AcceptRole);
    QPushButton *keep = box.addButton(tr("Keep it production"), QMessageBox::RejectRole);
    box.setDefaultButton(keep);
    box.setEscapeButton(keep);
    box.exec();
    return box.clickedButton() == lower;
}

bool toAssistantPermissions::asked(const toConnection &connection)
{
    return QSettings().value(permissionsKey(loginOf(connection), "asked")).toBool();
}

void toAssistantPermissions::noteAsked(const toConnection &connection)
{
    QSettings().setValue(permissionsKey(loginOf(connection), "asked"), true);
}

QString toAssistantPermissions::projectFolder()
{
    QString folder = QSettings().value("Assistant/ProjectFolder").toString();
    if (folder.isEmpty() || !QDir(folder).exists())
        folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/assistant";
    QDir().mkpath(folder);
    return QDir(folder).absolutePath();
}

void toAssistantPermissions::setProjectFolder(const QString &folder)
{
    QSettings().setValue("Assistant/ProjectFolder", folder);
}

// ---- where the user is

namespace
{
    QList<toWorksheet*> worksheetsOf(const toConnection &connection)
    {
        QList<toWorksheet*> sheets;
        for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
            if (toWorksheet *sheet = qobject_cast<toWorksheet*>(tool))
                if (&sheet->connection() == &connection)
                    sheets << sheet;
        return sheets;
    }
}

toAssistantContext::Situation toAssistantSession::situation() const
{
    const toAssistantPermissions permissions = toAssistantPermissions::of(*m_connection);
    Situation now;
    now.connection = m_connection->description(true);
    now.connectionName = m_connection->name();
    const bool mysql = dialect() == MySql;
    const bool pg = dialect() == Postgres;
    now.user = mysql || pg ? m_connection->user() : m_connection->user().toUpper();
    // PostgreSQL's and Oracle's version is kept as MMmm (1807, 2300): shown as 18.7, 23.0
    QString version = m_connection->version();
    if ((pg || !mysql) && version.size() == 4 && version != QLatin1String("0000"))
        version = QString("%1.%2").arg(version.left(2).toInt()).arg(version.mid(2).toInt());
    now.database = QString("%1 %2").arg(m_connection->mariaDb() ? "MariaDB" : databaseKind(), version).trimmed();
    // the schema the user's worksheet runs its statements in: its own
    // drop-down, which may be another than the user's own
    now.schema = worksheet() ? (mysql || pg ? worksheet()->schema() : worksheet()->schema().toUpper()) : currentSchema();
    if (now.schema.isEmpty())
        now.schema = currentSchema();
    now.type = permissions.type;
    now.typeKnown = permissions.known;
    now.web = toConfigurationNewSingle::Instance().option(ToConfiguration::Global::AssistantWebBool).toBool();
    now.shell = toConfigurationNewSingle::Instance().option(ToConfiguration::Global::AssistantShellBool).toBool();
    now.projectFolder = toAssistantPermissions::projectFolder();
    const toWorksheet *front = worksheet();
    for (toWorksheet *sheet : worksheetsOf(*m_connection))
    {
        Tab tab;
        tab.kind = "SQL Editor";
        tab.title = sheet->windowTitle();
        tab.file = sheet->editor()->filename();
        tab.current = sheet == front;
        tab.modified = sheet->editor()->isModified();
        // an empty editor has one line that is empty: none, for the reader
        tab.lines = sheet->editor()->text().isEmpty() ? 0 : sheet->editor()->lines();
        now.tabs << tab;
        try
        {
            if (sheet->hasTransaction())
            {
                now.uncommitted = true;
                now.uncommittedIn << sheet->windowTitle();
            }
        }
        catch (...)
        {
        }
    }
    // and the other tools of the connection that hold work: the Schema
    // Browser with rows posted on its Data tab waits for a commit too
    for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
        if (&tool->connection() == m_connection && !qobject_cast<toWorksheet*>(tool))
            try
            {
                if (tool->hasTransaction())
                {
                    now.uncommitted = true;
                    now.uncommittedIn << tool->windowTitle() + QStringLiteral(": its own Commit and Rollback, inside that tool");
                }
                // a row the user has changed in a grid and not posted: nothing of it is in the database yet
                for (const toResultTableData *data : tool->findChildren<toResultTableData*>())
                    if (data->hasPending() && !data->hasUncommitted() && !now.editedIn.contains(tool->windowTitle()))
                        now.editedIn << tool->windowTitle();
            }
            catch (...)
            {
            }
    // the PL/SQL Editor's tabs, each of its editors (a package's spec and
    // body are two): read_editor and write_editor reach the one in front
    for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
    {
        toPLSQL *code = qobject_cast<toPLSQL*>(tool);
        if (!code || &code->connection() != m_connection || !code->currentEditor())
            continue;
        for (toPLSQLWidget *each : code->findChildren<toPLSQLWidget*>())
        {
            toPLSQLEditor *editor = each->editor();
            Tab tab;
            tab.kind = "PL/SQL Editor";
            tab.title = code->windowTitle();
            if (!editor->object().isEmpty())
                tab.title += QString(" (%1 %2.%3)").arg(editor->type(), editor->schema(), editor->object());
            tab.file = editor->filename();
            tab.current = tool == toWorkSpaceSingle::Instance().currentTool() && each == code->currentEditor();
            tab.modified = editor->isModified();
            tab.lines = editor->text().isEmpty() ? 0 : editor->lines();
            now.tabs << tab;
        }
    }
    if (toToolWidget *front = toWorkSpaceSingle::Instance().currentTool())
        now.front = front->windowTitle();
    now.selection = editorSelection();
    return now;
}

namespace
{
    // The user typed, pasted or dropped something into a tab the assistant
    // opened: from then on it is theirs, and its Save question too
    class OwnTabWatch : public QObject
    {
        public:
            explicit OwnTabWatch(QWidget *sheet) : QObject(sheet), Sheet(sheet) {}
        protected:
            bool eventFilter(QObject *watched, QEvent *event) override
            {
                const bool typed = event->type() == QEvent::KeyPress
                                   && (!static_cast<QKeyEvent*>(event)->text().isEmpty() || static_cast<QKeyEvent*>(event)->matches(QKeySequence::Paste));
                if (typed || event->type() == QEvent::Drop || event->type() == QEvent::InputMethod)
                    Sheet->setProperty("assistantOwnTab", false);
                return QObject::eventFilter(watched, event);
            }
        private:
            QWidget *Sheet;
    };
}

// A tab the assistant opened is its own to throw away, until the user types in it
void toAssistantSession::ownTab(toWorksheet *sheet)
{
    if (!sheet || sheet->property("assistantOwnTab").isValid())
        return;
    sheet->setProperty("assistantOwnTab", true);
    sheet->editor()->installEventFilter(new OwnTabWatch(sheet));
}

QString toAssistantSession::openTabOn(const QString &connection, const QString &text)
{
    const QString wanted = connection.trimmed();
    toConnection *found = nullptr;
    QStringList open;
    for (toConnection *each : toConnectionRegistrySing::Instance().connections())
    {
        open << each->description(false);
        if ((!each->name().isEmpty() && each->name().compare(wanted, Qt::CaseInsensitive) == 0)
                || each->description(false).compare(wanted, Qt::CaseInsensitive) == 0 || each->description(true).compare(wanted, Qt::CaseInsensitive) == 0)
            found = each;
    }
    if (!found)
        return QString("no open connection is named \"%1\"; open in TOra are: %2. Connecting is the user's to do.").arg(wanted, open.join("; "));
    toConnection *before = m_connection;
    m_connection = found;
    const bool opened = openTab(text);
    // the session goes over with the tab, as for a tab the user chooses: the next call hears of it
    m_connection = before;
    if (opened)
        follow(*found);
    return opened ? QString() : QString("a new tab could not be opened on %1").arg(found->description(false));
}

bool toAssistantSession::openTab(const QString &text)
{
    try
    {
        for (toTool *tool : ToolsRegistrySing::Instance())
        {
            if (tool->name() != "SQL Editor")
                continue;
            // a new tool is made for the connection that is current in the main window: the assistant's
            if (&toConnectionRegistrySing::Instance().currentConnection() != m_connection)
                toConnectionRegistrySing::Instance().changeConnection(*m_connection);
            toWorksheet *sheet = qobject_cast<toWorksheet*>(tool->createWindow());
            if (!sheet)
                return false;
            if (!text.isEmpty())
                sheet->editor()->setText(text);
            sheet->editor()->setFocus();
            ownTab(sheet);
            emit activity(tr("A new editor tab was opened."));
            return true;
        }
    }
    catch (...)
    {
    }
    return false;
}

// Ending a session of the database. Its work that is not committed is rolled
// back by the server, so whoever's it is: a session that is not plainly this
// TOra's own and idle is the user's to agree to, in TOra's question.
void toAssistantSession::endSession(const QString &id, std::function<void(const QJsonObject &)> done)
{
    const auto refuse = [&done](const QString &why) { done(QJsonObject { { "error", why } }); };
    const toAssistantContext::Dialect kind = dialect();
    const QString asked = QString(id).remove(' ');
    static const QRegularExpression pair("^[0-9]{1,10},[0-9]{1,10}$"), one("^[0-9]{1,12}$");
    if (kind == Oracle ? !pair.match(asked).hasMatch() : !one.match(asked).hasMatch())
        return refuse(kind == Oracle ? "id: the session as \"sid,serial#\", two numbers as the Sessions list gives them"
                                     : "id: the number of the session as the Sessions list gives it");
    const toAssistantPermissions permissions = toAssistantPermissions::of(*m_connection);
    if (permissions.production())
        return refuse("not on a connection marked Production: ending a session there is the user's to do, in the Sessions tool");
    // who it is, whether it is the session this is asked in, whether it holds a transaction, and (Oracle) the
    // client process and machine, to know a session of this TOra's own
    QString who, kill;
    if (kind == Oracle)
    {
        const QString sid = asked.section(',', 0, 0), serial = asked.section(',', 1, 1);
        who = QString("select s.username, s.program, s.machine, case when s.sid = sys_context('userenv', 'sid') then 1 else 0 end, "
                      "(select count(*) from v$transaction t where t.ses_addr = s.saddr), s.process, "
                      "(select m.machine from v$session m where m.sid = sys_context('userenv', 'sid')) "
                      "from v$session s where s.sid = %1 and s.serial# = %2").arg(sid, serial);
        kill = QString("alter system disconnect session '%1,%2' immediate").arg(sid, serial);
    }
    else if (kind == Postgres)
    {
        who = QString("select usename, application_name, coalesce(client_addr::text, 'local'), case when pid = pg_backend_pid() then 1 else 0 end, "
                      "case when backend_xid is null then 0 else 1 end, '', '' from pg_stat_activity where pid = %1").arg(asked);
        kill = QString("select pg_terminate_backend(%1)").arg(asked);
    }
    else
    {
        who = QString("select user, coalesce(db, ''), host, case when id = connection_id() then 1 else 0 end, 0, '', '' "
                      "from information_schema.processlist where id = %1").arg(asked);
        kill = QString("kill %1").arg(asked);
    }
    const QPointer<toAssistantSession> self(this);
    const QString on = m_connection->description(false);
    const bool development = permissions.type == Development;
    Job look;
    look.sql = who;
    look.maxRows = 2;
    look.done = [self, done, asked, kill, on, development, kind](const Rows &rows)
    {
        if (!self)
            return;
        if (!rows.ok)
        {
            // the server's whole statement helps nobody: what is missing does
            const bool rights = rows.error.contains("ORA-00942") || rows.error.contains("ORA-01031")
                                || rows.error.contains("denied", Qt::CaseInsensitive);
            return done(QJsonObject { { "error", rights
                                        ? QString("this login may not read the sessions (on Oracle: SELECT on V$SESSION and V$TRANSACTION, as SELECT_CATALOG_ROLE "
                                                  "gives; on MySQL and MariaDB: PROCESS), so a session cannot be looked up and is not ended here")
                                        : "the sessions could not be read: " + rows.error.section('\n', 0, 0).left(300) } });
        }
        if (rows.rows.isEmpty())
            return done(QJsonObject { { "error", QString("there is no session %1 now").arg(asked) } });
        const QStringList row = rows.rows.first();
        if (row.value(3) == "1")
            return done(QJsonObject { { "error", "that is the session of your own reading tools; it is not ended" } });
        const bool working = row.value(4).toInt() > 0;
        const QString pid = QString::number(QCoreApplication::applicationPid());
        const bool ours = kind == Oracle && !row.value(6).isEmpty() && row.value(2) == row.value(6)
                          && (row.value(5) == pid || row.value(5).startsWith(pid + ":"));
        // after this answer: a question may not open inside the reading of a result
        QTimer::singleShot(0, self.data(), [self, done, asked, kill, on, development, kind, row, working, ours]()
        {
            if (!self || self->m_closing)
                return;
            const QString described = QString("%1 (%2, %3, from %4)").arg(asked, row.value(0).isEmpty() ? QString("no user") : row.value(0),
                                                                          row.value(1).isEmpty() ? QString("no program named") : row.value(1), row.value(2));
            const bool ask = !(development && ours && !working);
            if (ask)
            {
                QMessageBox box(QMessageBox::Warning, tr("The assistant asks to end a session"),
                                tr("The assistant wants to end session %1 on %2.").arg(described, on), QMessageBox::NoButton, QApplication::activeWindow());
                box.setProperty("assistantGate", true);   // the user's to answer, never the agent's
                box.setInformativeText((working ? tr("It has work that is not committed: ending it rolls that back.") + " "
                                                : kind == Oracle ? QString() : tr("Whether it has work that is not committed is not always known: ending it rolls that back.") + " ")
                                       + (ours ? tr("It is a session of this TOra.") : tr("It is not known to be a session of this TOra: it may be another user's or another program's.")));
                QPushButton *yes = box.addButton(tr("End Session"), QMessageBox::ActionRole);
                QPushButton *no = box.addButton(tr("Don't End"), QMessageBox::RejectRole);
                box.setDefaultButton(no);
                box.setEscapeButton(no);
                emit self->activity(tr("Waiting for your answer about ending session %1 ...").arg(asked));
                if (!self->askUser(box))
                    return;
                if (box.clickedButton() != yes)
                {
                    emit self->activity(tr("You declined to end session %1.").arg(asked));
                    return done(QJsonObject { { "ended", false }, { "declined_by_user", true }, { "user_was_asked", true },
                                          { "user_answered", "no: the session was not ended" } });
                }
            }
            Job end;
            end.sql = kill;
            end.done = [self, done, asked, described, ask](const Rows &ended)
            {
                if (!ended.ok)
                    return done(QJsonObject { { "error", "the session was not ended: " + ended.error } });
                if (self)
                    emit self->activity(tr("Session %1 was ended.").arg(asked));
                done(QJsonObject { { "ended", true }, { "session", described }, { "asked_the_user", ask },
                                   { "note", "a tool of TOra that was using it says at its next read that the server closed its session; its Refresh then takes another session" } });
            };
            self->m_jobs << end;
            if (!self->m_running)
                self->next();
        });
    };
    m_jobs << look;
    if (!m_running)
        next();
}

QString toAssistantSession::openFile(const QString &path, QString &opened, int &lines)
{
    const QDir project(toAssistantPermissions::projectFolder());
    if (path.isEmpty() || QDir::isAbsolutePath(path) || path.startsWith('~'))
        return "give a path relative to the project folder " + project.absolutePath();
    const QString target = QDir::cleanPath(project.absoluteFilePath(path));
    if (!target.startsWith(project.absolutePath() + "/"))
        return "the file has to be inside the project folder " + project.absolutePath();
    const QFileInfo file(target);
    if (!file.isFile())
        return "there is no file " + QDir::toNativeSeparators(target);
    if (file.size() > 16 * 1024 * 1024)
        return "the file is larger than 16 MB: that is the user's to open";
    if (!openTab(QString()))
        return "a new tab could not be opened";
    toWorksheet *sheet = worksheet();
    if (!sheet || !sheet->editor()->editOpen(target))
        return "the file could not be read into the new tab";
    opened = target;
    lines = sheet->editor()->lines();
    emit activity(tr("%1 was opened in a new editor tab.").arg(QDir::toNativeSeparators(target)));
    return QString();
}

// Through the editor's own operations, so that Undo takes it back
toAssistantContext::Placed toAssistantSession::writeEditor(const QString &text, WriteMode mode)
{
    Placed placed;
    // the SQL Editor in front, or the sheet of the PL/SQL Editor that shows
    toWorksheet *sheet = worksheet();
    QsciScintilla *editor = sheet ? static_cast<QsciScintilla*>(sheet->editor()) : static_cast<QsciScintilla*>(plsqlEditor());
    if (!editor)
        return placed;
    // their text, their cursor and their selection are not changed under the
    // user who is in the editor (an empty one has nothing of theirs)
    if (toTyping::in(editor) && !editor->text().trimmed().isEmpty())
    {
        placed.note = "not written: the user is in this editor (they typed there last, and their cursor is there), and its text, cursor and "
                      "selection are theirs. Use mode append, which adds below their text or goes to a tab of its own, or open_tab; or call "
                      "again when they have gone on to something else.";
        return placed;
    }
    if (mode == ReplaceAll)
    {
        editor->selectAll(true);
        if (editor->hasSelectedText())
            editor->replaceSelectedText(text);
        else
            editor->insert(text);
        editor->setCursorPosition(0, 0);
    }
    else if (mode == ReplaceSelection && editor->hasSelectedText())
        editor->replaceSelectedText(text);
    else
    {
        // at the cursor, which goes behind it, as typing does; on a line of
        // its own where the cursor stands at the end of a line with code
        int line = 0, index = 0;
        editor->getCursorPosition(&line, &index);
        const QString before = editor->text(line).left(index);
        const bool atEnd = editor->text(line).mid(index).trimmed().isEmpty();
        QString placed = text;
        if (atEnd && !before.trimmed().isEmpty() && !placed.startsWith('\n'))
            placed.prepend('\n');
        const int position = editor->positionFromLineIndex(line, index);
        editor->insert(placed);
        int endLine = 0, endIndex = 0;
        editor->lineIndexFromPosition(position + placed.toUtf8().size(), &endLine, &endIndex);
        editor->setCursorPosition(endLine, endIndex);
    }
    emit activity(tr("Code was written into the editor; nothing was run."));
    placed.written = true;
    return placed;
}

// A file that is there already is the user's to replace: they are asked, on
// every type of connection. One this assistant wrote itself and nobody
// changed since holds nothing of the user's.
QString toAssistantSession::mayReplace(const QString &target)
{
    const QFileInfo there(target);
    if (!there.exists() && !there.isSymLink())
        return QString();
    if (const auto own = m_written.constFind(target); own != m_written.constEnd() && own->first == there.lastModified() && own->second == there.size())
        return QString();
    const QString name = QDir::toNativeSeparators(target);
    QMessageBox box(QMessageBox::Warning, tr("The assistant asks to use TOra"), tr("The assistant wants to write a file that already exists:"),
                    QMessageBox::NoButton, QApplication::activeWindow());
    box.setProperty("assistantGate", true);   // the user's to answer, never the agent's
    box.setInformativeText("<b>" + name.toHtmlEscaped() + "</b><p>" + tr("What the file holds now is replaced.") + "</p>");
    box.setTextFormat(Qt::RichText);
    QPushButton *yes = box.addButton(tr("Replace it"), QMessageBox::ActionRole);
    QPushButton *no = box.addButton(tr("Don't"), QMessageBox::RejectRole);
    box.setDefaultButton(no);
    box.setEscapeButton(no);
    emit activity(tr("Waiting for your answer about replacing %1 ...").arg(name));
    if (!askUser(box))
        return "not written: the assistant was closed";
    if (box.clickedButton() == yes)
        return QString();
    emit activity(tr("You declined to replace %1.").arg(name));
    return "not written: " + target + " exists already, and the user did not agree to replace it. Write under another name unless they ask for this one";
}

void toAssistantSession::wrote(const QString &target)
{
    const QFileInfo now(target);
    m_written.insert(target, { now.lastModified(), now.size() });
}

QString toAssistantSession::saveEditor(const QString &path, QString &saved)
{
    if (!worksheet() && !plsqlEditor())
        return "there is no SQL editor or PL/SQL Editor of this connection in front in TOra";
    QString target;
    if (const QString refused = toAssistantTools::writeTarget(toAssistantPermissions::projectFolder(), path, target); !refused.isEmpty())
        return refused;
    if (const QString kept = mayReplace(target); !kept.isEmpty())
        return kept;
    QDir().mkpath(QFileInfo(target).absolutePath());
    if (toPLSQLEditor *code = worksheet() ? nullptr : plsqlEditor())
    {
        // by the editor's own rule of Save As: a package saved as .pls goes
        // there with its other part
        QString why;
        if (!code->saveTo(target, true, why))
            return why.isEmpty() ? QString("the file could not be written") : why;
    }
    else
    {
        QFile file(target);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) || file.write(editorText().toUtf8()) < 0)
            return "the file could not be written: " + file.errorString();
    }
    saved = target;
    wrote(target);
    emit activity(tr("The editor's text was saved as %1.").arg(QDir::toNativeSeparators(target)));
    return QString();
}

// ---- compiling

namespace
{
    // the type of an object as DBMS_METADATA names it
    QString metadataType(const QString &type)
    {
        if (type == "PACKAGE")
            return "PACKAGE_SPEC";
        if (type == "TYPE")
            return "TYPE_SPEC";
        return QString(type).replace(' ', '_');
    }

}

// Keeps a copy of the source the object has now, for "Undo last compile".
// Empty, or why there is none.
static QString keepSource(const toAssistantContext::Unit &unit, const QString &source, QString &savedAs)
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/assistant-history";
    QDir().mkpath(folder);
    QString name = unit.owner + "." + unit.name + "." + unit.type + "." + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss-zzz") + ".sql";
    name.replace(QRegularExpression("[^A-Za-z0-9._$#-]"), "_");
    QFile file(QDir(folder).filePath(name));
    const QByteArray bytes = source.toUtf8();
    if (file.open(QIODevice::WriteOnly) && file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)
            && file.write(bytes) == bytes.size() && file.flush())
    {
        savedAs = file.fileName();
        return QString();
    }
    const QString why = file.errorString();
    if (file.isOpen())
        file.remove();
    return QCoreApplication::translate("toAssistantSession", "%1 could not be written: %2").arg(QDir::toNativeSeparators(folder), why);
}

void toAssistantSession::compile(const QString &sql, const Unit &unit, std::function<void(const Compiled &)> done)
{
    Unit target = unit;
    if (target.owner.isEmpty())
        target.owner = currentSchema();
    const QString what = target.type + " " + target.owner + "." + target.name;
    // agreed once on a test connection: for that connection, not another the user goes to
    const QString agreed = m_connection->description(true) + " " + what;

    QString statement = sql.trimmed();
    if (target.type == "VIEW")
        while (statement.endsWith(';'))
            statement.chop(1);
    auto result = std::make_shared<Compiled>();
    const QStringList ids { target.owner, target.name, target.type };

    // What is there now is read and kept first: the question says what can be
    // put back, and without a copy the compile does not go on by itself.
    struct Before
    {
        bool exists = true;     // until Oracle says that there is none
        bool disabled = false;  // a trigger that is switched off
        QString savedAs, noCopy;
        // a view's INSTEAD OF triggers: names, sources and the files those are kept in
        QStringList triggers, triggerSources, triggerFiles;
    };
    auto before = std::make_shared<Before>();
    auto skip = std::make_shared<bool>(false);
    auto after = std::make_shared<Held>();
    const auto said = [](const Rows &rows) { return rows.error.trimmed().section('\n', 0, 0); };

    Job listed, previous, state, triggers, decide, errors, status;
    // Oracle drops the INSTEAD OF triggers of a view it replaces. Their source
    // is kept like the view's, and they are created again behind the compile.
    triggers.sql = toAssistantTools::positionalBinds(ViewTriggersSql, { target.owner, target.name }, triggers.values);
    triggers.done = [this, before, said](const Rows &rows)
    {
        if (!rows.ok)
        {
            if (before->exists && before->noCopy.isEmpty())
                before->noCopy = tr("its triggers could not be listed: %1").arg(said(rows));
            return;
        }
        // (put before what waits, in their order)
        for (qsizetype i = rows.rows.size() - 1; i >= 0; --i)
        {
            const QString owner = rows.rows.at(i).value(0), name = rows.rows.at(i).value(1);
            Job source;
            source.sql = toAssistantTools::positionalBinds(PreviousSql, { "TRIGGER", name, owner }, source.values);
            source.done = [before, owner, name, said](const Rows &rows)
            {
                const QString text = rows.ok ? rows.rows.value(0).value(0) : QString();
                QString savedAs;
                QString why = text.trimmed().isEmpty() ? (rows.ok ? tr("Oracle gave no source") : tr("Oracle did not give it: %1").arg(said(rows)))
                              : text.size() >= MostCharacters ? tr("it is too long") : QString();
                if (why.isEmpty())
                {
                    Unit unit;
                    unit.type = "TRIGGER";
                    unit.owner = owner;
                    unit.name = name;
                    why = keepSource(unit, text, savedAs);
                }
                if (why.isEmpty())
                {
                    before->triggers << owner + "." + name;
                    before->triggerSources << text;
                    before->triggerFiles << savedAs;
                }
                else if (before->noCopy.isEmpty())
                    before->noCopy = tr("the source of its trigger %1.%2, which Oracle drops with the view: %3").arg(owner, name, why);
            };
            m_jobs.prepend(source);
        }
    };
    state.sql = toAssistantTools::positionalBinds(TriggerStateSql, { target.owner, target.name }, state.values);
    state.done = [before](const Rows &rows)
    {
        before->disabled = rows.ok && rows.rows.value(0).value(0) == "DISABLED";
    };
    listed.sql = toAssistantTools::positionalBinds(ListedSql, ids, listed.values);
    listed.done = [before](const Rows &rows)
    {
        before->exists = !rows.ok || rows.rows.value(0).value(0) != "0";
    };
    previous.sql = toAssistantTools::positionalBinds(PreviousSql, { metadataType(target.type), target.name, target.owner }, previous.values);
    previous.done = [before, target, said](const Rows &rows)
    {
        // Oracle gives the same error for an object that is not there and for
        // one whose source this login may not read
        const QString source = rows.ok ? rows.rows.value(0).value(0) : QString();
        if (!source.trimmed().isEmpty() && source.size() < MostCharacters)
        {
            before->exists = true;
            before->noCopy = keepSource(target, source, before->savedAs);
        }
        else if (before->exists)
            before->noCopy = !rows.ok ? tr("Oracle did not give it: %1").arg(said(rows))
                             : source.isEmpty() ? tr("Oracle gave no source") : tr("it is too long");
    };
    decide.done = [this, result, before, skip, target, statement, what, agreed](const Rows &)
    {
        // The ceiling of the connection's type: development is never asked
        // about, test once for each object, production every time.
        const toAssistantPermissions permissions = toAssistantPermissions::of(*m_connection);
        const bool noCopy = !before->noCopy.isEmpty();
        if (noCopy && permissions.production())
        {
            *skip = true;
            result->noCopy = before->noCopy;
            result->message = QString("not compiled: %1 exists, and TOra could not keep a copy of the source it has now (%2). %3 "
                                      "TOra does not compile without that copy.")
                              .arg(what, before->noCopy, permissions.known ? "On a Production connection"
                                                                           : "On a connection whose type is not set, treated as Production,");
            emit activity(tr("%1 was not compiled: no copy of the source it has now could be kept (%2).").arg(what, before->noCopy));
            return;
        }
        if (noCopy || (permissions.type != Development && !(permissions.type == Test && m_agreed.contains(agreed))))
        {
            const QString on = m_connection->description(false);
            QMessageBox box(permissions.production() ? QMessageBox::Critical : QMessageBox::Warning, tr("The assistant asks to compile"),
                            permissions.production() ? tr("The assistant wants to compile %1 on %2, %3.").arg(what, on, permissions.whyProduction())
                            : tr("The assistant wants to compile %1 on %2.").arg(what, on),
                            QMessageBox::NoButton, worksheet() ? worksheet()->window() : nullptr);
            box.setProperty("assistantGate", true);   // the user's to answer, never the agent's
            const QString alone = tr("Oracle commits the compile at once, in a session of the assistant's own, so what you have uncommitted is not touched.");
            QString text = noCopy ? tr("It replaces the source the object has now, and TOra could not keep a copy of that: %1.\n\n"
                                       "\"Undo last compile\" cannot put it back.").arg(before->noCopy) + " " + alone
                           : before->exists ? tr("It replaces the object.") + " " + alone + " "
                                              + tr("The source it has now is saved, and \"Undo last compile\" in the Assistant dock puts it back.")
                           : tr("There is no such object yet.") + " " + alone;
            if (!noCopy && !before->triggers.isEmpty())
                text += " " + tr("Oracle drops a view's INSTEAD OF triggers when it replaces the view: TOra saved %1 too and creates it again after the compile.")
                              .arg(before->triggers.join(", "));
            if (permissions.type == Test && !m_agreed.contains(agreed))
                text += " " + (noCopy ? tr("You are asked once for this object in this session, and each time no copy can be kept.")
                                      : tr("You are asked once for this object in this session."));
            box.setInformativeText(text);
            box.setDetailedText(statement);
            QPushButton *yes = box.addButton(noCopy ? tr("Compile anyway") : tr("Compile"), QMessageBox::ActionRole);
            QPushButton *no = box.addButton(tr("Don't compile"), QMessageBox::RejectRole);
            box.setDefaultButton(no);
            box.setEscapeButton(no);
            emit activity(tr("Waiting for your answer about compiling %1 ...").arg(what));
            const bool there = askUser(box);
            const bool agrees = box.clickedButton() == yes;
            if (!agrees && !before->savedAs.isEmpty())
                QFile::remove(before->savedAs);
            if (!agrees)
                for (const QString &file : std::as_const(before->triggerFiles))
                    QFile::remove(file);
            result->askedUser = true;
            result->declined = !agrees;
            *skip = !agrees;
            if (!there)
                return;
            if (!agrees)
            {
                emit activity(tr("You declined to compile %1.").arg(what));
                return;
            }
            if (permissions.type == Test && !m_agreed.contains(agreed))
                m_agreed << agreed;
        }
        result->noCopy = before->noCopy;
        result->previousSavedAs = before->savedAs;
        m_lastUnit = target;
        m_lastUnitConnection = m_connection;
        ++m_lastCompile;
        m_lastAfter.clear();
        m_lastAfterKnown = false;
        m_lastPrevious = before->savedAs;
        m_lastTriggers = before->triggerFiles;
        m_lastNoCopy = before->noCopy;
        // Taken for new: then nothing is to be replaced, and Oracle sees to it
        QString text = statement;
        if (!before->exists)
            text = toAssistantTools::withoutReplace(text);
        emit activity(tr("Compiling %1 ...").arg(what));
        Job create;
        create.sql = text;
        auto notRan = std::make_shared<bool>(false);
        create.done = [result, before, notRan](const Rows &rows)
        {
            // (a compile that left errors ran: Oracle says so in a notice, and
            // the errors are read from the dictionary)
            result->ran = rows.ok;
            *notRan = !result->ran;
            if (!rows.ok)
                result->message = rows.error;
            // ORA-00955 and ORA-04081: there is something of that name after all
            if (!before->exists && (rows.error.contains("ORA-00955") || rows.error.contains("ORA-04081")))
                result->message += "\nOracle lists no such object for this login, so TOra left out OR REPLACE: it would have replaced source "
                                   "that TOra has no copy of.";
        };
        // Oracle switches a trigger on when it replaces it. One that was
        // switched off stays off: whoever did that did not ask for it to fire again.
        if (target.type == "TRIGGER" && before->disabled)
        {
            Job off;
            off.sql = QString("alter trigger \"%1\".\"%2\" disable").arg(target.owner, target.name);
            off.unless = notRan;
            off.done = [result, notRan](const Rows &rows)
            {
                if (*notRan)
                    return;
                result->disabledAgain = rows.ok;
                if (!rows.ok)
                    result->message += (result->message.isEmpty() ? QString() : QString("\n"))
                                       + "The trigger was disabled before the compile and is enabled now: disabling it again failed: " + rows.error;
            };
            m_jobs.prepend(off);
        }
        // the view's triggers again, each with the statement that enables or disables it
        for (qsizetype i = before->triggers.size() - 1; i >= 0; --i)
        {
            const QString name = before->triggers.at(i);
            const QStringList parts = toAssistantTools::triggerStatements(before->triggerSources.at(i));
            auto gone = std::make_shared<bool>(false);
            if (parts.size() > 1)
            {
                Job state;
                state.sql = parts.at(1);
                state.unless = notRan;
                state.done = [result, notRan, gone, name](const Rows &rows)
                {
                    if (!*notRan && !*gone && !rows.ok)
                        result->triggerProblems << tr("%1 could not be enabled or disabled as it was: %2").arg(name, rows.error.trimmed().section('\n', 0, 0));
                };
                m_jobs.prepend(state);
            }
            Job again;
            again.sql = parts.value(0);
            again.unless = notRan;
            again.done = [result, notRan, gone, name](const Rows &rows)
            {
                if (*notRan)
                    return;     // the view was not replaced, and has its triggers
                if (rows.ok)
                {
                    result->triggersKept << name;
                    // Oracle's notice: created, with compilation errors
                    if (!rows.remarks.isEmpty())
                        result->triggerProblems << tr("%1 was created again, but does not compile on the view as it is now").arg(name);
                }
                else
                {
                    *gone = true;
                    result->triggerProblems << tr("%1 could not be created again: %2").arg(name, rows.error.trimmed().section('\n', 0, 0));
                }
            };
            m_jobs.prepend(again);
        }
        m_jobs.prepend(create);
    };
    errors.sql = toAssistantTools::positionalBinds(ErrorsSql, ids, errors.values);
    errors.maxRows = 200;
    errors.unless = skip;
    errors.done = [result](const Rows &rows)
    {
        for (const QStringList &row : rows.rows)
        {
            CompileError problem;
            problem.line = row.value(0).toInt();
            problem.position = row.value(1).toInt();
            problem.text = row.value(2);
            problem.warning = row.value(3) == "WARNING";
            result->errors << problem;
        }
    };
    status.sql = toAssistantTools::positionalBinds(StatusSql, ids, status.values);
    status.unless = skip;
    status.done = [this, result, what, skip, done, after](const Rows &rows)
    {
        if (*skip)
        {
            done(*result);
            return;
        }
        m_lastAfter = after->text;
        m_lastAfterKnown = after->known;
        result->status = rows.rows.value(0).value(0);
        if (!result->ran)
        {
            result->errors.clear(); // those of an earlier compile, not of this text
            if (result->message.isEmpty())
                result->message = rows.error; // the connection was closed before it came to run
        }
        if (result->ran)
        {
            // what was compiled is in the database now: the index is to know, so that the next lookup finds it there
            toMetadataIndexer &indexer = toMetadataIndexer::of(*m_connection);
            // (while a refresh runs this asks for one more behind it: what the
            // running one read may be older than this statement)
            if (indexer.index())
                indexer.refresh();
        }
        emit activity(!result->ran ? tr("Compiling %1 failed.").arg(what)
                      : result->errors.isEmpty() ? tr("Compiled %1: %2.").arg(what, result->status)
                      : tr("Compiled %1: %2, %3 error(s).").arg(what, result->status).arg(result->errors.size()));
        if (result->disabledAgain)
            emit activity(tr("%1 was disabled before the compile, and is disabled again.").arg(what));
        if (!result->triggersKept.isEmpty() || !result->triggerProblems.isEmpty())
            emit activity(result->triggerProblems.isEmpty()
                          ? tr("Oracle dropped the view's INSTEAD OF trigger(s) with it; TOra created again: %1.").arg(result->triggersKept.join(", "))
                          : tr("Oracle dropped the view's INSTEAD OF trigger(s) with it: %1").arg(result->triggerProblems.join("; ")));
        done(*result);
    };
    m_jobs << listed << previous;
    if (target.type == "TRIGGER")
        m_jobs << state;
    if (target.type == "VIEW")
        m_jobs << triggers;
    // what the compile left is read back and kept: "Undo last compile" asks
    // again before it replaces something that is no longer this
    m_jobs << decide << errors << heldNow(target, after, skip) << status;
    emit activity(tr("Reading the source %1 has now ...").arg(what));
    if (!m_running)
        next();
}

// The source the database holds for a unit now, as one text to compare: its
// own, and for a view that of its INSTEAD OF triggers, which go with a view
// that is replaced.
QList<toAssistantSession::Job> toAssistantSession::heldNow(const Unit &unit, const std::shared_ptr<Held> &into, const std::shared_ptr<bool> &unless)
{
    QList<Job> jobs;
    Job own;
    own.sql = toAssistantTools::positionalBinds(PreviousSql, { metadataType(unit.type), unit.name, unit.owner }, own.values);
    own.unless = unless;
    own.done = [into](const Rows &rows)
    {
        const QString text = rows.ok ? rows.rows.value(0).value(0) : QString();
        if (text.trimmed().isEmpty() || text.size() >= MostCharacters)
            into->known = false;
        into->text += text;
    };
    jobs << own;
    if (unit.type != "VIEW")
        return jobs;
    Job list;
    list.sql = toAssistantTools::positionalBinds(ViewTriggersSql, { unit.owner, unit.name }, list.values);
    list.unless = unless;
    list.done = [this, into](const Rows &rows)
    {
        if (!rows.ok)
        {
            into->known = false;
            return;
        }
        // (put before what waits, in their order)
        for (qsizetype i = rows.rows.size() - 1; i >= 0; --i)
        {
            const QString owner = rows.rows.at(i).value(0), name = rows.rows.at(i).value(1);
            Job source;
            source.sql = toAssistantTools::positionalBinds(PreviousSql, { "TRIGGER", name, owner }, source.values);
            source.done = [into, owner, name](const Rows &rows)
            {
                if (!rows.ok)
                    into->known = false;
                into->text += QStringLiteral("\n-- ") + owner + QLatin1Char('.') + name + QLatin1Char('\n')
                              + (rows.ok ? rows.rows.value(0).value(0) : QString());
            };
            m_jobs.prepend(source);
        }
    };
    jobs << list;
    return jobs;
}

bool toAssistantSession::canUndoCompile() const
{
    // undone where it was compiled: not on another database the user went to since
    return !m_lastPrevious.isEmpty() && m_lastUnitConnection.data() == m_connection;
}

void toAssistantSession::undoLastCompile(std::function<void(const QString &)> done)
{
    const QString what = m_lastUnit.type + " " + m_lastUnit.owner + "." + m_lastUnit.name;
    if (m_lastUnit.name.isEmpty())
    {
        done(tr("The assistant has compiled nothing in this session."));
        return;
    }
    if (m_lastUnitConnection.data() != m_connection)
    {
        done(m_lastUnitConnection
             ? tr("%1 was compiled on %2. Bring a tab of that connection to the front to undo it.").arg(what, m_lastUnitConnection->description(false))
             : tr("%1 was compiled on a connection that is closed now.").arg(what));
        return;
    }
    if (!m_lastNoCopy.isEmpty())
    {
        done(tr("The source %1 had before cannot be put back: no copy of it could be kept (%2).").arg(what, m_lastNoCopy));
        return;
    }
    QFile file(m_lastPrevious);
    if (!m_lastPrevious.isEmpty() && !file.open(QIODevice::ReadOnly))
    {
        done(tr("The source %1 had before cannot be put back: %2 could not be read: %3").arg(what, QDir::toNativeSeparators(m_lastPrevious), file.errorString()));
        return;
    }
    if (m_lastPrevious.isEmpty())
    {
        done(tr("%1 did not exist before the assistant compiled it; there is no earlier source to put back.").arg(what));
        return;
    }
    const QString saved = QString::fromUtf8(file.readAll()).trimmed();
    // What the database holds now is read first: the question says when it
    // is not what the assistant's compile left.
    auto now = std::make_shared<Held>();
    m_jobs << heldNow(m_lastUnit, now);
    Job ask;
    ask.done = [this, what, done, saved, now, compiled = m_lastCompile](const Rows &)
    {
        // A compile that was at work when Undo was asked for is the last one
        // now: the record is that unit's, and the source read here is not
        if (compiled != m_lastCompile)
        {
            done(tr("Nothing was put back: the assistant compiled %1 while Undo waited for it, and %2 is no longer its last compile. "
                    "Undo last compile now puts %1 back.").arg(m_lastUnit.type + " " + m_lastUnit.owner + "." + m_lastUnit.name, what));
            return;
        }
        // (an Undo asked for twice: the first one has used the record)
        if (m_lastPrevious.isEmpty())
        {
            done(tr("%1 was put back already; there is nothing more to undo.").arg(what));
            return;
        }
        QString source = saved;
        const bool told = m_lastAfterKnown && now->known;
        const bool same = told && now->text == m_lastAfter;
        QMessageBox box(same ? QMessageBox::Question : QMessageBox::Warning, tr("Undo last compile"),
                        same ? tr("Put back the source %1 had before the assistant's last compile?").arg(what)
                        : told ? tr("%1 was changed in the database after the assistant compiled it. Putting back the source from before "
                                    "replaces that newer version too.\n\nPut back the source from before the assistant's compile?").arg(what)
                        : tr("TOra could not read whether %1 is still as the assistant's compile left it. Putting back the source from "
                             "before replaces whatever the database holds now.\n\nPut back the source from before the assistant's compile?").arg(what),
                        QMessageBox::Yes | QMessageBox::No);
        if (!same)
            box.setDefaultButton(QMessageBox::No);
        box.setProperty("assistantGate", true);   // the user's to answer, never the agent's
        box.setDetailedText(source);
        if (!askUser(box, false))
            return;
        if (box.standardButton(box.clickedButton()) != QMessageBox::Yes)
        {
            done(QString());
            return;
        }
        // (next in the queue, before anything that came to wait meanwhile)
        QList<Job> then;
        source = toAssistantTools::withoutEnd(source, dialect(), textModes(), m_lastUnit.type == "VIEW");
        // The saved source of a trigger ends with the statement that enables or
        // disables it: a statement of its own, or Oracle reads it into the body
        const QStringList parts = m_lastUnit.type == "TRIGGER" ? toAssistantTools::triggerStatements(source) : QStringList(source);
        struct Outcome
        {
            QString refused, state;
            QStringList triggers, triggerProblems;
        };
        auto outcome = std::make_shared<Outcome>();
        auto skip = std::make_shared<bool>(false);
        Job restore, status;
        restore.sql = parts.value(0);
        restore.done = [outcome, skip](const Rows &rows)
        {
            // (a source that is in again with compilation errors is in again)
            if (!rows.ok)
            {
                outcome->refused = rows.error;
                *skip = true;
            }
        };
        then << restore;
        if (parts.size() > 1)
        {
            Job state;
            state.sql = parts.at(1);
            state.unless = skip;
            state.done = [outcome, skip](const Rows &rows)
            {
                if (!*skip && !rows.ok)
                    outcome->state = rows.error;
            };
            then << state;
        }
        // Putting a view back replaces it once more, and Oracle drops its INSTEAD
        // OF triggers once more: they are created again from the saved source
        if (m_lastUnit.type == "VIEW")
            for (const QString &kept : std::as_const(m_lastTriggers))
            {
                QFile saved(kept);
                const QString name = QFileInfo(kept).fileName().section(".TRIGGER.", 0, 0);
                if (!saved.open(QIODevice::ReadOnly))
                {
                    outcome->triggerProblems << tr("%1: %2 could not be read: %3").arg(name, QDir::toNativeSeparators(kept), saved.errorString());
                    continue;
                }
                const QStringList two = toAssistantTools::triggerStatements(QString::fromUtf8(saved.readAll()));
                auto gone = std::make_shared<bool>(false);
                Job again;
                again.sql = two.value(0);
                again.unless = skip;
                again.done = [outcome, skip, gone, name](const Rows &rows)
                {
                    if (*skip)
                        return;
                    if (rows.ok)
                    {
                        outcome->triggers << name;
                        if (!rows.remarks.isEmpty())
                            outcome->triggerProblems << tr("%1 was created again, but does not compile on the view as it is now").arg(name);
                    }
                    else
                    {
                        *gone = true;
                        outcome->triggerProblems << tr("%1 could not be created again: %2").arg(name, rows.error.trimmed().section('\n', 0, 0));
                    }
                };
                then << again;
                if (two.size() > 1)
                {
                    Job state;
                    state.sql = two.at(1);
                    state.unless = skip;
                    state.done = [outcome, skip, gone, name](const Rows &rows)
                    {
                        if (!*skip && !*gone && !rows.ok)
                            outcome->triggerProblems << tr("%1 could not be enabled or disabled as it was: %2").arg(name, rows.error.trimmed().section('\n', 0, 0));
                    };
                    then << state;
                }
            }
        // "back as it was" is said of what Oracle then lists, not of a statement that ran
        status.sql = toAssistantTools::positionalBinds(StatusSql, { m_lastUnit.owner, m_lastUnit.name, m_lastUnit.type }, status.values);
        status.unless = skip;
        status.done = [this, what, done, outcome, skip](const Rows &rows)
        {
            if (*skip)
            {
                done(tr("%1 could not be put back: %2").arg(what, outcome->refused));
                return;
            }
            m_lastPrevious.clear();
            // ("back as it was" is said of an object Oracle lists as valid, not of one whose state nobody read)
            QString said = toAssistantTools::undoSaid(what, rows.ok ? rows.rows.value(0).value(0) : QString(),
                                                      rows.ok ? QString() : rows.error.trimmed().section('\n', 0, 0));
            if (!outcome->state.isEmpty())
                said += " " + tr("It could not be enabled or disabled as it was: %1").arg(outcome->state);
            if (!outcome->triggers.isEmpty())
                said += " " + tr("Its INSTEAD OF trigger(s), which Oracle drops with a view it replaces, were created again: %1.").arg(outcome->triggers.join(", "));
            if (!outcome->triggerProblems.isEmpty())
                said += " " + tr("Not all of its INSTEAD OF triggers are back: %1").arg(outcome->triggerProblems.join("; "));
            m_lastTriggers.clear();
            done(said);
        };
        then << status;
        for (qsizetype i = then.size() - 1; i >= 0; --i)
            m_jobs.prepend(then.at(i));
    };
    m_jobs << ask;
    if (!m_running)
        next();
}

// ---- scripts

// the rows of a query in a script that are given back: enough to see the
// outcome of a test, not a way around run_query's limits
static const int ScriptRows = 50;

void toAssistantSession::runScript(const QStringList &statements, const QString &reason, std::function<void(const Script &)> done)
{
    const int modes = toAssistantTools::TextModes::active();
    // ("auto commit" is for the statements of the worksheet, not for these)
    findLosses(statements, false, [this, statements, reason, done, modes](const QList<toAssistantLoss::Loss> &losses)
    {
        const toAssistantTools::TextModes reading(modes);
        runScriptJudged(statements, reason, losses, done);
    });
}

void toAssistantSession::runScriptJudged(const QStringList &statements, const QString &reason, const QList<toAssistantLoss::Loss> &losses,
                                         std::function<void(const Script &)> done)
{
    Script outcome;
    if (m_connection)
        outcome.connectionType = toAssistantPermissions::of(*m_connection).type;
    toWorksheet *sheet = worksheet();
    if (!sheet)
    {
        outcome.refused = "there is no worksheet of this connection in front in TOra to run it in; open one with open_tab";
        done(outcome);
        return;
    }
    if (sheet->working())
    {
        outcome.refused = sessionTaken();
        done(outcome);
        return;
    }
    if (statements.isEmpty())
    {
        outcome.refused = "there is no statement to run";
        done(outcome);
        return;
    }
    bool ddl = false;
    QStringList risks;
    // each statement as the session reads it when its turn comes
    int modes = toAssistantTools::TextModes::active();
    for (const QString &statement : statements)
    {
        const toAssistantTools::TextModes reading(modes);
        if (dialect() == MySql)
            modes = toScriptSplit::textModesAfter(statement, modes);
        const toAssistantTools::Kind kind = toAssistantTools::classify(statement, dialect());
        if (kind == toAssistantTools::Transaction)
        {
            outcome.refused = "not run: the script has a COMMIT, ROLLBACK or SAVEPOINT as a statement of its own. "
                              "Committing and rolling back are the user's to do; take it out.";
            done(outcome);
            return;
        }
        if (!toAssistantTools::transactionInBlock(statement, dialect()).isEmpty())
        {
            outcome.refused = QString("not run: a block of the script has %1 in it. Committing and rolling back are the user's to do; "
                                      "take it out.").arg(toAssistantTools::transactionInBlock(statement, dialect()));
            done(outcome);
            return;
        }
        ddl = ddl || toAssistantTools::commitsAtOnce(statement, dialect()) || !commitsInside(statement).isEmpty();
        for (const QString &risk : toAssistantTools::mayCommit(statement, dialect()))
            if (!risks.contains(risk))
                risks << risk;
    }

    if (const toAssistantPermissions permissions = toAssistantPermissions::of(*m_connection); permissions.production())
    {
        const bool production = true;
        QMessageBox box(production ? QMessageBox::Critical : QMessageBox::Warning, tr("The assistant asks to run a script"),
                        production ? tr("The assistant wants to run a script of %n statement(s) on %1, %2.", nullptr, int(statements.size())).arg(m_connection->description(false), permissions.whyProduction())
                        : tr("The assistant wants to run a script of %n statement(s) on %1.", nullptr, int(statements.size())).arg(m_connection->description(false)),
                        QMessageBox::NoButton, sheet->window());
        box.setProperty("assistantGate", true);   // the user's to answer, never the agent's
        QString what = tr("It runs in the session of your worksheet, one statement after the other, and stops at the first that fails. "
                          "Nothing is committed for you: afterwards it is yours to Commit or Roll back.");
        if (ddl)
            what += " " + tr("It has DDL, which %1 commits at once, together with anything uncommitted in that session.")
                    .arg(databaseKind());
        if (!risks.isEmpty())
            what += " " + tr("It may commit on its own: it has %1.").arg(risks.join(", "));
        box.setInformativeText(QString("<p><b>%1</b></p>%2<p>%3</p>")
                               .arg(what.toHtmlEscaped(), reason.isEmpty() ? QString() : tr("<p>Its reason: %1</p>").arg(reason.toHtmlEscaped()),
                                    tr("The whole script is below. It runs exactly as shown; there are no bind values.")));
        box.setTextFormat(Qt::RichText);
        box.setDetailedText(statements.join("\n\n-- next statement\n"));
        QPushButton *run = box.addButton(tr("Run it"), QMessageBox::ActionRole);
        QPushButton *no = box.addButton(tr("Don't run"), QMessageBox::RejectRole);
        box.setDefaultButton(no);
        box.setEscapeButton(no);
        emit activity(tr("Waiting for your answer about a script ..."));
        if (!askUser(box))
            return;
        if (box.clickedButton() != run)
        {
            outcome.declined = true;
            emit activity(tr("You declined a script; it was not run."));
            done(outcome);
            return;
        }
    }
    else if (!losses.isEmpty())
    {
        LossQuestion question;
        question.title = statements.size() > 1 ? tr("The assistant asks to run a script") : tr("The assistant asks to run a statement");
        question.text = statements.size() > 1 ? tr("The assistant wants to run a script of %1 statements on %2.").arg(statements.size()).arg(m_connection->description(false))
                        : tr("The assistant wants to run this on %1:").arg(m_connection->description(false));
        question.statements = statements;
        question.losses = losses;
        question.reason = reason;
        if (statements.size() > 1)
            question.after = tr("It runs one statement after the other and stops at the first that fails. What was committed by then stays.");
        question.yes = tr("Run it");
        question.no = tr("Don't run");
        question.waiting = tr("Waiting for your answer about a script ...");
        const QPointer<toWorksheet> asked(sheet);
        const Answered answer = askLosses(question, sheet->window());
        if (answer == NobodyThere)
            return;
        outcome.askedUser = true;
        if (answer == Declined)
        {
            outcome.declined = true;
            emit activity(tr("You declined a script; it was not run."));
            done(outcome);
            return;
        }
        if (!asked)
        {
            outcome.refused = "the worksheet it was for was closed while the user was asked";
            done(outcome);
            return;
        }
    }

    // asked again: the user may have started something while the question was open
    if (sheet->working())
    {
        outcome.refused = sessionTaken();
        done(outcome);
        return;
    }
    QSharedPointer<toConnectionSubLoan> loan;
    try
    {
        loan = sheet->assistantLoan();
    }
    catch (...)
    {
    }
    if (!loan)
    {
        outcome.refused = "the session of the worksheet could not be taken";
        done(outcome);
        return;
    }
    auto result = std::make_shared<Script>();
    result->connectionType = outcome.connectionType;
    result->askedUser = outcome.askedUser;
    auto failed = std::make_shared<bool>(false);
    const QPointer<toWorksheet> shown(sheet);
    bool before = false;
    try
    {
        before = sheet->hasTransaction();
    }
    catch (...)
    {
    }

    // Drain unlimited Oracle DBMS_OUTPUT or PostgreSQL notices after each
    // statement on the same session. MySQL output jobs report status only.
    const bool dbmsOutput = dialect() == Oracle;
    const bool notices = dialect() == Postgres;
    if (notices)
        (*loan)->takeNotices();   // what came before is not this script's
    if (dbmsOutput)
    {
        Job enable;
        enable.loan = loan;
        enable.sql = "begin dbms_output.enable(null); end;";
        enable.done = [](const Rows &) {};
        m_jobs << enable;
    }
    for (qsizetype i = 0; i < statements.size(); ++i)
    {
        const QString statement = statements[i];
        const bool last = i + 1 == statements.size();
        Job each;
        each.loan = loan;
        each.sql = statement;
        each.one = true;
        each.maxRows = ScriptRows;
        each.done = [this, result, failed, statement, shown](const Rows &rows)
        {
            m_lastScriptStatement = statement;
            m_lastScriptAt = QDateTime::currentDateTime();
            ScriptStatement ran;
            ran.sql = statement;
            ran.ok = rows.ok;
            ran.columns = rows.columns;
            ran.rows = rows.rows;
            ran.rowsCut = rows.truncated;
            ran.processed = rows.columns.isEmpty() ? rows.processed : -1;
            ran.message = !rows.ok ? rows.error
                          : !rows.columns.isEmpty() ? QString("%1 row(s)%2").arg(rows.rows.size()).arg(rows.truncated ? " shown, more not" : "")
                          // as the worksheet says it: "3 rows deleted.", "PL/SQL procedure
                          // successfully completed."; the rest is "done"
                          : [&] {
                                const QString said = toRowsMessage(statement, static_cast<unsigned long>(qMax<qint64>(0, rows.processed)));
                                return said.isEmpty() ? QString("done") : said;
                            }();
            // what the server remarked on a statement that worked, as the worksheet says it
            if (rows.ok)
                ran.message = toWithRemarks(ran.message, rows.remarks);
            result->statements << ran;
            if (shown)
                shown->assistantRan(statement, ran.message);
            if (!rows.ok)
                *failed = true;
        };
        Job output;
        output.loan = loan;
        output.sql = dbmsOutput ? QString::fromLatin1(OutputSql) : QString();
        output.output = true;
        output.scriptEnd = last;
        output.done = [this, result, shown, done, last, failed, before, notices, loan](const Rows &rows)
        {
            // of the statement that has just run; none if it was passed over after a failure
            if (notices && !result->statements.isEmpty())
            {
                const QStringList said = (*loan)->takeNotices();
                if (!said.isEmpty() && result->statements.last().output.isEmpty())
                    result->statements.last().output = said.join('\n');
            }
            else if (!result->statements.isEmpty() && result->statements.last().output.isEmpty() && result->statements.last().outputError.isEmpty())
            {
                if (rows.ok)
                    result->statements.last().output = rows.rows.value(0).value(0);
                else
                    result->statements.last().outputError = rows.error;
            }
            if (!last)
                return;
            try
            {
                result->transactionEnded = before && shown && !shown->hasTransaction();
            }
            catch (...)
            {
            }
            if (shown)
                shown->assistantRan();
            emit activity(*failed ? tr("The script stopped at a statement that failed; nothing was committed for you.")
                          : tr("The script ran; nothing was committed for you."));
            done(*result);
        };
        m_jobs << each << output;
    }
    // the first failure empties the queue of the statements that follow it
    m_stopScriptAt = failed;
    emit activity(tr("Script running in your worksheet's session ..."));
    if (!m_running)
        next();
}

// ---- TOra itself: its actions, and the grid of results that shows

namespace
{
    QMainWindow *mainWindow()
    {
        for (QWidget *widget : QApplication::topLevelWidgets())
            if (QMainWindow *window = qobject_cast<QMainWindow*>(widget))
                if (window->menuBar() && !window->menuBar()->actions().isEmpty())
                    return window;
        return nullptr;
    }
}

QList<toAssistantContext::GuiAction> toAssistantSession::guiActions()
{
    QList<GuiAction> actions;
    for (const toAssistantGui::Found &found : toAssistantGui::actions(mainWindow(), toWorkSpaceSingle::Instance().currentTool()))
        actions << found.described;
    return actions;
}

void toAssistantSession::triggerAction(const QString &id, const QStringList &runs, bool ask, std::function<void(const Triggered &)> done)
{
    // Whether an action applies follows the text and the cursor a moment
    // behind them: asked right after the text was written, the answer would
    // be the one for the text before.
    const QPointer<toAssistantSession> self(this);
    auto left = std::make_shared<int>(40);
    auto look = std::make_shared<std::function<void()>>();
    *look = [self, id, runs, ask, done, left, look]()
    {
        if (!self || self->m_closing)
            return;
        bool settled = true;
        if (QObject *tool = toWorkSpaceSingle::Instance().currentTool();
                tool && tool->metaObject()->indexOfMethod("actionsSettled()") >= 0)
            QMetaObject::invokeMethod(tool, "actionsSettled", Qt::DirectConnection, Q_RETURN_ARG(bool, settled));
        if (settled || --*left <= 0)
        {
            // what is in the editor, with the values its substitution variables have now
            QStringList now;
            toSubstitution::State state = self->editorSubstitution();
            for (const QString &one : runs)
                now << toSubstitution::apply(one, QMap<QString, QString>(), state);
            self->findLosses(now, true, [self, id, runs, ask, done](const QList<toAssistantLoss::Loss> &losses)
            {
                if (self)
                    self->triggerSettled(id, runs, ask, losses, done);
            });
            *look = nullptr;
            return;
        }
        const auto again = *look;
        QTimer::singleShot(50, self.data(), [again]() { if (again) again(); });
    };
    (*look)();
}

QString toAssistantSession::programVersion() const
{
    return QString::fromLatin1(TORAVERSION);
}

void toAssistantSession::triggerSettled(const QString &id, const QStringList &runs, bool ask, const QList<toAssistantLoss::Loss> &losses,
                                        std::function<void(const Triggered &)> done)
{
    Triggered result;
    QAction *action = nullptr;
    QString what;
    bool executes = false;
    for (const toAssistantGui::Found &found : toAssistantGui::actions(mainWindow(), toWorkSpaceSingle::Instance().currentTool()))
        if (found.described.id == id)
        {
            action = found.action;
            what = found.described.path + " > " + found.described.text;
            executes = toAssistantTools::actionExecutes(found.described);
        }
    if (!action)
    {
        result.message = "there is no such action now";
        done(result);
        return;
    }
    if (!action->isEnabled())
    {
        // what the action says of itself, where it says more than its name
        QString why = action->toolTip().simplified();
        // a tool of another kind of database
        if (m_connection)
            for (toTool *tool : ToolsRegistrySing::Instance())
                if (tool && tool->getAction() == action && !tool->canHandle(*m_connection))
                    why = QString("this tool is not for %1").arg(databaseKind());
        if (why.isEmpty() || why == action->text().remove('&').simplified())
            why = "it does not apply to what is in front, or needs a connection or a selection";
        result.message = QString("\"%1\" is disabled just now: %2").arg(what, why);
        done(result);
        return;
    }
    // an action that executes what is in the editor would stop the statement
    // that runs there and take its session
    if (executes)
        if (const toWorksheet *sheet = worksheet(); sheet && sheet->working())
        {
            result.message = sessionTaken();
            done(result);
            return;
        }
    // A dialog that waits for the user stands before everything else in
    // TOra: an action triggered now would not be carried out, or not where
    // it is meant. Say so instead of "done".
    if (QWidget *dialog = toQuestion::open())
    {
        QString says = dialog->windowTitle();
        if (const QMessageBox *box = qobject_cast<QMessageBox*>(dialog))
            says = (says.isEmpty() ? QString() : says + ": ") + box->text().simplified();
        result.message = QString("not done: a dialog of TOra is open and waits for the user (\"%1\"). Nothing can be done in TOra until "
                                 "it is answered. read_dialog shows what it asks and whether answer_dialog may back out of it; else tell the user.").arg(says.left(300));
        done(result);
        return;
    }
    // The ceiling of the connection's type: an action can change the database -
    // executing what is in the editor is one - so on production the user is asked.
    // Looking around changes nothing: another window in front, a panel shown or hidden
    static const QRegularExpression onlyLooks("^(window|view|help)\\.");
    const toAssistantPermissions permissions = toAssistantPermissions::of(*m_connection);
    const bool production = permissions.production() && !(onlyLooks.match(id).hasMatch() && !executes);
    QString asked;
    if (!permissions.production() && !losses.isEmpty())
    {
        LossQuestion question;
        question.title = tr("The assistant asks to use TOra");
        question.text = tr("The assistant wants to choose this for you, on %1:").arg(m_connection->description(false));
        question.before = "<p><b>" + what.toHtmlEscaped() + "</b></p><p>"
                          + tr("It executes what is in the editor: %n statement(s).", nullptr, int(runs.size())).toHtmlEscaped() + "</p>";
        question.statements = runs;
        question.losses = losses;
        question.yes = tr("Do it");
        question.no = tr("Don't");
        question.waiting = tr("Waiting for your answer about \"%1\" ...").arg(what);
        const QPointer<QAction> still(action);
        const Answered answer = askLosses(question, mainWindow());
        if (answer == NobodyThere)
            return;
        asked = question.text + " " + what;
        if (answer == Declined || !still)
        {
            if (answer == Declined)
                emit activity(tr("You declined \"%1\".").arg(what));
            else
                result.message = "there is no such action any more";
            result.declined = answer == Declined;
            result.asked = asked;
            done(result);
            return;
        }
    }
    else if (production || ask)
    {
        QMessageBox box(production ? QMessageBox::Critical : QMessageBox::Warning, tr("The assistant asks to use TOra"),
                        production ? tr("The assistant wants to choose this for you, on %1, %2:").arg(m_connection->description(false), permissions.whyProduction())
                        : tr("The assistant wants to choose this for you, on %1:").arg(m_connection->description(false)),
                        QMessageBox::NoButton, mainWindow());
        box.setProperty("assistantGate", true);   // the user's to answer, never the agent's
        box.setInformativeText("<b>" + what.toHtmlEscaped() + "</b>"
                               + (runs.isEmpty() ? QString() : "<p>" + tr("It executes what is in the editor: %n statement(s), shown below. "
                                                                      "Nothing is committed for you.", nullptr, int(runs.size())) + "</p>"));
        box.setTextFormat(Qt::RichText);
        if (!runs.isEmpty())
            box.setDetailedText(runs.join("\n\n-- next statement\n"));
        QPushButton *yes = box.addButton(tr("Do it"), QMessageBox::ActionRole);
        QPushButton *no = box.addButton(tr("Don't"), QMessageBox::RejectRole);
        box.setDefaultButton(no);
        box.setEscapeButton(no);
        emit activity(tr("Waiting for your answer about \"%1\" ...").arg(what));
        if (!askUser(box))
            return;
        asked = box.text() + " " + what;
        if (box.clickedButton() != yes)
        {
            emit activity(tr("You declined \"%1\".").arg(what));
            result.declined = true;
            result.asked = asked;
            done(result);
            return;
        }
    }
    emit activity(tr("Action: %1").arg(what));
    const QString wasAsked = asked;
    // Queue actions because modal dialogs block their callers. Check for an open
    // dialog once the event loop processes the action.
    const QPointer<QAction> guarded(action);
    const QPointer<toConnection> on(m_connection);
    // An editor the action opens (Connect, SQL Editor) is the assistant's own
    // as one of open_tab is. A login takes its time: watched for a while.
    {
        QList<QPointer<QWidget>> before;
        for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
            before << QPointer<QWidget>(tool);
        QTimer *watch = new QTimer(this);
        watch->setInterval(300);
        auto left = std::make_shared<int>(60);
        connect(watch, &QTimer::timeout, this, [this, watch, before, left]()
        {
            for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
                if (toWorksheet *sheet = qobject_cast<toWorksheet*>(tool); sheet && !before.contains(QPointer<QWidget>(tool)))
                    ownTab(sheet);
            if (--*left <= 0)
                watch->deleteLater();
        });
        watch->start();
    }
    // what TOra says in its status line while the action is carried out: an
    // action that finds nothing to do says so there
    auto said = std::make_shared<QStringList>();
    const QMetaObject::Connection hears = connect(&toGlobalEventSingle::Instance(), &toGlobalEvent::s_showMessage, this,
                                                  [said](const QString &text, bool, bool)
    {
        if (!text.trimmed().isEmpty() && !said->contains(text.simplified()))
            *said << text.simplified();
    });
    auto ran = std::make_shared<bool>(false);
    QTimer::singleShot(0, this, [this, guarded, on, ran]()
    {
        // a tool it opens is made for the main window's connection: the
        // assistant's, not one the user picked there for something else
        if (on && !toConnectionRegistrySing::Instance().isEmpty() && &toConnectionRegistrySing::Instance().currentConnection() != on.data())
            toConnectionRegistrySing::Instance().changeConnection(*on);
        if (guarded && guarded->isEnabled())
        {
            // (first: an action that opens a dialog returns only when the
            // dialog closes, long after the answer below is given)
            *ran = true;
            const toWorksheet::OfAssistant whose(qobject_cast<toWorksheet*>(toWorkSpaceSingle::Instance().currentTool()));
            guarded->trigger();
        }
    });
    QTimer::singleShot(500, this, [done, wasAsked, ran, said, hears, what]()
    {
        disconnect(hears);
        Triggered triggered;
        triggered.asked = wasAsked;
        if (!*ran)
        {
            triggered.message = QString("\"%1\" was not carried out: it no longer applied when its turn came").arg(what);
            done(triggered);
            return;
        }
        triggered.done = true;
        triggered.said = said->join("; ").left(600);
        if (QWidget *dialog = toQuestion::open())
        {
            triggered.dialog = dialog->windowTitle().isEmpty() ? QString("a dialog") : dialog->windowTitle();
            // what a message says is what went wrong, as a rule
            if (const QMessageBox *box = qobject_cast<QMessageBox*>(dialog))
                triggered.dialog += ": " + box->text().simplified().left(300);
        }
        done(triggered);
    });
}

namespace
{
    QString buttonText(const QAbstractButton *button)
    {
        QString text = button->text();
        text.replace("&&", QString(QChar(1))).remove('&').replace(QChar(1), '&');
        return text.simplified();
    }

    // The buttons that answer a dialog: push buttons that show and can be pressed
    QList<QAbstractButton*> answerButtons(QWidget *dialog)
    {
        QList<QAbstractButton*> buttons;
        for (QPushButton *button : dialog->findChildren<QPushButton*>())
            if (button->isVisible() && button->isEnabled() && !buttonText(button).isEmpty())
                buttons << button;
        return buttons;
    }
}

namespace
{
    // What read_dialog reads: the question that waits, else a window that
    // stands open beside the tools (the memo editor showing generated SQL).
    QWidget *dialogShown()
    {
        if (QWidget *question = toQuestion::open())
            return question;
        const QWidgetList tops = QApplication::topLevelWidgets();
        for (auto it = tops.crbegin(); it != tops.crend(); ++it)
            if (qobject_cast<QDialog*>(*it) && (*it)->isVisible())
                return *it;
        return nullptr;
    }
}

toAssistantContext::Dialog toAssistantSession::readDialog()
{
    Dialog found;
    QWidget *dialog = dialogShown();
    if (!dialog)
        return found;
    found.open = true;
    found.title = dialog->windowTitle();
    // TOra's questions about the agent are marked; by their title too, to be sure
    found.gate = dialog->property("assistantGate").toBool() || found.title.contains("assistant", Qt::CaseInsensitive)
                 || found.title.contains("asks for permission", Qt::CaseInsensitive);
    // the worksheet's question whether to save, of a tab that is the assistant's own
    if (const toWorksheet *sheet = qobject_cast<const toWorksheet*>(dialog->parentWidget()))
        found.ownTab = qobject_cast<QMessageBox*>(dialog) && sheet->property("assistantOwnTab").toBool();
    if (const QMessageBox *box = qobject_cast<QMessageBox*>(dialog))
    {
        found.text = box->text();
        if (!box->informativeText().isEmpty())
            found.text += "\n" + box->informativeText();
        // as text: a message may be written with tags
        if (Qt::mightBeRichText(found.text))
        {
            QTextDocument plain;
            plain.setHtml(found.text);
            found.text = plain.toPlainText();
        }
    }
    else
    {
        // what the dialog says: its labels, in the order they were made
        QStringList lines;
        for (const QLabel *label : dialog->findChildren<QLabel*>())
            if (label->isVisible() && !label->text().trimmed().isEmpty())
            {
                QString line = label->text();
                if (Qt::mightBeRichText(line))
                {
                    QTextDocument plain;
                    plain.setHtml(line);
                    line = plain.toPlainText();
                }
                lines << line;
            }
        // and the text shown in read-only views, such as the page of About in front
        for (const QTextEdit *view : dialog->findChildren<QTextEdit*>())
            if (view->isVisible() && view->isReadOnly() && !view->toPlainText().trimmed().isEmpty())
                lines << view->toPlainText().trimmed();
        for (const QPlainTextEdit *view : dialog->findChildren<QPlainTextEdit*>())
            if (view->isVisible() && view->isReadOnly() && !view->toPlainText().trimmed().isEmpty())
                lines << view->toPlainText().trimmed();
        for (const QsciScintilla *view : dialog->findChildren<QsciScintilla*>())
            if (view->isVisible() && !view->text().trimmed().isEmpty())
                lines << view->text().trimmed();
        found.text = lines.join("\n");
    }
    // a picture in rich text is the object replacement character as text
    found.text = found.text.remove(QChar(QChar::ObjectReplacementCharacter)).trimmed().left(4000);
    for (const QAbstractButton *button : answerButtons(dialog))
        found.buttons << buttonText(button);
    return found;
}

QString toAssistantSession::pressDialogButton(const QString &wanted)
{
    QWidget *dialog = dialogShown();
    if (!dialog)
        return "no dialog is open";
    for (QAbstractButton *button : answerButtons(dialog))
        if (buttonText(button).compare(wanted, Qt::CaseInsensitive) == 0)
        {
            emit activity(tr("Dialog \"%1\": %2").arg(dialog->windowTitle(), buttonText(button)));
            // from the event loop: the dialog may end the loop it runs in
            const QPointer<QAbstractButton> guarded(button);
            QTimer::singleShot(0, this, [guarded]()
            {
                if (guarded && guarded->isEnabled())
                    guarded->click();
            });
            return QString();
        }
    return "the dialog has no such button";
}

void toAssistantSession::whenPressSettled(bool closesTab, std::function<void()> then)
{
    const int tabs = toWorkSpaceSingle::Instance().toolWindowList().size();
    QTimer *look = new QTimer(this);
    QElapsedTimer *since = new QElapsedTimer;
    since->start();
    connect(look, &QObject::destroyed, this, [since]() { delete since; });
    connect(look, &QTimer::timeout, this, [this, look, since, tabs, closesTab, then]()
    {
        // a close may wait for its session: until the tab is gone, or a
        // question came in its place, or five seconds are over
        const bool gone = !dialogShown() && (!closesTab || toWorkSpaceSingle::Instance().toolWindowList().size() < tabs);
        if (since->elapsed() < 300 || (!gone && !(since->elapsed() > 600 && dialogShown()) && since->elapsed() < 5000))
            return;
        look->stop();
        look->deleteLater();
        then();
    });
    look->start(50);
}

namespace
{
    // Preferences, while open, is what the controls are: its pages, the values
    // on the page shown, its buttons
    QWidget *openPreferences()
    {
        for (QWidget *top : QApplication::topLevelWidgets())
            if (top->isVisible() && top->inherits("toPreferences"))
                return top;
        return nullptr;
    }
}

QList<toAssistantContext::Control> toAssistantSession::controls(int maxRows)
{
    if (QWidget *preferences = openPreferences())
        return toAssistantGui::controls(preferences, maxRows, nullptr, true);
    return toAssistantGui::controls(toWorkSpaceSingle::Instance().currentTool(), maxRows, mainWindow());
}

QString toAssistantSession::setControl(const QString &id, const QString &value)
{
    if (QWidget *preferences = openPreferences())
    {
        // A setting decides what TOra does from then on, to the user's data
        // too ("Autocommit changes"): each one is the user's to agree to, on
        // every type of connection.
        bool closed = false;
        const QString problem = toAssistantGui::setControl(preferences, id, value, nullptr, true,
                                [&](const toAssistantContext::Control &control, const QString &wanted)
        {
            const QString name = control.label.isEmpty() ? control.id : control.label;
            const bool button = control.kind == "button";
            QMessageBox box(QMessageBox::Warning, tr("The assistant asks to use TOra"),
                            button ? tr("The assistant wants to press this in Preferences:") : tr("The assistant wants to change this setting in Preferences:"),
                            QMessageBox::NoButton, preferences);
            box.setProperty("assistantGate", true);   // the user's to answer, never the agent's
            QString what = "<b>" + (button ? name : name + ": " + wanted.left(200)).toHtmlEscaped() + "</b>";
            if (!button)
                what += "<p>" + (control.current.isEmpty() ? QString() : tr("It is \"%1\" now.").arg(control.current.left(200)).toHtmlEscaped() + " ")
                        + tr("It holds from when Preferences is closed with OK, or Apply is pressed.") + "</p>";
            box.setInformativeText(what);
            box.setTextFormat(Qt::RichText);
            QPushButton *yes = box.addButton(button ? tr("Press it") : tr("Change it"), QMessageBox::ActionRole);
            QPushButton *no = box.addButton(tr("Don't"), QMessageBox::RejectRole);
            box.setDefaultButton(no);
            box.setEscapeButton(no);
            emit activity(tr("Waiting for your answer about \"%1\" in Preferences ...").arg(name));
            if (!askUser(box))
            {
                closed = true;
                return false;
            }
            if (box.clickedButton() != yes)
            {
                emit activity(tr("You declined \"%1\" in Preferences.").arg(name));
                return false;
            }
            return true;
        });
        if (closed)
            return "not done: the assistant was closed";
        if (problem.isEmpty())
            emit activity(tr("Preferences: chose \"%1\" in %2.").arg(value, id));
        return problem;
    }
    // a dialog waits for an answer: what is behind it is not to be changed
    if (QWidget *dialog = toQuestion::open())
        return QString("not done: the dialog \"%1\" is open and waits for an answer; read_dialog shows it").arg(dialog->windowTitle());
    const QString problem = toAssistantGui::setControl(toWorkSpaceSingle::Instance().currentTool(), id, value, mainWindow());
    if (problem.isEmpty())
        emit activity(tr("Chose \"%1\" in %2.").arg(value, id));
    return problem;
}

int toAssistantSession::connectionTypeNow()
{
    return m_connection ? toAssistantPermissions::of(*m_connection).type : int(Production);
}

namespace
{
    // The debugger of the connection that is open: the one in front, else another. None is made.
    toDebugger *debuggerOf(QWidget *window, toConnection *connection)
    {
        if (!window || !connection)
            return nullptr;
        toDebugger *found = nullptr;
        for (toDebugger *each : window->findChildren<toDebugger*>())
            if (&each->connection() == connection && (!found || each == toWorkSpaceSingle::Instance().currentTool()))
                found = each;
        return found;
    }
}

QJsonObject toAssistantSession::debuggerState()
{
    const toDebugger *debugger = debuggerOf(mainWindow(), m_connection);
    if (!debugger)
        return QJsonObject { { "error", "no PL/SQL Debugger is open for this connection: it opens with Debug (worksheetDebug in the SQL Editor, "
                                        "Debug in the PL/SQL Editor, the Schema Browser or the connections tree)" } };
    return debugger->state();
}

QString toAssistantSession::debuggerBreakpoint(const QString &owner, const QString &unit, const QString &type, int line, bool on, bool entry)
{
    toDebugger *debugger = debuggerOf(mainWindow(), m_connection);
    if (!debugger)
        return "no PL/SQL Debugger is open for this connection";
    if (entry)
    {
        const int halts = debugger->entryHalts(on);
        emit activity(tr("Debugger: the halts on entry switched %1.").arg(on ? tr("on") : tr("off")));
        return halts > 0 ? QString() : QString("this run has no halts on entry");
    }
    toDebugUnit what;
    what.owner = owner.toUpper();
    what.name = unit.toUpper();
    what.type = type;
    const QString problem = debugger->breakpointAt(what, line, on);
    if (problem.isEmpty())
        emit activity(tr("Debugger: breakpoint at %1 line %2 %3.").arg(what.text()).arg(line).arg(on ? tr("set") : tr("taken away")));
    return problem;
}

QJsonObject toAssistantSession::readPanel(const QString &name)
{
    QStringList known;
    for (const toShellPart *part : toShellPart::of(mainWindow()))
    {
        if (part->kind != toShellPart::Panel || !part->read)
            continue;
        known << part->id;
        if (part->id != name)
            continue;
        QJsonObject said = part->read();
        // the files the assistant may see are those of the project folder
        if (said.contains("folder") && said.contains("entries"))
        {
            const QString project = QDir(toAssistantPermissions::projectFolder()).canonicalPath();
            const QString shown = QDir(said.value("folder").toString()).canonicalPath();
            if (project.isEmpty() || shown.isEmpty() || (shown != project && !shown.startsWith(project + QLatin1Char('/'))))
            {
                said.remove("entries");
                said.remove("more_not_shown");
                said.remove("files_the_filter_hides");
                said.insert("note", QString("this folder is outside the project folder (%1): what is in it is the user's to tell you").arg(project));
            }
        }
        return said;
    }
    return QJsonObject { { "error", known.isEmpty() ? QString("TOra shows no such panel now")
                                    : QString("there is no panel \"%1\"; there are: %2").arg(name, known.join(", ")) } };
}

toAssistantContext::Grid toAssistantSession::readResults(int maxRows, const QString &name)
{
    return toAssistantGui::readGrid(toWorkSpaceSingle::Instance().currentTool(), maxRows, name);
}

// While the user types into a row of a Data tab, nothing of the assistant's
// moves that tab: its cursor, its rows, the table it shows, the tab in front.
// The tab says whether a cell of it is open; the text is what the agent is
// told, or empty. Asked before every tool that acts on the screen (whenFree).
QString toAssistantSession::rowBeingTyped() const
{
    const toToolWidget *front = toWorkSpaceSingle::Instance().currentTool();
    if (!front)
        return QString();
    for (const toResultTableData *data : front->findChildren<toResultTableData*>())
        if (data->isVisible() && data->beingEdited())
            return QString("the user is typing into a row of the Data tab in front%1: nothing was done, so that nothing moves under their hands. "
                           "Call again when they have left the row, not before.")
                   .arg(data->shownTable().isEmpty() ? QString() : " (" + data->shownTable() + ")");
    return QString();
}

// The Data tab in front, edited as the user edits it: values typed into a
// row, the row posted in the tab's own session. The commit stays the user's.
void toAssistantSession::editGridRow(const QJsonObject &input, std::function<void(const QJsonObject &)> done)
{
    // A row changed in a table without transactions is changed for good
    toToolWidget *front = m_closing || dialect() != MySql ? nullptr : toWorkSpaceSingle::Instance().currentTool();
    toResultTableData *data = nullptr;
    if (front && !input.value("add").toBool() && (!input.contains("post") || input.value("post").toBool()))
        for (toResultTableData *each : front->findChildren<toResultTableData*>())
            if (each->isVisible())
                data = each;
    if (!data)
        return editGridRowJudged(input, QString(), done);
    QJsonObject same = input;
    if (!same.contains("_table"))
        same.insert("_table", data->shownTable());
    findEngine(data->shownOwner(), data->shownName(), [this, same, done](const QString &lost) { editGridRowJudged(same, lost, done); });
}

// The text of a value the agent gives for a cell or in key. A text is taken
// as it is, true and false as those words. Anything else has no one text:
// a list or an object, and a number, which has been read into the nearest
// one a JSON number can hold before it arrives here (a long one with a
// fraction arrives as a whole number, and is not told from one).
static bool cellText(const QJsonValue &value, QString &text)
{
    if (value.isString())
        text = value.toString();
    else if (value.isBool())
        text = value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    else
        return false;
    return true;
}

void toAssistantSession::editGridRowJudged(const QJsonObject &input, const QString &lost, std::function<void(const QJsonObject &)> done)
{
    const auto refuse = [&done](const QString &why) { done(QJsonObject { { "error", why } }); };
    if (m_closing)
        return refuse("the connection was closed");
    toToolWidget *front = toWorkSpaceSingle::Instance().currentTool();
    toResultTableData *data = nullptr;
    if (front)
        for (toResultTableData *each : front->findChildren<toResultTableData*>())
            if (each->isVisible())
                data = each;
    if (!data)
        return refuse("no Data tab shows in the tool in front: open the table in the Schema Browser and bring its Data tab to the front");
    // a call that waited for the rows goes on with the table it began with, or not at all
    if (input.contains("_table") && input.value("_table").toString() != data->shownTable())
        return refuse(QString("the Data tab in front changed from %1 to %2 while its rows were waited for: nothing was changed. "
                              "Call again if %2 is the table you mean.").arg(input.value("_table").toString(), data->shownTable()));
    try
    {
        if (&front->connection() != m_connection)
            return refuse("the tool in front is on another connection: call get_context");
    }
    catch (...)
    {
        return refuse("the tool in front has no connection");
    }
    toResultTableViewEdit *grid = data->findChild<toResultTableViewEdit*>();
    toResultModelEdit *model = grid ? grid->editModel() : nullptr;
    // After a post the table is read again: for a moment the grid has no
    // columns, or not its rows yet. A call that comes right behind another
    // waits for them a little before it gives up.
    if (!model || model->state() != toResultModelEdit::Ready)
    {
        const int waited = input.value("_waited").toInt();
        if (waited < 20)
        {
            QJsonObject again = input;
            again.insert("_waited", waited + 1);
            again.insert("_table", data->shownTable());
            QTimer::singleShot(150, this, [this, again, done] { editGridRow(again, done); });
            return;
        }
        return refuse(model ? "the Data tab is reading its rows again: call again in a moment"
                            : "the Data tab has read no rows yet: wait for it, then call again");
    }
    if (grid->editTriggers() == QAbstractItemView::NoEditTriggers)
        return refuse("this Data tab cannot be edited: its Read Only switch is on, or the table's rows cannot be told apart (no key)");

    // Moving to another row posts what waits, and putting a refused row back
    // drops all of it: with changes of the user's waiting neither is ours to do
    if (!model->changes().isEmpty())
        return refuse("the Data tab holds changes that are not posted yet (the user's, or yours from a call with post: false): "
                      "the user posts or cancels them in the grid first; a new row nobody typed into goes with Refresh or with Delete on it. "
                      "Nothing was changed.");

    const QJsonObject values = input.value("values").toObject();
    if (values.isEmpty())
        return refuse("values is empty: name at least one column and what to put there");
    QHash<QString, int> columns;
    QStringList headings;
    for (int c = 1; c < model->columnCount(); ++c)
        if (!grid->isColumnHidden(c))
        {
            const QString heading = model->headerData(c, Qt::Horizontal, Qt::DisplayRole).toString().trimmed();
            columns.insert(heading, c);
            headings << heading;
        }
    // A column as it is written; in another case only where that names one
    // column (PostgreSQL may hold "Name" beside name)
    const auto columnOf = [&](const QString &named)
    {
        const QString name = named.trimmed();
        if (columns.contains(name))
            return columns.value(name);
        int found = -1;
        for (auto each = columns.constBegin(); each != columns.constEnd(); ++each)
            if (each.key().compare(name, Qt::CaseInsensitive) == 0)
                found = found == -1 ? each.value() : -2;
        return found;
    };
    const auto noColumn = [&](const QString &named)
    {
        return columnOf(named) == -2
               ? QString("the Data tab has several columns named %1 in different cases: write the name exactly as one of %2").arg(named, headings.join(", "))
               : QString("the Data tab has no column %1; its columns: %2").arg(named, headings.join(", "));
    };
    for (auto each = values.constBegin(); each != values.constEnd(); ++each)
        if (columnOf(each.key()) < 0)
            return refuse(noColumn(each.key()));
    const auto noText = [&](const QString &where, const QString &column, const QJsonValue &value)
    {
        return QString("the value for %1 in %2 is %3: give it as a text in quotes, exactly as it is to be typed into the cell, so that "
                       "nothing of it is changed on the way%4. Nothing was changed.")
               .arg(column, where, value.isArray() ? QString("a list") : value.isObject() ? QString("an object") : QString("a number"),
                    value.isDouble() ? QString(" (a number may arrive rounded)") : QString());
    };
    for (auto each = values.constBegin(); each != values.constEnd(); ++each)
    {
        QString text;
        if (!each.value().isNull() && !cellText(each.value(), text))
            return refuse(noText("values", each.key(), each.value()));
    }
    // How a cell is named in key and told in an answer: a NULL as null, the
    // rest as its text. Bytes have no name: what the grid shows for them
    // reads like other bytes or like a text (34 31 like the hexadecimal of
    // 41), so no row is looked for by a column that holds any.
    const auto bytesAt = [&](int r, int c) { return model->data(model->index(r, c), Qt::UserRole).typeId() == QMetaType::QByteArray; };
    // A text longer than read_results gives was shown by its start: its
    // length, else 0
    const auto longAt = [&](int r, int c)
    {
        const qsizetype size = model->data(model->index(r, c), Qt::DisplayRole).toString().size();
        return size > toAssistantTools::WidestValue ? size : 0;
    };
    const auto named = [&](int r, int c)
    {
        const QVariant raw = model->data(model->index(r, c), Qt::UserRole);
        if (!raw.isValid() || raw.isNull())
            return QJsonValue();
        return QJsonValue(model->data(model->index(r, c), Qt::EditRole).toString());
    };
    const bool add = input.value("add").toBool();
    int row = input.value("row").toInt() - 1;
    // The row by what it holds: a number in the grid is only a place, and a
    // table read again after a post may come back in another order
    const QJsonObject key = input.value("key").toObject();
    if (!add && !key.isEmpty())
    {
        for (auto each = key.constBegin(); each != key.constEnd(); ++each)
            if (columnOf(each.key()) < 0)
                return refuse(QString("key names a column the Data tab does not have, %1; its columns: %2").arg(each.key(), headings.join(", ")));
        for (auto each = key.constBegin(); each != key.constEnd(); ++each)
        {
            QString text;
            if (!each.value().isNull() && !cellText(each.value(), text))
                return refuse(noText("key", each.key(), each.value()));
            // A longer text was shown by its first characters, just this
            // many: such a text may be the start of the row's and the whole
            // of another row's, loaded now or not
            if (text.size() == toAssistantTools::WidestValue)
                return refuse(QString("key gives %1 a text of exactly %2 characters, which is where read_results and run_query cut a longer "
                                      "value: it may be the start of the row's text, and all of another row's. Nothing was changed. Name the "
                                      "row by other columns; where %1 is of the table's key, the row is not changed through edit_grid_row.")
                              .arg(each.key()).arg(toAssistantTools::WidestValue));
        }
        // Where the columns of the table's key show in the grid, key names
        // them: a row found by other columns alone may be another row, one
        // that holds those values since the grid was read.
        bool shows = !model->getPriKeys().isEmpty();
        for (const QString &part : model->getPriKeys())
            shows = shows && columnOf(part) >= 0;
        if (shows)
            for (const QString &part : model->getPriKeys())
            {
                bool named = false;
                for (auto each = key.constBegin(); !named && each != key.constEnd(); ++each)
                    named = columnOf(each.key()) == columnOf(part);
                if (!named)
                    return refuse(QString("key must name the columns of the table's key (%1), with the values read_results showed for the row; "
                                          "other columns may stand beside them. Nothing was changed.")
                                  .arg(QStringList(model->getPriKeys()).join(", ")));
            }
        for (auto each = key.constBegin(); each != key.constEnd(); ++each)
            for (int r = 0; r < model->rowCount(); ++r)
                if (bytesAt(r, columnOf(each.key())))
                    return refuse(QString("key cannot name a row by %1: the column holds bytes, and what a grid shows for bytes can stand for other "
                                          "bytes or for a text, so the row could be another one. Nothing was changed. This row is not changed "
                                          "through edit_grid_row.").arg(each.key()));
        QList<int> found;
        for (int r = 0; r < model->rowCount(); ++r)
        {
            bool same = true;
            for (auto each = key.constBegin(); same && each != key.constEnd(); ++each)
            {
                const QJsonValue held = named(r, columnOf(each.key()));
                QString wanted;
                cellText(each.value(), wanted);
                same = each.value().isNull() ? held.isNull() : !held.isNull() && held.toString() == wanted;
            }
            if (same)
                found << r;
        }
        if (found.isEmpty() && grid->running() && input.value("_waited").toInt() < 20)
        {
            // the rows are still coming
            QJsonObject again = input;
            again.insert("_waited", input.value("_waited").toInt() + 1);
            again.insert("_table", data->shownTable());
            QTimer::singleShot(150, this, [this, again, done] { editGridRow(again, done); });
            return;
        }
        if (found.isEmpty())
            return refuse("no row read so far holds the values of key: read_results shows the rows; the grid reads more as it is scrolled");
        if (found.size() > 1)
            return refuse(QString("%1 rows hold the values of key: name the columns of the table's key").arg(found.size()));
        if (input.contains("row") && row != found.first())
            return refuse(QString("row %1 does not hold the values of key; that row is number %2 now. Nothing was changed: read_results, then call again")
                          .arg(row + 1).arg(found.first() + 1));
        row = found.first();
    }
    // A number alone names a place: by the time the call arrives another row
    // may stand there (a row added or taken out, the table read again). Where
    // the grid tells its rows apart by a key, the call says which row it
    // means by what the row holds, and is told what stands at the number now.
    if (!add && key.isEmpty() && !model->getPriKeys().isEmpty())
    {
        QJsonObject answer { { "error", "say which row you mean with key: column headings and the values of that row as read_results showed them "
                                        "(the columns of the table's key; where the grid shows none, others that tell the row apart). A number alone is not taken here: "
                                        "it is a place in the grid, and another row may stand there since you read it. Nothing was changed." } };
        if (row >= 0 && row < model->rowCount())
        {
            // (as the grid shows it for the first columns: what a cell is edited as may have to be read from the database.
            // A value is told whole or not at all: a part of it could be all of another row's.)
            const auto shown = [&](const QString &heading)
            {
                const QModelIndex cell = model->index(row, columnOf(heading));
                const QVariant raw = model->data(cell, Qt::UserRole);
                if (!raw.isValid() || raw.isNull())
                    return QJsonValue();
                const QString text = model->data(cell, Qt::DisplayRole).toString();
                return text.size() > 80 ? QJsonValue(QJsonValue::Undefined) : QJsonValue(text);
            };
            // its key where the key's columns show (Oracle's row address does not): else its first columns
            QJsonObject there;
            for (const QString &name : model->getPriKeys())
                if (columnOf(name) >= 0 && !bytesAt(row, columnOf(name)))
                    there.insert(name, named(row, columnOf(name)));
            if (there.isEmpty())
                for (int i = 0; i < headings.size() && i < 8; ++i)
                    if (columnOf(headings.at(i)) >= 0 && !bytesAt(row, columnOf(headings.at(i))) && !shown(headings.at(i)).isUndefined())
                        there.insert(headings.at(i), shown(headings.at(i)));
            answer.insert("row_at_that_number_now", there);
            answer.insert("note", "row_at_that_number_now is what stands there at this moment. If it is not the row you read, do not use it: "
                                  "read_results again.");
        }
        return done(answer);
    }
    if (!add && (row < 0 || row >= model->rowCount()))
        return refuse(QString("row is the number in the grid's first column, 1 to %1 of the rows read so far; or give add: true for a new row")
                      .arg(model->rowCount()));
    // What is given takes the place of the whole cell: also of the part of
    // a long text that no tool showed
    if (!add)
        for (auto each = values.constBegin(); each != values.constEnd(); ++each)
            if (const qsizetype size = longAt(row, columnOf(each.key())))
                return refuse(QString("%1 of this row holds a text of %2 characters, and read_results and run_query give the first %3 of a value "
                                      "only: what you give would replace the whole text, the part you were not shown too. Nothing was changed. "
                                      "This cell is not changed through edit_grid_row: the user changes it in the grid, or write an UPDATE that "
                                      "changes the part you mean (execute_statement, where the user decides).")
                              .arg(each.key()).arg(size).arg(toAssistantTools::WidestValue));
    const bool post = !input.contains("post") || input.value("post").toBool();

    const toAssistantPermissions permissions = toAssistantPermissions::of(*m_connection);
    bool asked = false;
    if (permissions.production() || !lost.isEmpty())
    {
        QStringList lines;
        for (auto each = values.constBegin(); each != values.constEnd(); ++each)
        {
            QString text;
            cellText(each.value(), text);
            lines << QString("%1 = %2").arg(each.key(), each.value().isNull() ? QString("NULL") : text.left(200));
        }
        const QString which = add ? tr("add a row") : tr("change row %1").arg(row + 1);
        QMessageBox box(permissions.production() ? QMessageBox::Critical : QMessageBox::Warning, tr("The assistant asks to change a row"),
                        permissions.production() ? tr("The assistant wants to %1 in %2 on %3, %4:")
                        .arg(which, front->windowTitle(), m_connection->description(false), permissions.whyProduction())
                        : tr("The assistant wants to %1 in %2 on %3.").arg(which, data->shownName(), m_connection->description(false)),
                        QMessageBox::NoButton, front->window());
        box.setProperty("assistantGate", true);   // the user's to answer, never the agent's
        box.setInformativeText(lost.isEmpty() ? tr("The row is posted, not committed: Commit and Rollback on the Data tab stay yours.")
                               : "<p><b>" + lost.toHtmlEscaped() + "</b></p>");
        box.setDetailedText(lines.join("\n"));
        QPushButton *yes = box.addButton(add ? tr("Add it") : tr("Change it"), QMessageBox::ActionRole);
        QPushButton *no = box.addButton(tr("Don't"), QMessageBox::RejectRole);
        box.setDefaultButton(no);
        box.setEscapeButton(no);
        // While the question stands the user may close the tab, read the
        // table again or type into the grid: what was asked about is the row
        // as it was, so anything that moved ends the call
        const QPointer<toToolWidget> frontThen(front);
        const QPointer<toResultTableData> dataThen(data);
        const QPointer<toResultTableViewEdit> gridThen(grid);
        const QPointer<toResultModelEdit> modelThen(model);
        const int columnsThen = model->columnCount(), rowsThen = model->rowCount();
        const auto rowAsHeld = [](toResultModelEdit *of, int at)
        {
            QStringList held;
            for (int c = 1; c < of->columnCount(); ++c)
                held << of->data(of->index(at, c), Qt::DisplayRole).toString();
            return held;
        };
        const QStringList rowThen = add ? QStringList() : rowAsHeld(model, row);
        if (!askUser(box))
            return;
        const bool yesClicked = box.clickedButton() == yes;
        asked = true;
        if (!yesClicked)
            return done(QJsonObject { { "declined_by_user", true }, { "user_was_asked", true },
                                      { "note", "the user said no in TOra: nothing was changed. Do not try another way." } });
        bool moved = !frontThen || !dataThen || !gridThen || !modelThen;
        if (!moved)
        {
            moved = !data->isVisible() || toWorkSpaceSingle::Instance().currentTool() != front
                    || grid->editModel() != model || model->columnCount() != columnsThen
                    || !model->changes().isEmpty()
                    || grid->editTriggers() == QAbstractItemView::NoEditTriggers;
            for (const QWidget *editor : grid->viewport()->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly))
                moved = moved || (editor->isVisible() && editor->hasFocus());
            if (!moved && !add)
                moved = model->rowCount() != rowsThen || row >= model->rowCount() || rowAsHeld(model, row) != rowThen;
        }
        if (moved)
            return done(QJsonObject { { "error", "the Data tab changed while the user was asked (closed, read again, or edited): "
                                                 "nothing was changed. Call get_context and read_results, then ask again." },
                                      { "user_was_asked", true } });
    }

    auto said = std::make_shared<QStringList>();
    const QMetaObject::Connection hears = connect(&toGlobalEventSingle::Instance(), &toGlobalEvent::s_showMessage, this,
                                                  [said](const QString &text, bool, bool)
    {
        if (!text.trimmed().isEmpty() && !said->contains(text.simplified()))
            *said << text.simplified();
    });
    int first = 1;
    while (first < model->columnCount() && grid->isColumnHidden(first))
        ++first;
    if (add)
    {
        grid->setCurrentIndex(model->index(qMax(0, model->rowCount() - 1), first));
        grid->addRecord();
        row = grid->currentIndex().row();
    }
    else
        grid->setCurrentIndex(model->index(row, first));
    // which row this is, by the table's key as the row held it before the change
    QJsonObject keyOf;
    if (!add)
        for (const QString &name : model->getPriKeys())
            if (columnOf(name) >= 0 && !bytesAt(row, columnOf(name)))
                keyOf.insert(name, named(row, columnOf(name)));
    QStringList set, notSet;
    for (auto each = values.constBegin(); each != values.constEnd(); ++each)
    {
        const QModelIndex cell = model->index(row, columnOf(each.key()));
        // no value at all is the grid's NULL; an empty text is an empty text
        QString text;
        cellText(each.value(), text);
        const QVariant value = each.value().isNull() ? QVariant() : QVariant(text);
        ((model->flags(cell) & Qt::ItemIsEditable) && model->setData(cell, value, Qt::EditRole) ? set : notSet) << each.key();
    }
    bool posted = false;
    if (!notSet.isEmpty())
        data->cancelEdit();
    else if (post)
    {
        data->setQuiet(true);
        posted = data->maybeSave();
        data->setQuiet(false);
        if (!posted)
            data->cancelEdit(said->isEmpty() ? QString() : said->last());
    }
    disconnect(hears);
    emit activity(add ? tr("Added a row in %1").arg(front->windowTitle()) : tr("Changed row %1 in %2").arg(row + 1).arg(front->windowTitle()));
    QJsonObject result { { "row", row + 1 }, { "posted", posted } };
    if (!keyOf.isEmpty())
        result.insert("key_of_the_row", keyOf);
    if (posted)
        result.insert("row_numbers", "may have changed: a posted table can be read again in another order. Name the next row by key, or read_results first.");
    if (asked)
        result.insert("user_was_asked", true);
    // a question of TOra's that stands open (not a refusal: that is in the status line and in this answer)
    if (QWidget *open = toQuestion::open())
        result.insert("dialog_open", open->windowTitle().isEmpty() ? QString("a dialog") : open->windowTitle());
    // a line that a later one repeats whole (the reason, then the reason with what was put back) is told once
    for (int i = said->size() - 2; i >= 0; --i)
        for (int later = i + 1; later < said->size(); ++later)
            if (said->at(later).startsWith(said->at(i)))
            {
                said->removeAt(i);
                break;
            }
    if (!said->isEmpty())
        result.insert("status_line", said->join(" | "));
    // the server took the row and remarked on it: what is stored may not be what was given
    if (posted && !data->postRemarks().isEmpty())
        result.insert("database_warned", toRemarksLine(data->postRemarks()));
    if (!notSet.isEmpty())
        result.insert("error", QString("%1 cannot be changed in this grid; nothing was changed").arg(notSet.join(", ")));
    else if (post && !posted)
        result.insert("error", QString("the database did not take the row%1; the change was put back, nothing is waiting in the grid")
                      .arg(said->isEmpty() ? QString() : ": " + said->join(" | ")));
    else if (posted)
        result.insert("not_committed", "The row is posted in the Data tab's own session: only that tab sees it until the user presses its Commit. "
                                       "Your queries do not see it. Tell the user it waits for their Commit or Rollback.");
    else
        result.insert("not_posted", "The values are typed into the row and not sent: the user posts or cancels in the grid.");
    done(result);
}

void toAssistantSession::loadJudged(bool goodRowsOnly, const QString &lost, toImportData *shown, std::function<void(const QJsonObject &)> done)
{
    const toImport::Table &into = shown->targetTable();
    const QString table = into.schema + "." + into.name;
    if (toAssistantPermissions::of(*m_connection).type != Development || !lost.isEmpty())
    {
        QMessageBox box(QMessageBox::Warning, tr("The assistant asks to load rows"),
                        tr("The assistant wants to load the rows shown in the import window into %1 on %2.").arg(table, m_connection->description(false)),
                        QMessageBox::NoButton, shown->window());
        box.setProperty("assistantGate", true);   // the user's to answer, never the agent's
        box.setInformativeText(lost.isEmpty() ? tr("The rows are not committed: afterwards Commit or Rollback in the import window are yours.")
                               : "<p><b>" + tr("This changes or deletes rows that are there.").toHtmlEscaped() + " " + lost.toHtmlEscaped() + "</b></p>");
        QPushButton *yes = box.addButton(tr("Load"), QMessageBox::ActionRole);
        QPushButton *no = box.addButton(tr("Don't load"), QMessageBox::RejectRole);
        box.setDefaultButton(no);
        box.setEscapeButton(no);
        emit activity(tr("Waiting for your answer about loading into %1 ...").arg(table));
        if (!askUser(box))
            return;
        if (box.clickedButton() != yes)
        {
            emit activity(tr("You declined the load into %1.").arg(table));
            return done(QJsonObject { { "declined_by_user", true }, { "user_was_asked", true },
                                      { "user_answered", "no: nothing was loaded" } });
        }
    }
    emit activity(tr("Loading into %1, not committed ...").arg(table));
    const QPointer<toImportData> guard(shown);
    const bool values = sampleRowsAllowed();
    shown->loadUncommitted(goodRowsOnly,
                           [done, guard, table, values](const QString &refused, const toImportLoadResult &result)
    {
        if (!refused.isEmpty())
            return done(QJsonObject { { "error", refused } });
        QJsonObject out { { "table", table }, { "rows_read", double(result.rows) },
                          { "rows_loaded", double(result.done - result.unmatched) }, { "rows_left_out", double(result.rejected) },
                          { "seconds", result.seconds } };
        if (!result.error.isEmpty())
            out.insert("stopped_by", result.error);
        if (result.error.isEmpty() || result.errorRow <= 0) {} else
            out.insert("stopped_at_row", double(result.errorRow));
        if (result.unmatched > 0)
            out.insert("rows_that_matched_no_row_of_the_table", double(result.unmatched));
        if (result.several > 0)
        {
            // the key is in several rows of the table: rows_loaded counts rows of the file
            out.insert("rows_of_the_table_changed", double(result.tableRows()));
            out.insert("key_in_several_rows", QString("%1 row(s) of the file changed %2 rows of the table: the key ticked is in more than one row there. "
                                                      "Tell the user before they commit.").arg(result.several).arg(result.several + result.extra));
        }
        if (!result.rejectFile.isEmpty())
            out.insert("left_out_written_to", QDir::toNativeSeparators(result.rejectFile));
        // the server took the rows and remarked on them
        if (result.warned())
            out.insert("database_warned", toRemarksLine(result.remarks));
        if (guard)
        {
            // why rows were left out, as the check before the load found it
            const toImportCheckResult &check = guard->checkResult();
            QJsonArray first;
            for (qsizetype i = 0; i < check.first.size() && i < 40; ++i)
            {
                const toImport::Failure &failure = check.first.at(i);
                QJsonObject one { { "row", failure.row }, { "reason", failure.reason },
                                  { "column", failure.column >= 0 ? guard->targetTable().columns.value(failure.column).name : QStringLiteral("(the row)") } };
                if (values)
                    one.insert("value", failure.value.left(200));
                first << one;
            }
            if (!first.isEmpty())
                out.insert("left_out", first);
        }
        out.insert("committed", false);
        out.insert("note", result.uncommitted
                   ? "the rows are in the import window's session and NOT committed: Commit or Rollback there are the user's. "
                     "import_loaded_rows shows the table as that session sees it"
                   : "nothing is held uncommitted: the load put no row into the table, or it was rolled back");
        done(out);
    });
}

// Use this connection's import window. Limit starting folders to the project
// tree or the directory of the file the user opened.
void toAssistantSession::importCall(const QString &what, const QJsonObject &input, std::function<void(const QJsonObject &)> done)
{
    const auto refuse = [&done](const QString &why) { done(QJsonObject { { "error", why } }); };
    toImportData *window = nullptr;
    for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
        if (toImportData *each = qobject_cast<toImportData*>(tool))
            if (&each->connection() == m_connection && (!window || each->assist()))
                window = each;
    if (what == QLatin1String("save_copy"))
    {
        // The cleaned copy of what the import window loaded. Where it goes
        // is the user's to say, in TOra's dialog: the assistant names no file.
        toImportData *loaded = nullptr;
        for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
            if (toImportData *each = qobject_cast<toImportData*>(tool))
                if (&each->connection() == m_connection && (!loaded || each->copyOffered()))
                    loaded = each;
        if (!loaded)
            return refuse("no import window is open on this connection");
        toWorkSpaceSingle::Instance().setCurrentTool(loaded);
        bool otherEncoding = false;
        loaded->copyText(&otherEncoding);
        const std::shared_ptr<bool> replaced = std::make_shared<bool>(false);
        const auto saved = [done, otherEncoding, replaced](const QString &path, qint64 rows, const QString &error)
        {
            if (path.isEmpty() || !error.isEmpty())
                return done(QJsonObject { { "error", error.isEmpty() ? QString("no copy was written") : error } });
            QJsonObject given { { "file", QDir::toNativeSeparators(path) },
                                { "link", QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded) },
                                { "folder_link", QUrl::fromLocalFile(QFileInfo(path).absolutePath()).toString(QUrl::FullyEncoded) },
                                { "rows", double(rows) },
                                { "holds", "exactly the rows that are in the table from this load, as they went in; rows left out are not in it" } };
            if (otherEncoding && !toImportFile::isWorkbook(path))
                given.insert("encoding", "written as UTF-8 with a byte-order mark, not in the original's Windows-1252: a value of the rows has a "
                             "character that set lacks. Tell the user.");
            if (replaced && *replaced)
            {
                given.insert("user_was_asked", true);
                given.insert("user_answered", "replace: the file that was there has been replaced");
            }
            done(given);
        };
        // a file of the project folder named by the assistant: no Save
        // dialog; a file that is there already is still the user's to replace
        const QString asked = input.value("path").toString().trimmed();
        if (asked.isEmpty())
        {
            loaded->saveCopyChosen(saved);
            return;
        }
        QString target;
        if (const QString refused = toAssistantTools::writeTarget(toAssistantPermissions::projectFolder(), asked, target); !refused.isEmpty())
            return refuse(refused);
        QDir().mkpath(QFileInfo(target).absolutePath());
        emit activity(tr("Writing the cleaned copy to %1 ...").arg(QDir::toNativeSeparators(target)));
        // a file that is there: the user is asked, and the answer told as it was
        const bool wasThere = QFileInfo::exists(target);
        const QString question = tr("%1 already exists. Do you want to replace it?").arg(QDir::toNativeSeparators(target));
        *replaced = wasThere;
        const QString problem = loaded->saveCopy(target, false, saved);
        if (!problem.isEmpty())
        {
            if (wasThere && QFileInfo::exists(target))
                done(QJsonObject { { "error", problem }, { "user_was_asked", true }, { "question", question },
                                   { "user_answered", "keep: the file that was there is unchanged, no copy was written" } });
            else
                refuse(problem);
        }
        return;
    }
    if (what == QLatin1String("load") || what == QLatin1String("loaded_rows"))
    {
        // the type of the connection before anything of the window: a refusal that holds whatever is open
        if (what == QLatin1String("load") && toAssistantPermissions::of(*m_connection).production())
            return refuse("not on a Production connection: the user presses Load in the import window");
        toImportData *shown = nullptr;
        for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
            if (toImportData *each = qobject_cast<toImportData*>(tool))
                if (&each->connection() == m_connection && (!shown || each->hasTable()))
                    shown = each;
        if (!shown)
            return refuse("no import window is open on this connection");
        if (what == QLatin1String("loaded_rows"))
        {
            if (!sampleRowsAllowed())
                return refuse("rows of tables are not read here: the administrator has switched off row data for the assistant");
            shown->lookLoaded(qBound(1, input.value("max_rows").toInt(20), 200), done);
            return;
        }
        if (!shown->hasTable())
            return refuse("the import window has no table to load into: import_set_target first, or the user chooses file and table there");
        const toImport::Table &into = shown->targetTable();
        const QString table = into.schema + "." + into.name;
        // The ceiling of the connection's type: on production a load is the
        // user's own, on test the user is asked, development is not asked about.
        const toAssistantPermissions permissions = toAssistantPermissions::of(*m_connection);
        if (permissions.production())
            return refuse("not on a Production connection: the user presses Load in the import window");
        toWorkSpaceSingle::Instance().setCurrentTool(shown);
        const bool goodRowsOnly = !input.contains("good_rows_only") || input.value("good_rows_only").toBool();
        // rows that are there are changed for good in a table without transactions; new ones can be deleted again
        const QPointer<toImportData> still(shown);
        const auto load = [this, still, goodRowsOnly, table, done](const QString &lost)
        {
            if (!still || !still->hasTable() || still->targetTable().schema + "." + still->targetTable().name != table)
                return done(QJsonObject { { "error", "the import window was closed or went to another table: nothing was loaded" } });
            loadJudged(goodRowsOnly, lost, still, done);
        };
        if (shown->chosenMode() == int(toImport::Insert))
            load(QString());
        else
            findEngine(into.schema, into.name, load);
        return;
    }
    if (what == QLatin1String("begin"))
    {
        const QString project = QDir(toAssistantPermissions::projectFolder()).canonicalPath();
        const QString asked = input.value("folder").toString().trimmed();
        QString target;
        if (asked == QLatin1String("window"))
        {
            if (!window || window->filePath().isEmpty())
                return refuse("no file is open in an import window of this connection: the user opens one there, or names a folder of the project");
            target = QFileInfo(window->filePath()).canonicalPath();
        }
        else
        {
            if (asked.startsWith('~') || QDir::isAbsolutePath(asked))
                return refuse("give the folder relative to the project folder " + project + ", or \"window\" for the folder of the file open in the import window");
            // where it really is: a link in the project that leads out of it does not count as in it
            target = QDir(QDir(project).absoluteFilePath(asked)).canonicalPath();
            if (target.isEmpty())
                return refuse("there is no folder " + asked + " in the project folder " + project);
            if (project.isEmpty() || (target != project && !target.startsWith(project + "/")))
                return refuse("the folder has to be the project folder " + project + " or inside it");
        }
        if (target.isEmpty() || !QFileInfo(target).isDir())
            return refuse("that is no folder");
        if (!window)
        {
            try
            {
                for (toTool *tool : ToolsRegistrySing::Instance())
                {
                    if (!tool->menuItem() || QString::fromLatin1(tool->menuItem()) != "Import Table Data" || !tool->canHandle(*m_connection))
                        continue;
                    // a new tool is made for the connection that is current in the main window: the assistant's
                    if (&toConnectionRegistrySing::Instance().currentConnection() != m_connection)
                        toConnectionRegistrySing::Instance().changeConnection(*m_connection);
                    window = qobject_cast<toImportData*>(tool->createWindow());
                }
            }
            catch (...)
            {
                window = nullptr;
            }
            if (!window)
                return refuse("the Import Table Data window could not be opened for this connection");
            emit activity(tr("The Import Table Data window was opened for an assisted import."));
        }
        // an import under way is the user's work: it is not put aside for another folder by a tool
        if (window->assist() && QDir(window->assist()->folder()) != QDir(target) && !window->assist()->snapshot().steps.isEmpty())
            return refuse("an assisted import of " + window->assist()->folder() + " with steps is open in the import window; "
                          "the user closes that window before another folder is begun");
        window->beginAssist(target);
    }
    if (!window)
        return refuse("no assisted import is open: call import_begin first");
    if (what == QLatin1String("set_target"))
        return toImportAssistTools::target(window, input, !toPolicy::isSet(QStringLiteral("DisableAssistantRowData")), done);
    toImportAssistTools::call(window, what, input, !toPolicy::isSet(QStringLiteral("DisableAssistantRowData")), done);
}

QString toAssistantSession::exportResults(const QString &format, const QString &path, QString &saved, QString &notes, QString &partial)
{
    QString target;
    if (const QString refused = toAssistantTools::writeTarget(toAssistantPermissions::projectFolder(), path, target); !refused.isEmpty())
        return refused;
    if (const QString kept = mayReplace(target); !kept.isEmpty())
        return kept;
    QDir().mkpath(QFileInfo(target).absolutePath());
    const QString problem = toAssistantGui::exportGrid(toWorkSpaceSingle::Instance().currentTool(), format, target, &notes, &partial);
    if (problem.isEmpty())
    {
        saved = target;
        wrote(target);
        // the user reads it here, whatever the agent goes on to say
        emit activity(partial.isEmpty() ? tr("The results were saved as %1.").arg(QDir::toNativeSeparators(target))
                      : tr("Rows of the grid were saved as %1. %2").arg(QDir::toNativeSeparators(target), partial));
    }
    else
        partial.clear();
    return problem;
}

QString toAssistantSession::screenshot(const QString &what, const QString &path, QString &saved, int &width, int &height)
{
    QString target;
    if (const QString refused = toAssistantTools::writeTarget(toAssistantPermissions::projectFolder(), path, target); !refused.isEmpty())
        return refused;

    // TOra's own widgets, drawn by themselves: not the screen, so nothing of other programs
    QWidget *widget = nullptr;
    if (what == "dialog")
    {
        widget = toQuestion::open();
        if (!widget)
            return "no dialog is open";
    }
    else if (what == "tool")
    {
        widget = toWorkSpaceSingle::Instance().currentTool();
        if (!widget)
            return "no tool is open";
    }
    else
        widget = mainWindow();
    if (!widget)
        return "TOra's window could not be reached";
    const QPixmap picture = widget->grab();
    if (picture.isNull())
        return "the picture could not be taken";
    if (const QString kept = mayReplace(target); !kept.isEmpty())
        return kept;
    QDir().mkpath(QFileInfo(target).absolutePath());
    // whole or not at all: who reads the file at once never gets half of it
    QSaveFile file(target);
    if (!file.open(QIODevice::WriteOnly) || !picture.save(&file, "PNG") || !file.commit())
        return "the picture could not be written to " + target;
    saved = target;
    wrote(target);
    width = picture.width();
    height = picture.height();
    emit activity(tr("A picture of TOra was saved as %1.").arg(QDir::toNativeSeparators(target)));
    return QString();
}

// ---- the local index

toAssistantContext::IndexStatus toAssistantSession::indexStatus() const
{
    toMetadataIndexer &indexer = toMetadataIndexer::of(*m_connection);
    IndexStatus status;
    status.ownSchema = indexer.ownSchema();
    status.extraSchemas = indexer.extraSchemas();
    status.busy = indexer.busy();
    if (const toMetadataIndex *index = indexer.index())
    {
        status.schemas = index->schemas();
        status.exists = !status.schemas.isEmpty();
        status.built = index->note("built");
        status.checked = index->note("checked");
        status.bytes = index->fileSize();
    }
    return status;
}

void toAssistantSession::refreshIndex(bool full, std::function<void(const QString &, bool)> done)
{
    toMetadataIndexer &indexer = toMetadataIndexer::of(*m_connection);
    if (indexer.busy())
    {
        done("the index is being read just now; ask index_status in a moment", false);
        return;
    }
    if (!indexer.identified())
    {
        done("TOra has not yet found out which database this is; try again in a moment", false);
        return;
    }
    // told once, when this run is over
    auto told = std::make_shared<QMetaObject::Connection>();
    *told = connect(&indexer, &toMetadataIndexer::finished, this, [told, done](const QString &result, bool ok)
    {
        QObject::disconnect(*told);
        done(result, ok);
    });
    emit activity(full ? tr("Rebuilding the local index ...") : tr("Refreshing the local index ..."));
    // without an index there is nothing to compare with: it is built
    const bool exists = indexer.index() && !indexer.index()->schemas().isEmpty();
    if (full || !exists)
        indexer.build();
    else
        indexer.refresh();
}

void toAssistantSession::addIndexSchema(const QString &schema, std::function<void(const QString &, bool)> done)
{
    toMetadataIndexer &indexer = toMetadataIndexer::of(*m_connection);
    if (!indexer.identified())
    {
        done("TOra has not yet found out which database this is; try again in a moment", false);
        return;
    }
    const bool added = schema != indexer.ownSchema() && !indexer.extraSchemas().contains(schema);
    if (added)
        indexer.setExtraSchemas(indexer.extraSchemas() << schema);
    // a refresh reads the schemas that are new to the list
    refreshIndex(false, [done, schema, added, this](const QString &result, bool ok)
    {
        toMetadataIndexer &indexer = toMetadataIndexer::of(*m_connection);
        const toMetadataIndex *index = indexer.index();
        if (ok && index && index->covers(schema) && index->objects(schema, QStringList(), QString(), 1).isEmpty())
        {
            // a name the database does not have would stay in the list for
            // good and be read at every refresh: it is taken out again
            if (added)
            {
                QStringList kept = indexer.extraSchemas();
                kept.removeAll(schema);
                indexer.setExtraSchemas(kept);
                // and out of the index, which a refresh does for a schema no longer wanted
                indexer.refresh();
            }
            done(QString("%1 was not added: the database has no such schema, or nothing in it that the connected user may see. "
                         "Names are taken as the database stores them.").arg(schema), false);
        }
        else
            done(result, ok);
    });
}

void toAssistantSession::toolCalled(const QString &name, const QJsonObject &input)
{
    // every call is in the log of what the agent did; the answer follows
    toAssistantLog &log = toAssistantLog::instance();
    if (log.folder().isEmpty())
        log.setFolder(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/assistant-history");
    m_logged[name] << log.begin(m_connection->description(false), name, input);
    emit activity(tr("Tool: %1 ...").arg(name));
    // The user may be typing to the agent while its tools change tabs: the
    // keyboard stays where they type, or their letters land in an editor.
    m_typedIn = nullptr;
    for (QWidget *at = QApplication::focusWidget(); at; at = at->parentWidget())
        if (at->inherits("toAssistantDock"))
            m_typedIn = QApplication::focusWidget();
    ++m_toolsAtWork;
    m_clickedSince = false;
    if (!m_guarding)
    {
        m_guarding = true;
        // a click is the user choosing another place to type
        class Clicked : public QObject
        {
            public:
                Clicked(bool *was, QObject *parent) : QObject(parent), Was(was) {}
                bool *Was;
                bool eventFilter(QObject *, QEvent *event) override
                {
                    if (event->type() == QEvent::MouseButtonPress && event->spontaneous())
                        *Was = true;
                    return false;
                }
        };
        qApp->installEventFilter(new Clicked(&m_clickedSince, this));
        // Given back at once, not after the tool: a letter typed in between
        // would be written into the editor that took the keyboard.
        connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now)
        {
            if (!now || now == m_typedIn || m_clickedSince)
                return;
            if (m_toolsAtWork > 0 || QDateTime::currentMSecsSinceEpoch() < m_guardUntil)
                keepTyping();
        });
    }
}

void toAssistantSession::keepTyping()
{
    // not over a question: that is the user's to answer
    if (!m_typedIn || !m_typedIn->isVisible() || QApplication::focusWidget() == m_typedIn
            || QApplication::activeModalWidget() || toQuestion::open())
        return;
    m_typedIn->setFocus(Qt::OtherFocusReason);
}

void toAssistantSession::toolAnswered(const QString &name, const QJsonObject &result, bool failed)
{
    // now, and for a moment more: a tab that comes to the front takes the keyboard late
    m_toolsAtWork = qMax(0, m_toolsAtWork - 1);
    m_guardUntil = QDateTime::currentMSecsSinceEpoch() + 400;
    if (!m_clickedSince)
        keepTyping();
    if (!m_logged.value(name).isEmpty())
        toAssistantLog::instance().end(m_logged[name].takeFirst(), result, failed);
    if (name != "write_editor" || failed)
        emit activity(failed ? tr("Tool: %1 could not answer").arg(name) : tr("Tool: %1 answered").arg(name));
}
