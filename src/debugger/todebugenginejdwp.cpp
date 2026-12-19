// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "debugger/todebugenginejdwp.h"

#include "core/toconnection.h"
#include "core/toconnectionsub.h"
#include "core/toconnectionsubloan.h"
#include "core/toquery.h"
#include "core/tosql.h"
#include "debugger/todebugcall.h"
#include "debugger/todebugdbms.h"
#include "debugger/todebugjdwpconnection.h"
#include "debugger/todebuglog.h"

#include <QtCore/QDeadlineTimer>
#include <QtCore/QMutex>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtCore/QWaitCondition>
#include <QtNetwork/QNetworkInterface>

using namespace toJdwp;

namespace
{
const QString Controller = QStringLiteral("jdwp engine");
const QString TargetThread = QStringLiteral("jdwp target");

// How long a read at a halt waits for its answer. The VM is suspended
// then and answers in milliseconds; one that does not is given up.
const int AskMs = 30000;
// How many lines of TOra's own block a pause steps over to reach a unit
const int MostSeeking = 200;
// After this long without the answer to a Suspend the user is told that
// the target is inside a SQL statement
const int SqlSaidMs = 1000;

static toSQL SQLOptimize("toDebugJdwp:Optimize",
                         "ALTER SESSION SET PLSQL_OPTIMIZE_LEVEL = 1",
                         "Debugger, JDWP: keep every line of the anonymous blocks the target runs");

static toSQL SQLDebugBlocks("toDebugJdwp:DebugBlocks",
                            "ALTER SESSION SET PLSQL_DEBUG = TRUE",
                            "Debugger, JDWP: compile the anonymous blocks the target runs with debug information");

static toSQL SQLPrepare("toDebugJdwp:Prepare",
                        "BEGIN\n"
                        "  SYS.DBMS_OUTPUT.ENABLE(NULL);\n"
                        "  :address<char[200],out> := SYS_CONTEXT('USERENV', 'IP_ADDRESS');\n"
                        "END;",
                        "Debugger, JDWP: collect DBMS_OUTPUT, and give the address the database sees this client as");

static toSQL SQLConnect("toDebugJdwp:Connect",
                        "BEGIN\n"
                        "  SYS.DBMS_DEBUG_JDWP.CONNECT_TCP(:host<char[200],in>, :port<char[10],in>);\n"
                        "END;",
                        "Debugger, JDWP: have the target session connect to the debugger");

static toSQL SQLDisconnect("toDebugJdwp:Disconnect",
                           "BEGIN\n"
                           "  SYS.DBMS_DEBUG_JDWP.DISCONNECT;\n"
                           "END;",
                           "Debugger, JDWP: end debugging in the target session");

static toSQL SQLOutput("toDebugJdwp:Output",
                       "WITH FUNCTION tora_lines RETURN SYS.ODCIVARCHAR2LIST IS\n"
                       "  line VARCHAR2(32767);\n"
                       "  status INTEGER;\n"
                       "  result SYS.ODCIVARCHAR2LIST := SYS.ODCIVARCHAR2LIST();\n"
                       "BEGIN\n"
                       "  LOOP\n"
                       "    SYS.DBMS_OUTPUT.GET_LINE(line, status);\n"
                       "    EXIT WHEN status <> 0;\n"
                       "    result.EXTEND;\n"
                       "    result(result.COUNT) := SUBSTRB(line, 1, 4000);\n"
                       "  END LOOP;\n"
                       "  RETURN result;\n"
                       "END;\n"
                       "SELECT column_value FROM TABLE(tora_lines)",
                       "Debugger, JDWP: what the run wrote with DBMS_OUTPUT, a line a row");

static toSQL SQLTransaction("toDebugJdwp:Transaction",
                            "SELECT SYS.DBMS_TRANSACTION.LOCAL_TRANSACTION_ID FROM sys.dual",
                            "Debugger, JDWP: whether the target session holds uncommitted changes");

QString text(const toQValue &value)
{
    return value.isNull() ? QString() : value.displayData();
}

void execute(toConnectionSubLoan &loan, const toSQL &sql, const toQueryParams &params = toQueryParams())
{
    toQuery query(loan, sql, params);
    query.eof();
}

QStringList rows(toConnectionSubLoan &loan, const toSQL &sql)
{
    QStringList result;
    toQuery query(loan, sql, toQueryParams());
    while (!query.eof())
        result.append(text(query.readValue()));
    return result;
}

/** Whether the error says the database could not come back to TOra */
bool callbackError(const QString &error)
{
    return error.contains(QLatin1String("ORA-24247")) || error.contains(QLatin1String("ORA-30683")) || error.contains(QLatin1String("ORA-30699"))
           || (error.contains(QLatin1String("DBMS_DEBUG_JDWP")) && (error.contains(QLatin1String("PLS-00201")) || error.contains(QLatin1String("ORA-06550"))));
}

QString errorText(int error)
{
    return QStringLiteral("ORA-%1").arg(error, 5, 10, QLatin1Char('0'));
}

QString placeText(const Location &location)
{
    return QStringLiteral("class %1 method %2 line %3").arg(location.classId).arg(location.methodId).arg(location.index);
}
}

struct toDebugEngineJdwp::Target
{
    enum Phase
    {
        Idle,
        Preparing,
        Ready,       // waits for the listener's address
        Connecting,  // in CONNECT_TCP
        Running,     // in the user's call
        Closing,
        Done
    };

    explicit Target(toConnection &to)
        : connection(&to)
        , use(toConnectionUse::ifOpen(to))
    {
    }
    ~Target()
    {
        // A session that has been debugged is closed, not given to anybody else
        if (loan)
            (*loan)->setBroken();
    }

    QMutex lock;
    QWaitCondition wake;
    toConnection *connection;
    // Taken where the engine is made, on the interface thread: the engine's
    // thread and the target's borrow later.
    toConnectionUse use;
    toDebugEngineJdwp *engine = nullptr;  // null: nobody is to be told anything any more

    std::unique_ptr<toConnectionSubLoan> loan;  // used by the target thread only while a run lasts
    toConnectionSub *sub = nullptr;             // the same, for the break from any thread
    bool initialized = false;

    quint64 run = 0;
    Phase phase = Idle;
    bool go = false;       // the listener is up: host and port are set
    QString host;
    int port = 0;
    bool stopped = false;  // the run is to end
    QString failure;       // the engine failed: the run ends as EngineLost with it
    QString failureHint;

    void breakTarget()  // with the lock held
    {
        // Given while the target is halted it takes effect when the VM is resumed
        if (sub && phase != Idle && phase != Done)
        {
            try
            {
                sub->cancel();
            }
            catch (...)
            {
            }
        }
    }
};

void toDebugEngineJdwp::runTarget(const std::shared_ptr<Target> &target, const toDebugCall &call)
{
    QString setupError;
    QString callError;
    QStringList lines;
    bool uncommitted = false;
    bool ran = false;
    QList<toDebugResult> results;
    QString host;
    int port = 0;
    try
    {
        if (!target->loan)
        {
            TODEBUGLOG(TargetThread, QStringLiteral("takes a session"));
            auto loan = std::make_unique<toConnectionSubLoan>(*target->connection);
            QMutexLocker locker(&target->lock);
            target->sub = *loan;
            target->loan = std::move(loan);
        }
        toConnectionSubLoan &loan = *target->loan;
        // The run's schema (the SQL Editor's): switched, or put back on the
        // login's, by the next statement, which comes before the debugging starts
        loan.Schema = call.schema;
        loan.SchemaInitialized = !call.schema.isEmpty() && loan->schema() == call.schema;
        if (!target->initialized)
        {
            TODEBUGLOG(TargetThread, QStringLiteral("-> prepare"));
            execute(loan, SQLOptimize);
            try
            {
                execute(loan, SQLDebugBlocks);
            }
            catch (const QString &error)
            {
                // Without it the call's own block has no lines; the units do
                TODEBUGLOG(TargetThread, QStringLiteral("PLSQL_DEBUG not set: %1").arg(toDebugLog::cut(error)));
            }
            QMutexLocker locker(&target->lock);
            target->initialized = true;
        }
        QString address;
        {
            toQuery query(loan, SQLPrepare, toQueryParams());
            address = text(query.readValue());
        }
        TODEBUGLOG(TargetThread, QStringLiteral("<- the database sees this client as '%1'").arg(address));
        {
            QMutexLocker locker(&target->lock);
            target->phase = Target::Ready;
            if (target->engine && !target->stopped)
                QMetaObject::invokeMethod(
                    target->engine,
                    [to = target->engine, of = target->run, address]() {
                        if (to->run() == of)
                            to->targetReady(address);
                    },
                    Qt::QueuedConnection);
            while (!target->go && !target->stopped && target->failure.isEmpty())
                target->wake.wait(&target->lock);
            if (target->go && !target->stopped && target->failure.isEmpty())
            {
                host = target->host;
                port = target->port;
                target->phase = Target::Connecting;
            }
        }
        if (port == 0)
            TODEBUGLOG(TargetThread, QStringLiteral("the call is not run"));
        else
        {
            TODEBUGLOG(TargetThread, QStringLiteral("-> connect to %1 port %2").arg(host).arg(port));
            execute(loan, SQLConnect, toQueryParams() << toQValue(host) << toQValue(QString::number(port)));
            TODEBUGLOG(TargetThread, QStringLiteral("<- connected"));
            {
                QMutexLocker locker(&target->lock);
                target->phase = Target::Running;
            }
            ran = true;
            TODEBUGLOG(TargetThread, QStringLiteral("-> the call"));
            try
            {
                // The values of the binds that are read, in the order
                // written; then those given back, in the same order
                const QList<toDebugBindRef> binds = toDebugBinds(call.text);
                toQueryParams params;
                for (const toDebugBindRef &bind : binds)
                {
                    if (!bind.in)
                        continue;
                    const QString value = call.values.value(bind.name);
                    params << (value.isNull() ? toQValue() : toQValue(value));
                }
                toQuery query(loan, call.text, params);
                for (const toDebugBindRef &bind : binds)
                {
                    if (!bind.out)
                        continue;
                    const toQValue value = query.readValue();
                    toDebugResult result;
                    result.name = bind.name;
                    result.isNull = value.isNull();
                    result.text = text(value);
                    results.append(result);
                }
                if (results.isEmpty())
                    query.eof();
                TODEBUGLOG(TargetThread, QStringLiteral("<- the call returned, %1 value(s)").arg(results.size()));
            }
            catch (const QString &error)
            {
                callError = error.isEmpty() ? QStringLiteral("error") : error;
                TODEBUGLOG(TargetThread, QStringLiteral("<- the call failed: %1").arg(toDebugLog::cut(callError)));
            }
            {
                QMutexLocker locker(&target->lock);
                target->phase = Target::Closing;
            }
            try
            {
                TODEBUGLOG(TargetThread, QStringLiteral("-> disconnect"));
                execute(loan, SQLDisconnect);
            }
            catch (const QString &error)
            {
                TODEBUGLOG(TargetThread, QStringLiteral("<- disconnect failed: %1").arg(toDebugLog::cut(error)));
            }
            lines = rows(loan, SQLOutput);
            const QStringList transaction = rows(loan, SQLTransaction);
            uncommitted = !transaction.isEmpty() && !transaction.first().isEmpty();
            TODEBUGLOG(TargetThread, QStringLiteral("<- %1 line(s) of output, %2")
                                         .arg(lines.size())
                                         .arg(uncommitted ? QStringLiteral("uncommitted changes") : QStringLiteral("no open transaction")));
        }
    }
    catch (const QString &error)
    {
        setupError = error.isEmpty() ? QStringLiteral("error") : error;
        TODEBUGLOG(TargetThread, QStringLiteral("<- failed: %1").arg(toDebugLog::cut(setupError)));
    }
    QMutexLocker locker(&target->lock);
    toDebugOutcome outcome;
    outcome.uncommitted = uncommitted;
    outcome.callRan = ran;
    bool discard = false;
    if (!target->failure.isEmpty())
    {
        outcome.kind = toDebugOutcome::EngineLost;
        outcome.error = target->failure;
        outcome.hint = target->failureHint;
        outcome.callbackFailed = !ran;
        discard = ran;
    }
    else if (!setupError.isEmpty())
    {
        if (target->stopped)
            outcome.kind = toDebugOutcome::Stopped;
        else
        {
            outcome.kind = toDebugOutcome::EngineLost;
            outcome.error = toDebugDbms::firstMessage(setupError);
            outcome.hint = toDebugEngineJdwp::hintFor(setupError, host, port, target->connection->user());
            // Only before the call was sent: after it, nothing may be run again unasked
            outcome.callbackFailed = !ran && callbackError(setupError);
        }
        // The session itself is as it was when CONNECT_TCP was refused
        discard = ran || setupError.contains(QLatin1String("ORA-03113")) || setupError.contains(QLatin1String("ORA-03114"));
    }
    else if (!callError.isEmpty())
    {
        if (target->stopped || callError.contains(QLatin1String("ORA-01013")))
            outcome.kind = toDebugOutcome::Stopped;
        else if (callError.contains(QLatin1String("ORA-30687")) || callError.contains(QLatin1String("ORA-03113"))
                 || callError.contains(QLatin1String("ORA-03114")))
        {
            // The database ends a session whose debugger went away
            outcome.kind = toDebugOutcome::EngineLost;
            outcome.error = toDebugDbms::firstMessage(callError);
            outcome.hint = tr("The debug connection to the database was lost. Start the run again; a new session is opened for it.");
            discard = true;
        }
        else
        {
            outcome.kind = toDebugOutcome::Failed;
            outcome.error = toDebugDbms::runError(callError);
            const toDebugDbms::Place place = toDebugDbms::raisedAt(callError);
            outcome.unit = place.unit;
            outcome.line = place.line;
        }
    }
    else if (!ran)
        outcome.kind = toDebugOutcome::Stopped;
    else
        outcome.results = results;
    if (discard && target->loan)
    {
        // Its state is not known: never used again
        (*target->loan)->setBroken();
        target->sub = nullptr;
        target->initialized = false;
        target->loan.reset();
    }
    target->phase = Target::Done;
    target->wake.wakeAll();
    TODEBUGLOG(TargetThread, QStringLiteral("run over, outcome %1").arg(int(outcome.kind)));
    if (!target->engine)
        return;
    QMetaObject::invokeMethod(
        target->engine,
        [to = target->engine, of = target->run, outcome, lines]() {
            if (to->run() == of)
                to->finishRun(outcome, lines);
        },
        Qt::QueuedConnection);
}

// ---- Names ----

toDebugUnit toDebugEngineJdwp::unitOf(const QString &signature)
{
    toDebugUnit unit;
    static const QString Prefix = QStringLiteral("L$Oracle/");
    if (!signature.startsWith(Prefix) || !signature.endsWith(QLatin1Char(';')))
        return unit;
    const QString inner = signature.mid(Prefix.size(), signature.size() - Prefix.size() - 1);
    const qsizetype first = inner.indexOf(QLatin1Char('/'));
    const qsizetype second = first < 0 ? -1 : inner.indexOf(QLatin1Char('/'), first + 1);
    if (second < 0 || second + 1 >= inner.size())
        return unit;
    const QString kind = inner.left(first);
    QString type;
    if (kind == QLatin1String("Procedure"))
        type = QStringLiteral("PROCEDURE");
    else if (kind == QLatin1String("Function"))
        type = QStringLiteral("FUNCTION");
    else if (kind == QLatin1String("Package"))
        type = QStringLiteral("PACKAGE");
    else if (kind == QLatin1String("PackageBody"))
        type = QStringLiteral("PACKAGE BODY");
    else if (kind == QLatin1String("Trigger"))
        type = QStringLiteral("TRIGGER");
    else if (kind == QLatin1String("Type"))
        type = QStringLiteral("TYPE");
    else if (kind == QLatin1String("TypeBody"))
        type = QStringLiteral("TYPE BODY");
    else if (kind != QLatin1String("Block"))
        return unit;
    unit.owner = inner.mid(first + 1, second - first - 1);
    unit.name = inner.mid(second + 1);  // a quoted name may hold a slash
    unit.type = type;
    return unit;
}

int toDebugEngineJdwp::errorOf(const QString &signature)
{
    static const QString Mark = QStringLiteral("EXCEPTION_ORA_");
    const qsizetype at = signature.indexOf(Mark);
    if (at < 0)
        return 0;
    QString digits = signature.mid(at + Mark.size());
    if (digits.endsWith(QLatin1Char(';')))
        digits.chop(1);
    bool ok = false;
    const int error = digits.toInt(&ok);
    return ok && error > 0 ? error : 0;
}

// ---- The engine, in its thread ----

toDebugEngineJdwp::toDebugEngineJdwp(toConnection &connection)
    : toDebugEngineJdwp(connection, Callback())
{
}

toDebugEngineJdwp::toDebugEngineJdwp(toConnection &connection, const Callback &callback)
    : m_connection(connection)
    , m_callback(callback)
    , m_target(std::make_shared<Target>(connection))
{
    m_target->engine = this;
}

// Windows 11 may drop the first callback on public networks before prompting.
// Private networks and VPNs may show no prompt.
QString toDebugEngineJdwp::firewallHint()
{
#if defined(Q_OS_WIN)
    return tr("Windows Firewall blocks the first connection before it asks. If it has just asked whether to allow TOra, click Allow there (it "
              "needs an administrator), then try again. If it did not ask, or the question was canceled: Windows Security > Firewall & network "
              "protection > Allow an app through firewall, find TOra and tick the box of the network in use (Private or Public).");
#elif defined(Q_OS_MACOS)
    return tr("If the firewall of this Mac is on: System Settings > Network > Firewall > Options, and allow incoming connections for TOra; "
              "then try again.");
#else
    return tr("If this computer runs a firewall (firewalld, ufw), it has to let the port in: set a port range in Preferences, PL/SQL "
              "Debugger, and open that range for TCP; then try again.");
#endif
}

QString toDebugEngineJdwp::hintFor(const QString &error, const QString &host, int port, const QString &user)
{
    if (error.contains(QLatin1String("ORA-24247")))
        return tr("The database does not let this login open a network connection to %1. A DBA allows it with:\n%2").arg(host, aclStatement(host, user));
    if (error.contains(QLatin1String("ORA-30683")) || error.contains(QLatin1String("ORA-30699")))
        return tr("The database server could not reach TOra at %1 port %2.\n%3\nOtherwise a firewall on the way is blocking it, or that is "
                  "not an address the server can reach: Test Debugging sets another.")
            .arg(host)
            .arg(port)
            .arg(firewallHint());
    if (error.contains(QLatin1String("ORA-01031")))
        return tr("The login needs the privilege DEBUG CONNECT SESSION. A DBA gives it with: GRANT DEBUG CONNECT SESSION TO <user>");
    if (error.contains(QLatin1String("DBMS_DEBUG_JDWP")) && (error.contains(QLatin1String("PLS-00201")) || error.contains(QLatin1String("ORA-06550"))))
        return tr("SYS.DBMS_DEBUG_JDWP cannot be used by this login.");
    return QString();
}

QString toDebugEngineJdwp::aclStatement(const QString &host, const QString &user)
{
    auto quoted = [](QString text) { return QLatin1Char('\'') + text.replace(QLatin1Char('\''), QLatin1String("''")) + QLatin1Char('\''); };
    return QStringLiteral("BEGIN\n"
                          "  DBMS_NETWORK_ACL_ADMIN.APPEND_HOST_ACE(\n"
                          "    host => %1,\n"
                          "    ace  => XS$ACE_TYPE(privilege_list => XS$NAME_LIST('jdwp'),\n"
                          "                        principal_name => %2,\n"
                          "                        principal_type => XS_ACL.PTYPE_DB));\n"
                          "END;\n"
                          "/")
        .arg(quoted(host), quoted(user));
}

toDebugEngineJdwp::~toDebugEngineJdwp()
{
    // A target thread that is still there must not call into this object
    QMutexLocker locker(&m_target->lock);
    m_target->engine = nullptr;
    m_target->stopped = true;
    m_target->wake.wakeAll();
}

QString toDebugEngineJdwp::name() const
{
    return QStringLiteral("DBMS_DEBUG_JDWP");
}

void toDebugEngineJdwp::start(const toDebugCall &call, const QList<toDebugBreakpoint> &breakpoints)
{
    TODEBUGLOG(Controller, QStringLiteral("-> start run %1, %2 breakpoint(s)").arg(run()).arg(breakpoints.size()));
    m_call = call;
    m_active = m_reported = m_halted = m_setUp = m_pausing = m_taking = false;
    m_suspended = 0;
    m_seeking = 0;
    m_threadId = 0;
    m_ignored = QSet<int>(call.ignoredErrors.cbegin(), call.ignoredErrors.cend());
    m_onExceptions = call.breakOnExceptions;
    m_raised.clear();
    m_caughtAt = 0;
    m_passed = 0;
    m_events.clear();
    m_classes.clear();
    m_bySignature.clear();
    m_fields.clear();
    m_values.clear();
    m_breakpoints.clear();
    for (const toDebugBreakpoint &breakpoint : breakpoints)
    {
        m_breakpoints.insert(breakpoint.id, breakpoint);
        m_onExceptions = m_onExceptions || (breakpoint.error > 0 && breakpoint.enabled);
    }
    m_requests.clear();
    m_hits.clear();
    m_stepRequest = m_runToRequest = 0;
    m_runToLine = 0;
    m_frames.clear();
    m_places.clear();
    dropWire();

    if (m_thread && !m_thread->wait(2000))
    {
        toDebugOutcome outcome;
        outcome.kind = toDebugOutcome::EngineLost;
        outcome.error = tr("The debugged session is still busy with the last run.");
        report(outcome, {});
        return;
    }
    delete m_thread;

    {
        QMutexLocker locker(&m_target->lock);
        m_target->run = run();
        m_target->phase = Target::Preparing;
        m_target->go = false;
        m_target->host.clear();
        m_target->port = 0;
        m_target->stopped = stopRequested();
        m_target->failure.clear();
        m_target->failureHint.clear();
    }
    m_active = true;
    m_thread = QThread::create([target = m_target, call]() { runTarget(target, call); });
    m_thread->start();
}

void toDebugEngineJdwp::targetReady(const QString &clientAddress)
{
    // The target's session is there: listen, and tell it where
    if (!m_active || m_reported)
        return;
    QString host = m_callback.host.trimmed();
    if (host.isEmpty())
        host = clientAddress.trimmed();
    if (host.isEmpty())
        host = QStringLiteral("127.0.0.1");  // a session without a network address is on this machine

    // On the address the database is to call if it is one of this
    // machine's, and not on every interface; an address of a router or a
    // VPN in between is not, and then there is no telling which it comes in on
    QHostAddress on(QHostAddress::Any);
    const QHostAddress given(host);
    if (!given.isNull() && (given.isLoopback() || QNetworkInterface::allAddresses().contains(given)))
        on = given;

    m_wire = new toDebugJdwpConnection(this);
    connect(m_wire, &toDebugJdwpConnection::opened, this, &toDebugEngineJdwp::wireOpened);
    connect(m_wire, &toDebugJdwpConnection::event, this, &toDebugEngineJdwp::wireEvent);
    connect(m_wire, &toDebugJdwpConnection::closed, this, &toDebugEngineJdwp::wireClosed);
    QMutexLocker locker(&m_target->lock);
    if (!m_wire->listen(on, m_callback.firstPort, m_callback.lastPort))
    {
        m_target->failure = m_wire->errorString();
        m_target->failureHint = tr("The port the database is to connect to is set in Preferences, PL/SQL Debugger.");
        m_target->wake.wakeAll();
        return;
    }
    m_target->host = host;
    m_target->port = m_wire->port();
    m_target->go = true;
    m_target->wake.wakeAll();
    locker.unlock();
    TODEBUGLOG(Controller, QStringLiteral("<- started; the database is to call %1 port %2").arg(host).arg(m_wire->port()));
    emit started(run());
}

void toDebugEngineJdwp::interruptTarget()
{
    // Any thread
    QMutexLocker locker(&m_target->lock);
    m_target->stopped = true;
    m_target->breakTarget();
    m_target->wake.wakeAll();
}

void toDebugEngineJdwp::abandonTarget()
{
    // Any thread
    QMutexLocker locker(&m_target->lock);
    m_target->engine = nullptr;
    m_target->stopped = true;
    m_target->breakTarget();
    m_target->wake.wakeAll();
}

void toDebugEngineJdwp::dropWire()
{
    if (!m_wire)
        return;
    toDebugJdwpConnection *wire = m_wire;
    m_wire = nullptr;
    wire->disconnect(this);
    wire->close();
    wire->deleteLater();
}

void toDebugEngineJdwp::report(const toDebugOutcome &outcome, const QStringList &lines)
{
    if (m_reported)
        return;
    m_reported = true;
    m_active = m_halted = m_pausing = false;
    m_frames.clear();
    m_places.clear();
    if (m_sqlTimer)
        m_sqlTimer->stop();
    TODEBUGLOG(Controller, QStringLiteral("<- finished, outcome %1%2")
                               .arg(int(outcome.kind))
                               .arg(outcome.error.isEmpty() ? QString() : QStringLiteral(": ") + toDebugLog::cut(outcome.error)));
    if (!lines.isEmpty())
        emit output(run(), lines);
    emit finished(run(), outcome);
}

void toDebugEngineJdwp::finishRun(const toDebugOutcome &outcome, const QStringList &lines)
{
    // The target's end, posted from its thread. The database has closed
    // the debug connection, or never made it.
    if (m_passed)
        TODEBUGLOG(Controller, QStringLiteral("%1 exception(s) went on without a halt").arg(m_passed));
    m_raised.clear();
    dropWire();
    report(outcome, lines);
}

// ---- The debug connection ----

void toDebugEngineJdwp::wireOpened()
{
    // The id sizes first: the VMStart that is there already is read with them
    m_wire->send(Cmd::IDSizes, QByteArray(), [this, wire = QPointer<toDebugJdwpConnection>(m_wire)](const toDebugJdwpConnection::Answer &answer) {
        if (!wire || wire != m_wire)
            return;
        IdSizes sizes;
        if (!answer.ok() || !parseIdSizes(answer.data, &sizes))
        {
            if (!answer.lost)
                m_wire->close(tr("The database did not say how it numbers things (IDSizes)."));
            return;
        }
        TODEBUGLOG(Controller, QStringLiteral("id sizes: field %1 method %2 object %3 type %4 frame %5")
                                   .arg(sizes.field)
                                   .arg(sizes.method)
                                   .arg(sizes.object)
                                   .arg(sizes.referenceType)
                                   .arg(sizes.frame));
        m_wire->setSizes(sizes);
    });
}

void toDebugEngineJdwp::wireClosed(const QString &why)
{
    TODEBUGLOG(Controller, QStringLiteral("the debug connection is closed: %1").arg(why));
    // The target's call ends by itself now, and reports; a halt is over
    m_halted = m_pausing = false;
    m_suspended = 0;
    m_frames.clear();
    m_places.clear();
    if (m_sqlTimer)
        m_sqlTimer->stop();
}

void toDebugEngineJdwp::wireEvent(const Composite &composite, bool whole)
{
    // Kept and taken one after the other: taking one asks and waits, and
    // the next may come meanwhile
    m_events.append({composite, whole});
    takeEvents();
}

void toDebugEngineJdwp::takeEvents()
{
    if (m_taking)
        return;
    m_taking = true;
    while (!m_events.isEmpty())
    {
        const QPair<Composite, bool> next = m_events.takeFirst();
        take(next.first, next.second);
    }
    m_taking = false;
}

bool toDebugEngineJdwp::ask(Command command, const QByteArray &data, QByteArray *reply, quint16 *error)
{
    if (error)
        *error = 0;
    if (!m_wire || m_wire->state() != toDebugJdwpConnection::Open)
        return false;
    struct Got
    {
        bool done = false;
        toDebugJdwpConnection::Answer answer;
    };
    const auto got = std::make_shared<Got>();
    const QPointer<toDebugJdwpConnection> wire(m_wire);
    wire->send(command, data, [got](const toDebugJdwpConnection::Answer &answer) {
        got->answer = answer;
        got->done = true;
    });
    QDeadlineTimer deadline(AskMs);
    while (!got->done && wire && !deadline.hasExpired())
        if (!wire->pump(int(std::min<qint64>(250, deadline.remainingTime()))))
            break;
    if (!got->done)
    {
        if (wire && wire->state() == toDebugJdwpConnection::Open)
        {
            TODEBUGLOG(Controller, QStringLiteral("no answer to %1 in %2 s").arg(commandName(command)).arg(AskMs / 1000));
            wire->close(tr("The database did not answer the debugger (%1).").arg(commandName(command)));
        }
        return false;
    }
    if (got->answer.lost)
        return false;
    if (got->answer.error)
    {
        if (error)
            *error = got->answer.error;
        return false;
    }
    if (reply)
        *reply = got->answer.data;
    return true;
}

void toDebugEngineJdwp::resumeVm()
{
    // As many as it was suspended: the counts add up in the VM
    while (m_suspended > 0)
    {
        --m_suspended;
        if (m_wire)
            m_wire->send(Cmd::Resume);
    }
}

void toDebugEngineJdwp::clearRequest(EventKind kind, qint32 request)
{
    if (request && m_wire)
        m_wire->send(Cmd::EventClear, requestEventClear(m_wire->sizes(), kind, request));
}

// ---- Classes ----

toDebugEngineJdwp::Class *toDebugEngineJdwp::known(quint64 id, quint8 tag, const QString &signature)
{
    auto found = m_classes.find(id);
    if (found == m_classes.end())
    {
        Class made;
        made.id = id;
        made.tag = tag;
        made.signature = signature;
        made.unit = unitOf(signature);
        // Only units are asked for methods and lines: asking them of a
        // value's class has ended the database session (ORA-03114)
        if (tag == 1 && !made.unit.name.isEmpty())
            made.kind = made.unit.type.isEmpty() ? Class::Block : Class::Unit;
        found = m_classes.insert(id, made);
        m_bySignature.insert(signature, id);
    }
    return &*found;
}

toDebugEngineJdwp::Class *toDebugEngineJdwp::classOf(quint64 id)
{
    auto found = m_classes.find(id);
    if (found != m_classes.end())
        return &*found;
    QByteArray reply;
    QString signature;
    if (!ask(Cmd::RefSignature, requestOfType(m_wire->sizes(), id), &reply) || !parseString(reply, &signature))
        return nullptr;
    // Its tag is not told here; a unit is a class, and what is not a unit is not asked more
    return known(id, 1, signature);
}

bool toDebugEngineJdwp::inspect(Class *of)
{
    if (of->inspected)
        return true;
    if (of->kind == Class::Data)
        return false;
    QByteArray reply;
    QList<MethodInfo> methods;
    if (!ask(Cmd::RefMethods, requestOfType(m_wire->sizes(), of->id), &reply) || !parseMethods(reply, m_wire->sizes(), &methods))
        return false;
    for (const MethodInfo &info : std::as_const(methods))
    {
        Method method;
        method.id = info.id;
        method.name = info.name;
        of->methods.append(method);
    }
    of->inspected = true;
    return true;
}

bool toDebugEngineJdwp::readLines(Class *of, Method *method)
{
    // One question a routine, asked when its lines are first needed: a
    // large package has hundreds
    if (method->linesRead)
        return true;
    QByteArray reply;
    quint16 error = 0;
    if (ask(Cmd::MethodLineTable, requestOfMethod(m_wire->sizes(), of->id, method->id), &reply, &error))
    {
        if (!parseLineTable(reply, &method->lines))
            TODEBUGLOG(Controller, QStringLiteral("the lines of %1.%2 cannot be read").arg(of->unit.text(), method->name));
    }
    else if (!error)
        return false;  // the connection is gone
    // An error: no lines (wrapped, or compiled without debug information)
    method->linesRead = true;
    return true;
}

toDebugEngineJdwp::Method *toDebugEngineJdwp::methodOf(Class *of, quint64 id)
{
    if (!of || !inspect(of))
        return nullptr;
    for (Method &method : of->methods)
        if (method.id == id)
            return readLines(of, &method) ? &method : nullptr;
    return nullptr;
}

toDebugEngineJdwp::Class *toDebugEngineJdwp::loaded(const toDebugUnit &unit)
{
    Class *any = nullptr;
    for (Class &one : m_classes)
    {
        if (one.kind != Class::Unit || one.unit.owner != unit.owner || one.unit.name != unit.name)
            continue;
        if (one.unit.type == unit.type)
            return &one;
        // A unit named without its type: the body before the specification
        if (unit.type.isEmpty() && (!any || one.unit.type.endsWith(QLatin1String("BODY"))))
            any = &one;
    }
    return any;
}

// ---- Breakpoints ----

qint32 toDebugEngineJdwp::place(Class *unit, int wanted, int *line, QString *why)
{
    if (!inspect(unit))
    {
        *why = tr("The lines of %1 cannot be read.").arg(unit->unit.text());
        return 0;
    }
    for (Method &method : unit->methods)
        if (!readLines(unit, &method))
        {
            *why = tr("The debug connection is gone.");
            return 0;
        }
    // The line itself, else the next one that has code, as the database's
    // other debugger does
    const Method *in = nullptr;
    quint64 index = 0;
    int best = 0;
    for (const Method &method : std::as_const(unit->methods))
        for (const LineTable::Line &entry : method.lines.lines)
            if (entry.line >= wanted && (best == 0 || entry.line < best))
            {
                best = entry.line;
                index = entry.codeIndex;
                in = &method;
            }
    if (!in)
    {
        bool lines = false;
        for (const Method &method : std::as_const(unit->methods))
            lines = lines || !method.lines.lines.isEmpty();
        *why = lines ? tr("There is no code at line %1 or after it.").arg(wanted)
                     : tr("%1 is compiled without debug information.").arg(unit->unit.text());
        return 0;
    }
    Location location;
    location.typeTag = unit->tag;
    location.classId = unit->id;
    location.methodId = in->id;
    location.index = index;
    QByteArray reply;
    quint16 error = 0;
    qint32 request = 0;
    if (!ask(Cmd::EventSet, requestEventSet(m_wire->sizes(), Breakpoint, SuspendAll, {Modifier::at(location)}), &reply, &error)
        || !parseInt(reply, &request) || request == 0)
    {
        *why = error ? tr("The database refused the breakpoint (%1).").arg(errorName(error)) : tr("The debug connection is gone.");
        return 0;
    }
    *line = best;
    return request;
}

void toDebugEngineJdwp::unplace(int id)
{
    if (m_requests.contains(id))
        clearRequest(Breakpoint, m_requests.take(id));
}

void toDebugEngineJdwp::placeIn(Class *unit)
{
    for (const toDebugBreakpoint &breakpoint : std::as_const(m_breakpoints))
    {
        if (!breakpoint.enabled || breakpoint.error > 0 || m_requests.contains(breakpoint.id) || loaded(breakpoint.unit) != unit)
            continue;
        QString why;
        int line = breakpoint.line;
        const qint32 request = place(unit, breakpoint.line, &line, &why);
        if (request)
        {
            m_requests.insert(breakpoint.id, request);
            TODEBUGLOG(Controller, QStringLiteral("<- breakpoint %1 set as request %2 at line %3").arg(breakpoint.id).arg(request).arg(line));
            emit breakpointSet(run(), breakpoint.id, line);
        }
        else
        {
            TODEBUGLOG(Controller, QStringLiteral("<- breakpoint %1 failed: %2").arg(breakpoint.id).arg(why));
            emit breakpointFailed(run(), breakpoint.id, why);
        }
    }
    if (m_runToLine && !m_runToRequest && loaded(m_runToUnit) == unit)
    {
        QString why;
        int line = 0;
        m_runToRequest = place(unit, m_runToLine, &line, &why);
        m_runToLine = 0;
    }
}

void toDebugEngineJdwp::setBreakpoint(const toDebugBreakpoint &breakpoint)
{
    TODEBUGLOG(Controller, QStringLiteral("-> breakpoint %1 at %2:%3").arg(breakpoint.id).arg(breakpoint.unit.text()).arg(breakpoint.line));
    m_breakpoints.insert(breakpoint.id, breakpoint);
    m_hits.remove(breakpoint.id);
    if (!m_halted)
        return;  // set when the next run starts
    unplace(breakpoint.id);
    if (breakpoint.error > 0)
    {
        if (breakpoint.enabled && !m_onExceptions)
        {
            QByteArray reply;
            m_onExceptions = ask(Cmd::EventSet, requestEventSet(m_wire->sizes(), Exception, SuspendAll, {Modifier::exceptions(0, true, true)}), &reply);
        }
        emit breakpointSet(run(), breakpoint.id, 0);
        return;
    }
    if (!breakpoint.enabled)
    {
        emit breakpointSet(run(), breakpoint.id, breakpoint.line);
        return;
    }
    if (Class *unit = loaded(breakpoint.unit))
        placeIn(unit);
    else
        emit breakpointSet(run(), breakpoint.id, breakpoint.line);  // placed when the unit is loaded
}

void toDebugEngineJdwp::clearBreakpoint(int id)
{
    TODEBUGLOG(Controller, QStringLiteral("-> clear breakpoint %1").arg(id));
    m_breakpoints.remove(id);
    m_hits.remove(id);
    if (m_halted)
        unplace(id);
    else
        m_requests.remove(id);  // the request goes with the run's connection
}

// ---- Events ----

void toDebugEngineJdwp::setUp()
{
    m_setUp = true;
    QByteArray reply;
    VersionInfo version;
    if (ask(Cmd::Version, QByteArray(), &reply) && parseVersion(reply, &version))
        TODEBUGLOG(Controller, QStringLiteral("the VM is %1, JDWP %2.%3").arg(toDebugLog::cut(version.description)).arg(version.jdwpMajor).arg(version.jdwpMinor));
    // Every unit as it is loaded, to set its breakpoints before it runs
    if (!ask(Cmd::EventSet, requestEventSet(m_wire->sizes(), ClassPrepare, SuspendAll, {}), &reply))
        TODEBUGLOG(Controller, QStringLiteral("no class prepare events: breakpoints work in units that are loaded already only"));
    if (m_onExceptions && !ask(Cmd::EventSet, requestEventSet(m_wire->sizes(), Exception, SuspendAll, {Modifier::exceptions(0, true, true)}), &reply))
    {
        TODEBUGLOG(Controller, QStringLiteral("no exception events"));
        m_onExceptions = false;
    }
    QList<ClassInfo> classes;
    if (ask(Cmd::AllClasses, QByteArray(), &reply) && parseAllClasses(reply, m_wire->sizes(), &classes))
    {
        TODEBUGLOG(Controller, QStringLiteral("%1 classes are loaded").arg(classes.size()));
        QList<quint64> units;
        for (const ClassInfo &info : std::as_const(classes))
            if (known(info.typeId, info.typeTag, info.signature)->kind == Class::Unit)
                units.append(info.typeId);
        for (quint64 id : std::as_const(units))
            placeIn(&m_classes[id]);
    }
}

void toDebugEngineJdwp::take(const Composite &composite, bool whole)
{
    if (!m_wire || !m_active)
        return;
    if (composite.suspendPolicy != SuspendNone)
        ++m_suspended;
    if (!whole)
        TODEBUGLOG(Controller, QStringLiteral("an event could not be read to its end: the run goes on"));

    bool wanted = false;
    toDebugStop stop;
    for (const Event &event : composite.events)
    {
        switch (event.kind)
        {
        case VMStart:
            m_threadId = event.thread;
            setUp();
            break;
        case ClassPrepare:
        {
            Class *prepared = known(event.prepared.typeId, event.prepared.typeTag, event.prepared.signature);
            if (prepared->kind == Class::Unit)
                placeIn(prepared);
            break;
        }
        case Breakpoint:
        {
            if (m_threadId == 0)
                m_threadId = event.thread;
            if (event.requestId == m_runToRequest)
            {
                clearRequest(Breakpoint, m_runToRequest);
                m_runToRequest = 0;
                wanted = true;
                stop.reason = toDebugStop::Step;
                break;
            }
            const int id = m_requests.key(event.requestId, 0);
            if (!id)
                break;  // one that was cleared while this was on its way
            const toDebugBreakpoint breakpoint = m_breakpoints.value(id);
            const int hits = ++m_hits[id];
            if (breakpoint.hitCount > 0 && hits != breakpoint.hitCount)
                break;
            wanted = true;
            stop.reason = toDebugStop::Breakpoint;
            stop.breakpoint = id;
            break;
        }
        case SingleStep:
            if (event.requestId == m_stepRequest)
            {
                clearRequest(SingleStep, m_stepRequest);
                m_stepRequest = 0;
            }
            if (!wanted)
            {
                wanted = true;
                stop.reason = toDebugStop::Step;
            }
            break;
        case Exception:
        {
            // Not one in TOra's own block around the call, nor the cancel of a Stop
            Class *at = classOf(event.location.classId);
            int error = 0;
            QString name;
            QByteArray reply;
            TypedId type;
            if (ask(Cmd::ObjReferenceType, requestOfObject(m_wire->sizes(), event.exception.bits), &reply)
                && parseTypedId(reply, m_wire->sizes(), &type))
                if (Class *raised = classOf(type.typeId))
                {
                    error = errorOf(raised->signature);
                    name = raised->signature;
                }
            const bool ours = !at || at->kind != Class::Unit || error == 1013;
            int onError = 0;
            for (const toDebugBreakpoint &breakpoint : std::as_const(m_breakpoints))
                if (breakpoint.error > 0 && breakpoint.error == error && breakpoint.enabled)
                    onError = breakpoint.id;
            if (ours || (!onError && (!m_call.breakOnExceptions || m_ignored.contains(error))))
            {
                if (!ours)
                    ++m_passed;
                break;
            }
            wanted = true;
            stop.reason = toDebugStop::Exception;
            stop.breakpoint = onError;
            // The number names it for the handler's line and the controls;
            // the halt shows the message the database made for it as well
            m_raised = error ? errorText(error)
                       : name == QLatin1String("L$Oracle/Builtin/EXCEPTION_USER;") ? tr("User-defined exception") : name;
            const QString message = error ? messageOf(event.exception.bits) : QString();
            stop.exception = message.startsWith(m_raised) ? message : m_raised;
            m_caughtAt = 0;
            if (event.caught())
                if (Class *handler = classOf(event.catchLocation.classId); handler && handler->kind == Class::Unit)
                {
                    m_caughtIn = handler->unit;
                    m_caughtAt = int(event.catchLocation.index);
                }
            break;
        }
        case VMDeath:
            TODEBUGLOG(Controller, QStringLiteral("the VM is done"));
            break;
        default:
            break;
        }
        if (!m_wire)
            return;
    }

    // While a Stop is under way nothing halts: the canceled call unwinds
    if (wanted && !stopRequested() && m_suspended > 0)
        halt(stop);
    else if (!m_halted)
        resumeVm();
}

void toDebugEngineJdwp::halt(toDebugStop stop)
{
    QString why;
    m_frames.clear();
    m_places.clear();
    m_values.clear();
    if (!readFrames(&why))
    {
        TODEBUGLOG(Controller, QStringLiteral("stack not read: %1").arg(why));
        resumeVm();
        return;
    }
    if (m_frames.isEmpty() || m_frames.first().unit.name.isEmpty())
    {
        // In TOra's own block around the call. A step out of the routine
        // ends there and the run goes on; a pause that caught the code
        // there steps on to the next line of a unit, for a while.
        m_frames.clear();
        m_places.clear();
        const bool seek = (stop.reason == toDebugStop::Pause || m_seeking > 0) && m_seeking < MostSeeking;
        QByteArray reply;
        qint32 id = 0;
        if (seek && ask(Cmd::EventSet, requestEventSet(m_wire->sizes(), SingleStep, SuspendAll, {Modifier::step(m_threadId, StepLine, StepInto)}), &reply)
            && parseInt(reply, &id))
        {
            ++m_seeking;
            m_stepRequest = id;
            TODEBUGLOG(Controller, QStringLiteral("paused outside of any unit: steps on to the next line of one (%1)").arg(m_seeking));
        }
        else
        {
            m_seeking = 0;
            TODEBUGLOG(Controller, QStringLiteral("halted outside of any unit: goes on"));
        }
        resumeVm();
        return;
    }
    if (m_seeking > 0)
    {
        m_seeking = 0;
        stop.reason = toDebugStop::Pause;
    }
    m_halted = true;
    m_pausing = false;
    if (m_sqlTimer)
        m_sqlTimer->stop();
    stop.unit = m_frames.first().unit;
    stop.line = m_frames.first().line;
    stop.frames = int(m_frames.size());
    TODEBUGLOG(Controller, QStringLiteral("<- halted at %1 %2:%3, reason %4").arg(stop.unit.type, stop.unit.text()).arg(stop.line).arg(int(stop.reason)));
    emit stopped(run(), stop);
}

bool toDebugEngineJdwp::readFrames(QString *why)
{
    QByteArray reply;
    QList<Frame> frames;
    quint16 error = 0;
    if (!ask(Cmd::ThreadFrames, requestFrames(m_wire->sizes(), m_threadId, 0, -1), &reply, &error) || !parseFrames(reply, m_wire->sizes(), &frames))
    {
        *why = error ? errorName(error) : tr("no answer");
        return false;
    }
    for (const Frame &frame : std::as_const(frames))
    {
        Class *in = classOf(frame.location.classId);
        if (!m_wire)
        {
            *why = tr("the debug connection is gone");
            return false;
        }
        if (!in || in->kind == Class::Data)
        {
            TODEBUGLOG(Controller, QStringLiteral("frame left out: %1").arg(placeText(frame.location)));
            continue;
        }
        toDebugFrame shown;
        shown.index = int(m_frames.size());
        // An anonymous block (the call itself) has no name, as with the other engine
        if (in->kind == Class::Unit)
            shown.unit = in->unit;
        shown.line = int(frame.location.index);
        if (const Method *method = methodOf(in, frame.location.methodId))
        {
            // The code that sets up a package the first time a session uses
            // it (the database calls it <clinit>): said, so that a halt on
            // the package's own lines is not taken for a wrong place
            if (in->kind == Class::Unit)
                shown.routine = method->name == QLatin1String("<clinit>") ? tr("%1 (initialization)").arg(in->unit.name) : method->name;
            shown.hasSource = !method->lines.lines.isEmpty();
        }
        m_frames.append(shown);
        Place place;
        place.frame = frame.id;
        place.location = frame.location;
        m_places.append(place);
    }
    return true;
}

// ---- Commands ----

void toDebugEngineJdwp::resume()
{
    TODEBUGLOG(Controller, QStringLiteral("-> resume"));
    if (!m_halted)
        return;
    m_halted = false;
    m_frames.clear();
    m_places.clear();
    m_values.clear();
    if (!m_raised.isEmpty() && m_caughtAt)
        emit handled(run(), m_raised, m_caughtIn, m_caughtAt);
    m_raised.clear();
    m_caughtAt = 0;
    resumeVm();
}

void toDebugEngineJdwp::step(qint32 depth, const QString &request)
{
    TODEBUGLOG(Controller, QStringLiteral("-> %1").arg(request));
    if (!m_halted)
        return;
    QByteArray reply;
    quint16 error = 0;
    qint32 id = 0;
    if (!ask(Cmd::EventSet, requestEventSet(m_wire->sizes(), SingleStep, SuspendAll, {Modifier::step(m_threadId, StepLine, depth)}), &reply, &error)
        || !parseInt(reply, &id))
    {
        emit requestFailed(run(), request, error ? tr("The database refused the step (%1).").arg(errorName(error)) : tr("The debug connection is gone."));
        return;
    }
    m_stepRequest = id;
    resume();
}

void toDebugEngineJdwp::stepInto()
{
    step(StepInto, QStringLiteral("step into"));
}

void toDebugEngineJdwp::stepOver()
{
    step(StepOver, QStringLiteral("step over"));
}

void toDebugEngineJdwp::stepOut()
{
    step(StepOut, QStringLiteral("step out"));
}

void toDebugEngineJdwp::runTo(const toDebugUnit &unit, int line)
{
    TODEBUGLOG(Controller, QStringLiteral("-> run to %1:%2").arg(unit.text()).arg(line));
    if (!m_halted)
        return;
    if (m_runToRequest)
        clearRequest(Breakpoint, m_runToRequest);
    m_runToRequest = 0;
    m_runToLine = 0;
    if (Class *in = loaded(unit))
    {
        QString why;
        int at = 0;
        m_runToRequest = place(in, line, &at, &why);
        if (!m_runToRequest)
        {
            emit requestFailed(run(), QStringLiteral("run to"), why);
            return;
        }
    }
    else
    {
        // Set when the unit is loaded
        m_runToUnit = unit;
        m_runToLine = line;
    }
    resume();
}

void toDebugEngineJdwp::pause()
{
    TODEBUGLOG(Controller, QStringLiteral("-> pause"));
    if (!m_active || m_halted || m_pausing || !m_wire || !m_setUp)
        return;
    m_pausing = true;
    if (!m_sqlTimer)
    {
        m_sqlTimer = new QTimer(this);
        m_sqlTimer->setSingleShot(true);
        connect(m_sqlTimer, &QTimer::timeout, this, [this]() {
            // The answer comes when the statement the target is in returns
            if (m_pausing && m_active)
                emit runningSql(run(), QString());
        });
    }
    m_sqlTimer->start(SqlSaidMs);
    m_wire->send(Cmd::Suspend, QByteArray(), [this, wire = QPointer<toDebugJdwpConnection>(m_wire)](const toDebugJdwpConnection::Answer &answer) {
        if (!wire || wire != m_wire)
            return;
        if (m_sqlTimer)
            m_sqlTimer->stop();
        const bool was = m_pausing;
        m_pausing = false;
        if (!answer.ok())
            return;
        ++m_suspended;
        if (m_halted)
            return;  // an event halted it first; the count is kept for the resume
        if (!was || !m_active || stopRequested())
        {
            resumeVm();
            return;
        }
        toDebugStop stop;
        stop.reason = toDebugStop::Pause;
        halt(stop);
    });
}

void toDebugEngineJdwp::stop()
{
    TODEBUGLOG(Controller, QStringLiteral("-> stop"));
    interruptTarget();
    if (m_halted)
    {
        // The break takes effect when the VM runs again
        m_halted = false;
        m_frames.clear();
        m_places.clear();
    }
    m_raised.clear();
    if (m_active && !m_reported)
    {
        resumeVm();
        return;  // the target's call ends, and reports
    }
    if ((!m_thread || m_thread->isFinished()) && !m_reported)
    {
        // Nothing runs that could report
        QMutexLocker locker(&m_target->lock);
        if (m_target->phase == Target::Done || m_target->phase == Target::Idle)
        {
            locker.unlock();
            toDebugOutcome outcome;
            outcome.kind = toDebugOutcome::Stopped;
            QMetaObject::invokeMethod(
                this,
                [this, of = run(), outcome]() {
                    if (run() == of)
                        report(outcome, {});
                },
                Qt::QueuedConnection);
        }
    }
}

// ---- Reading ----

void toDebugEngineJdwp::requestStack()
{
    if (!m_halted)
    {
        emit requestFailed(run(), QStringLiteral("stack"), tr("The target is not halted."));
        return;
    }
    emit stack(run(), m_frames);
}

// The most elements of a collection shown
static const int MostElements = 500;

static QString lastName(const QString &signature)
{
    QString name = signature;
    if (name.endsWith(QLatin1Char(';')))
        name.chop(1);
    return name.mid(name.lastIndexOf(QLatin1Char('/')) + 1);
}

const QList<FieldInfo> *toDebugEngineJdwp::fieldsOf(Class *of)
{
    auto found = m_fields.find(of->id);
    if (found == m_fields.end())
    {
        QByteArray reply;
        QList<FieldInfo> fields;
        if (!ask(Cmd::RefFields, requestOfType(m_wire->sizes(), of->id), &reply) || !parseFields(reply, m_wire->sizes(), &fields))
            return nullptr;
        found = m_fields.insert(of->id, fields);
    }
    return &*found;
}

QString toDebugEngineJdwp::messageOf(quint64 exception)
{
    // On 26ai, Oracle exceptions inherit SQLERRM from a common base.
    // User-defined exceptions without a number lack this field.
    const auto found = m_bySignature.constFind(QStringLiteral("L$Oracle/Builtin/EXCEPTION_ORA;"));
    if (found == m_bySignature.constEnd())
        return QString();
    const QList<FieldInfo> *fields = fieldsOf(&m_classes[*found]);
    if (!fields)
        return QString();
    for (const FieldInfo &field : *fields)
    {
        if (field.isStatic() || field.name != QLatin1String("_sqlerrm"))
            continue;
        QByteArray reply;
        QList<Value> values;
        if (!ask(Cmd::ObjGetValues, requestObjectValues(m_wire->sizes(), exception, {field.id}), &reply) || !parseValues(reply, m_wire->sizes(), &values)
            || values.size() != 1)
            return QString();
        bool isNull = false, ok = true;
        QString text = textOf(values.first(), &isNull, &ok).trimmed();
        if (!ok || isNull)
            return QString();
        if (text.endsWith(QLatin1Char(':')))
            text.chop(1);  // no text was given with the number
        return text;
    }
    return QString();
}

toDebugEngineJdwp::Class *toDebugEngineJdwp::classOfObject(quint64 object, const QString &declared)
{
    // A PL/SQL value is of its declared type, and the classes of the
    // built-in types are known from the start: one question less a value
    const auto found = m_bySignature.constFind(declared);
    if (found != m_bySignature.constEnd())
        return &m_classes[*found];
    QByteArray reply;
    TypedId type;
    if (!ask(Cmd::ObjReferenceType, requestOfObject(m_wire->sizes(), object), &reply) || !parseTypedId(reply, m_wire->sizes(), &type))
        return nullptr;
    return classOf(type.typeId);
}

bool toDebugEngineJdwp::statics(Class *of, const QString &prefix, QList<Named> *names)
{
    const QList<FieldInfo> *fields = fieldsOf(of);
    if (!fields)
        return false;
    QList<quint64> ids;
    QList<Named> found;
    for (const FieldInfo &field : *fields)
        if (field.isStatic() && !field.name.startsWith(QLatin1Char('_')))
        {
            ids.append(field.id);
            Named named;
            named.name = prefix + field.name;
            named.signature = field.signature;
            found.append(named);
        }
    if (ids.isEmpty())
        return true;
    QByteArray reply;
    QList<Value> values;
    if (!ask(Cmd::RefGetValues, requestStaticValues(m_wire->sizes(), of->id, ids), &reply) || !parseValues(reply, m_wire->sizes(), &values)
        || values.size() != found.size())
        return false;
    for (int i = 0; i < found.size(); ++i)
    {
        found[i].value = values.at(i);
        names->append(found.at(i));
    }
    return true;
}

bool toDebugEngineJdwp::members(quint64 object, Class *of, QList<Named> *names)
{
    const QList<FieldInfo> *fields = fieldsOf(of);
    if (!fields)
        return false;
    QList<quint64> ids;
    QList<Named> found;
    for (const FieldInfo &field : *fields)
        if (!field.isStatic())
        {
            ids.append(field.id);
            Named named;
            named.name = field.name;
            named.signature = field.signature;
            found.append(named);
        }
    if (ids.isEmpty())
        return true;
    QByteArray reply;
    QList<Value> values;
    if (!ask(Cmd::ObjGetValues, requestObjectValues(m_wire->sizes(), object, ids), &reply) || !parseValues(reply, m_wire->sizes(), &values)
        || values.size() != found.size())
        return false;
    for (int i = 0; i < found.size(); ++i)
    {
        found[i].value = values.at(i);
        names->append(found.at(i));
    }
    return true;
}

bool toDebugEngineJdwp::namesIn(int frame, QList<Named> *names, QString *why)
{
    if (!m_halted || frame < 0 || frame >= m_places.size())
    {
        *why = tr("The debugged code is not halted.");
        return false;
    }
    const Place place = m_places.at(frame);
    Class *in = classOf(place.location.classId);
    Method *method = methodOf(in, place.location.methodId);
    if (!method)
    {
        *why = tr("The routine of this frame cannot be read.");
        return false;
    }
    if (!method->variablesRead)
    {
        QByteArray reply;
        quint16 error = 0;
        if (ask(Cmd::MethodVariableTable, requestOfMethod(m_wire->sizes(), in->id, method->id), &reply, &error))
            parseVariableTable(reply, &method->variables);
        else if (!error)
        {
            *why = tr("The debug connection is gone.");
            return false;
        }
        method->variablesRead = true;
    }
    // Those alive at the line
    QList<SlotRequest> wanted;
    QList<Named> locals;
    for (const VariableTable::Slot &slot : std::as_const(method->variables.variables))
    {
        if (place.location.index < slot.codeIndex || place.location.index >= slot.codeIndex + slot.length)
            continue;
        if (slot.name.startsWith(QLatin1Char('_')))
            continue;  // the database's own, as a function's result to be
        SlotRequest request;
        request.slot = slot.slot;
        request.tag = 'L';
        wanted.append(request);
        Named named;
        named.name = slot.name;
        named.signature = slot.signature;
        locals.append(named);
    }
    if (!wanted.isEmpty())
    {
        QByteArray reply;
        quint16 error = 0;
        QList<Value> values;
        if (!ask(Cmd::FrameGetValues, requestFrameValues(m_wire->sizes(), m_threadId, place.frame, wanted), &reply, &error)
            || !parseValues(reply, m_wire->sizes(), &values) || values.size() != locals.size())
        {
            *why = error ? tr("The database does not give the variables of this frame (%1).").arg(errorName(error))
                         : tr("The variables of this frame cannot be read.");
            return false;
        }
        for (int i = 0; i < locals.size(); ++i)
            locals[i].value = values.at(i);
    }
    *names += locals;
    // A package's own variables, the body's before the specification's
    if (in->kind == Class::Unit && in->unit.type.startsWith(QLatin1String("PACKAGE")))
    {
        const QString prefix = in->unit.name + QLatin1Char('.');
        statics(in, prefix, names);
        if (in->unit.type == QLatin1String("PACKAGE BODY"))
            if (Class *specification = loaded({in->unit.owner, in->unit.name, QStringLiteral("PACKAGE")}))
                statics(specification, prefix, names);
    }
    return true;
}

QString toDebugEngineJdwp::textOf(const Value &value, bool *isNull, bool *ok)
{
    *isNull = false;
    *ok = true;
    if (!value.isObject())
        return value.tag == 'Z' ? (value.bits ? QStringLiteral("TRUE") : QStringLiteral("FALSE")) : QString::number(qint64(value.bits));
    if (value.bits == 0)
    {
        *isNull = true;
        return QString();
    }
    QByteArray reply;
    QString text;
    if (value.tag != 's' || !ask(Cmd::StringValue, requestOfObject(m_wire->sizes(), value.bits), &reply) || !parseString(reply, &text))
        *ok = false;
    return text;
}

toDebugValue toDebugEngineJdwp::show(const Named &named)
{
    toDebugValue value;
    value.name = named.name;
    value.type = lastName(named.signature);
    Held held;
    held.name = named.name;
    held.signature = named.signature;
    held.object = named.value.isObject() ? named.value.bits : 0;
    const auto keep = [&]() {
        m_values.append(held);
        value.id = m_values.size();
        return value;
    };
    if (!named.value.isObject())
    {
        // Not seen from a database; shown as it is
        bool isNull = false, ok = true;
        value.text = textOf(named.value, &isNull, &ok);
        return keep();
    }
    static const QString Builtin = QStringLiteral("L$Oracle/Builtin/");
    const bool scalarType = named.signature.startsWith(Builtin);
    if (held.object == 0)
    {
        value.isNull = true;
        value.changeable = false;  // there is no object to put a value in
        if (!scalarType)
            value.text = tr("null");
        return keep();
    }
    Class *of = classOfObject(held.object, named.signature);
    QList<Named> parts;
    if (!of || !members(held.object, of, &parts))
    {
        value.available = false;
        value.text = tr("It cannot be read.");
        return keep();
    }
    value.type = lastName(of->signature);
    const Named *content = nullptr;
    const Named *elements = nullptr;
    qint64 precision = 0, scale = 0, length = 0, lobLength = -1;
    for (const Named &part : std::as_const(parts))
    {
        if (part.name == QLatin1String("_length"))
            lobLength = qint64(part.value.bits);  // a LOB's, in characters for a CLOB
        if (part.name == QLatin1String("_value"))
            content = &part;
        else if (part.name == QLatin1String("_values"))
            elements = &part;
        else if (part.name == QLatin1String("_precision"))
            precision = qint32(part.value.bits);
        else if (part.name == QLatin1String("_scale"))
            scale = qint32(part.value.bits);
        else if (part.name == QLatin1String("_maxLength"))
            length = qint32(part.value.bits);
    }
    if (content)
    {
        bool ok = true;
        value.text = textOf(content->value, &value.isNull, &ok);
        if (!ok)
        {
            value.available = false;
            value.text = tr("It cannot be read.");
            return keep();
        }
        if (value.type == QLatin1String("BOOLEAN"))
            value.text = value.text.toUpper();
        if (precision > 0)
            value.type += scale ? QStringLiteral("(%1,%2)").arg(precision).arg(scale) : QStringLiteral("(%1)").arg(precision);
        else if (length > 0)
            value.type += QStringLiteral("(%1)").arg(length);
        value.changeable = true;
        if (lobLength >= 0)
        {
            // On 26ai, JDWP exposes only the first 127 CLOB characters. Further
            // reads are unavailable and ObjectReference.SetValues returns error
            // 111.
            value.changeable = false;
            if (lobLength > value.text.size() && value.type.contains(QLatin1String("CLOB")))
            {
                value.note = tr("The first %L1 of %L2 characters: the debugging interface of the database (JDWP) gives no more of a CLOB.")
                                 .arg(value.text.size()).arg(lobLength);
                value.type = tr("%1, %L2 characters").arg(value.type).arg(lobLength);
                value.text += QChar(0x2026);
            }
        }
        return keep();
    }
    if (elements)
    {
        qint32 count = 0;
        QByteArray reply;
        if (elements->value.bits == 0)
        {
            value.isNull = true;
            value.text = tr("null collection");
        }
        else if (ask(Cmd::ArrayLength, requestOfObject(m_wire->sizes(), elements->value.bits), &reply) && parseInt(reply, &count))
        {
            value.hasChildren = count > 0;
            value.text = tr("%n element(s)", nullptr, count);
        }
        else
        {
            value.hasChildren = true;
            value.text = tr("collection");
        }
        return keep();
    }
    value.hasChildren = !parts.isEmpty();
    value.text = tr("record");
    return keep();
}

void toDebugEngineJdwp::requestVariables(int frame)
{
    TODEBUGLOG(Controller, QStringLiteral("-> variables of frame %1").arg(frame));
    QList<Named> names;
    QString why;
    if (!namesIn(frame, &names, &why))
    {
        TODEBUGLOG(Controller, QStringLiteral("<- variables failed: %1").arg(why));
        emit requestFailed(run(), QStringLiteral("variables"), why);
        return;
    }
    QList<toDebugValue> values;
    for (const Named &named : std::as_const(names))
    {
        values.append(show(named));
        if (!m_wire || !m_halted)
        {
            emit requestFailed(run(), QStringLiteral("variables"), tr("The debug connection is gone."));
            return;
        }
    }
    TODEBUGLOG(Controller, QStringLiteral("<- variables, %1").arg(values.size()));
    emit variables(run(), frame, values);
}

void toDebugEngineJdwp::requestChildren(qint64 variable)
{
    TODEBUGLOG(Controller, QStringLiteral("-> children of %1").arg(variable));
    if (!m_halted || variable < 1 || variable > m_values.size())
    {
        emit requestFailed(run(), QStringLiteral("children"), tr("The value is gone: the code ran on since it was read."));
        return;
    }
    const Held parent = m_values.at(variable - 1);
    Class *of = parent.object ? classOfObject(parent.object, parent.signature) : nullptr;
    QList<Named> parts;
    if (!of || !members(parent.object, of, &parts))
    {
        emit requestFailed(run(), QStringLiteral("children"), tr("This value has no parts to show."));
        return;
    }
    QList<toDebugValue> values;
    const Named *elements = nullptr;
    for (const Named &part : std::as_const(parts))
        if (part.name == QLatin1String("_values"))
            elements = &part;
    if (!elements)
    {
        // A record: its fields
        for (const Named &part : std::as_const(parts))
            if (!part.name.startsWith(QLatin1Char('_')))
                values.append(show(part));
        if (values.isEmpty())
        {
            emit requestFailed(run(), QStringLiteral("children"), tr("This value has no parts to show."));
            return;
        }
        emit children(run(), variable, values);
        return;
    }
    // A collection: an array of elements, each a key and a value
    qint32 count = 0;
    QByteArray reply;
    QList<Value> list;
    if (elements->value.bits == 0 || !ask(Cmd::ArrayLength, requestOfObject(m_wire->sizes(), elements->value.bits), &reply) || !parseInt(reply, &count)
        || count < 0)
    {
        emit requestFailed(run(), QStringLiteral("children"), tr("The elements cannot be read."));
        return;
    }
    const qint32 shown = std::min(count, MostElements);
    if (shown > 0
        && (!ask(Cmd::ArrayGetValues, requestArrayValues(m_wire->sizes(), elements->value.bits, 0, shown), &reply)
            || !parseArrayValues(reply, m_wire->sizes(), &list)))
    {
        emit requestFailed(run(), QStringLiteral("children"), tr("The elements cannot be read."));
        return;
    }
    QString elementSignature = elements->signature;  // "[L...$element;"
    if (elementSignature.startsWith(QLatin1Char('[')))
        elementSignature.remove(0, 1);
    for (int i = 0; i < list.size(); ++i)
    {
        Named element;
        element.name = QStringLiteral("(%1)").arg(i + 1);
        element.signature = elementSignature;
        element.value = list.at(i);
        // An element with a key and a value is shown as the value, named by the key
        Class *type = element.value.isObject() && element.value.bits ? classOfObject(element.value.bits, elementSignature) : nullptr;
        QList<Named> inner;
        if (type && members(element.value.bits, type, &inner))
        {
            const Named *key = nullptr;
            const Named *content = nullptr;
            for (const Named &part : std::as_const(inner))
            {
                if (part.name == QLatin1String("_key"))
                    key = &part;
                else if (part.name == QLatin1String("_value"))
                    content = &part;
            }
            if (key && content)
            {
                Named keyed = *key;
                const toDebugValue shownKey = show(keyed);
                m_values.removeLast();  // the key itself is not a value to open
                element.name = QLatin1Char('(') + shownKey.text + QLatin1Char(')');
                element.signature = content->signature;
                element.value = content->value;
            }
        }
        values.append(show(element));
        if (!m_wire || !m_halted)
        {
            emit requestFailed(run(), QStringLiteral("children"), tr("The debug connection is gone."));
            return;
        }
    }
    if (count > list.size())
    {
        toDebugValue more;
        more.name = QStringLiteral("...");
        more.available = false;
        more.text = tr("%1 more elements not shown").arg(count - list.size());
        values.append(more);
    }
    emit children(run(), variable, values);
}

void toDebugEngineJdwp::evaluate(int frame, const QString &name)
{
    TODEBUGLOG(Controller, QStringLiteral("-> evaluate in frame %1").arg(frame));
    QList<Named> names;
    QString why;
    if (!namesIn(frame, &names, &why))
    {
        emit requestFailed(run(), QStringLiteral("evaluate"), why);
        return;
    }
    // The longest name that begins what was asked for; what is left names
    // fields of a record, one after the other. A package's variable is
    // known with and without the package's name.
    const QString asked = name.trimmed();
    const QStringList parts = asked.split(QLatin1Char('.'));
    const Named *found = nullptr;
    int used = 0;
    for (const Named &named : std::as_const(names))
    {
        const QStringList own = named.name.split(QLatin1Char('.'));
        for (int skip = 0; skip < own.size(); ++skip)
        {
            const QStringList tail = own.mid(skip);
            if (tail.size() > parts.size() || tail.size() <= used)
                continue;
            bool same = true;
            for (int i = 0; i < tail.size() && same; ++i)
                same = tail.at(i).compare(parts.at(i).trimmed(), Qt::CaseInsensitive) == 0;
            if (same)
            {
                found = &named;
                used = int(tail.size());
            }
        }
    }
    if (!found)
    {
        emit requestFailed(run(), QStringLiteral("evaluate"), tr("%1 is not a variable that can be read here.").arg(asked));
        return;
    }
    Named at = *found;
    for (int i = used; i < parts.size(); ++i)
    {
        Class *of = at.value.isObject() && at.value.bits ? classOfObject(at.value.bits, at.signature) : nullptr;
        QList<Named> inner;
        const Named *next = nullptr;
        if (of && members(at.value.bits, of, &inner))
            for (const Named &part : std::as_const(inner))
                if (!part.name.startsWith(QLatin1Char('_')) && part.name.compare(parts.at(i).trimmed(), Qt::CaseInsensitive) == 0)
                    next = &part;
        if (!next)
        {
            emit requestFailed(run(), QStringLiteral("evaluate"), tr("%1 has no field %2.").arg(parts.mid(0, i).join(QLatin1Char('.')), parts.at(i).trimmed()));
            return;
        }
        at = *next;
    }
    at.name = asked;
    emit evaluated(run(), frame, name, show(at));
}

void toDebugEngineJdwp::setValue(qint64 variable, const QString &text)
{
    TODEBUGLOG(Controller, QStringLiteral("-> set value of %1").arg(variable));
    if (!m_halted || variable < 1 || variable > m_values.size())
    {
        emit requestFailed(run(), QStringLiteral("set value"), tr("The value is gone: the code ran on since it was read."));
        return;
    }
    const Held which = m_values.at(variable - 1);
    Class *of = which.object ? classOfObject(which.object, which.signature) : nullptr;
    const QList<FieldInfo> *fields = of ? fieldsOf(of) : nullptr;
    quint64 content = 0;
    bool scalar = false;
    if (fields)
        for (const FieldInfo &field : *fields)
            if (!field.isStatic() && field.name == QLatin1String("_value"))
            {
                content = field.id;
                scalar = true;
            }
    if (!scalar)
    {
        emit requestFailed(run(), QStringLiteral("set value"), tr("Only a single value can be changed, not a record, a collection or a cursor."));
        return;
    }
    Value given;
    given.tag = 's';
    QByteArray reply;
    quint16 error = 0;
    if (!text.isNull())
    {
        if (!ask(Cmd::CreateString, requestCreateString(m_wire->sizes(), text), &reply, &error) || !parseObjectId(reply, m_wire->sizes(), &given.bits))
        {
            emit requestFailed(run(), QStringLiteral("set value"), error ? errorName(error) : tr("The debug connection is gone."));
            return;
        }
    }
    if (!ask(Cmd::ObjSetValues, requestObjectSetValue(m_wire->sizes(), which.object, content, given), &reply, &error))
    {
        emit requestFailed(run(), QStringLiteral("set value"),
                           error ? tr("The database did not take the value (%1).").arg(errorName(error)) : tr("The debug connection is gone."));
        return;
    }
    Named again;
    again.name = which.name;
    again.signature = which.signature;
    again.value.tag = 'L';
    again.value.bits = which.object;
    toDebugValue value = show(again);
    m_values.removeLast();  // it is the one it was
    value.id = variable;
    TODEBUGLOG(Controller, QStringLiteral("<- value set"));
    emit valueSet(run(), variable, value);
}

void toDebugEngineJdwp::endTransaction(bool commit)
{
    TODEBUGLOG(Controller, QStringLiteral("-> %1").arg(commit ? QStringLiteral("commit") : QStringLiteral("rollback")));
    QString error;
    QMutexLocker locker(&m_target->lock);
    if (m_target->phase != Target::Done && m_target->phase != Target::Idle)
        error = tr("The debugged session is busy.");
    else if (m_target->loan)
    {
        try
        {
            if (commit)
                (*m_target->loan)->commit();
            else
                (*m_target->loan)->rollback();
        }
        catch (const QString &failed)
        {
            error = failed;
        }
    }
    locker.unlock();
    emit transactionEnded(commit, error);
}

void toDebugEngineJdwp::shutdown()
{
    TODEBUGLOG(Controller, QStringLiteral("-> shutdown"));
    m_active = m_halted = false;
    interruptTarget();
    // The break ends the call once the VM runs; the target disconnects itself
    resumeVm();
    if (m_thread)
    {
        // Its end comes over the debug connection too: keep that going
        QDeadlineTimer deadline(3000);
        while (!m_thread->isFinished() && !deadline.hasExpired())
        {
            if (m_wire && m_wire->state() == toDebugJdwpConnection::Open)
                m_wire->pump(50);
            else
                m_thread->wait(50);
        }
        if (m_thread->isFinished())
            delete m_thread;
        else
        {
            TODEBUGLOG(Controller, QStringLiteral("the target did not end in 3 s: abandoned"));
            abandon();
        }
    }
    dropWire();
    {
        // The target's session is closed with the engine; a thread still in
        // it holds the shared state and closes it when it ends
        QMutexLocker locker(&m_target->lock);
        if (m_target->loan && (!m_thread || m_thread->isFinished()))
        {
            // What the user did not commit is not committed by the close
            try
            {
                (*m_target->loan)->rollback();
            }
            catch (const QString &error)
            {
                TODEBUGLOG(Controller, QStringLiteral("rollback before the close failed: %1").arg(toDebugLog::cut(error)));
            }
            (*m_target->loan)->setBroken();
            m_target->sub = nullptr;
            m_target->loan.reset();
        }
    }
    TODEBUGLOG(Controller, QStringLiteral("<- shut down"));
}
