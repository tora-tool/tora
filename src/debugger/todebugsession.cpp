// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "debugger/todebugsession.h"

#include "debugger/todebugengine.h"
#include "debugger/todebuglog.h"

#include <QtCore/QMetaEnum>
#include <QtCore/QThread>

namespace
{
const QString Who = QStringLiteral("session");

QString name(toDebugSession::State state)
{
    return QString::fromLatin1(QMetaEnum::fromType<toDebugSession::State>().valueToKey(state));
}

// How long the destructor waits for the engine's thread
const int CloseWaitMs = 2000;

QString place(const toDebugUnit &unit, int line)
{
    return QStringLiteral("%1:%2").arg(unit.text()).arg(line);
}
}

toDebugSession::toDebugSession(toDebugEngine *engine, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
    , m_thread(new QThread)
{
    toDebugRegisterTypes();
    qRegisterMetaType<toDebugSession::State>();

    m_stopLimit.setSingleShot(true);
    connect(&m_stopLimit, &QTimer::timeout, this, &toDebugSession::stopLimitPassed);

    m_engine->moveToThread(m_thread);
    // The engine dies in its own thread, when that ends
    connect(m_thread, &QThread::finished, m_engine, &QObject::deleteLater);
    connect(m_thread, &QThread::finished, m_thread, &QObject::deleteLater);

    // All queued: the engine is in another thread
    connect(m_engine, &toDebugEngine::started, this, &toDebugSession::engineStarted);
    connect(m_engine, &toDebugEngine::stopped, this, &toDebugSession::engineStopped);
    connect(m_engine, &toDebugEngine::finished, this, &toDebugSession::engineFinished);
    connect(m_engine, &toDebugEngine::stack, this, [this](quint64 run, const QList<toDebugFrame> &frames) {
        if (!current(run, "stack"))
            return;
        answered(QStringLiteral("stack, %1 frame(s)").arg(frames.size()));
        emit stack(frames);
    });
    connect(m_engine, &toDebugEngine::variables, this, [this](quint64 run, int frame, const QList<toDebugValue> &values) {
        if (!current(run, "variables"))
            return;
        answered(QStringLiteral("variables of frame %1, %2 value(s)").arg(frame).arg(values.size()));
        emit variables(frame, values);
    });
    connect(m_engine, &toDebugEngine::children, this, [this](quint64 run, qint64 variable, const QList<toDebugValue> &values) {
        if (!current(run, "children"))
            return;
        answered(QStringLiteral("children of %1, %2 value(s)").arg(variable).arg(values.size()));
        emit children(variable, values);
    });
    connect(m_engine, &toDebugEngine::evaluated, this, [this](quint64 run, int frame, const QString &what, const toDebugValue &value) {
        if (!current(run, "evaluated"))
            return;
        answered(QStringLiteral("%1 = %2").arg(what, toDebugLog::cut(value.text)));
        emit evaluated(frame, what, value);
    });
    connect(m_engine, &toDebugEngine::valueSet, this, [this](quint64 run, qint64 variable, const toDebugValue &value) {
        if (!current(run, "value set"))
            return;
        answered(QStringLiteral("%1 set to %2").arg(value.name, toDebugLog::cut(value.text)));
        emit valueSet(variable, value);
    });
    connect(m_engine, &toDebugEngine::requestFailed, this, [this](quint64 run, const QString &request, const QString &reason) {
        if (!current(run, "request failed"))
            return;
        answered(QStringLiteral("%1 failed: %2").arg(request, reason));
        emit requestFailed(request, reason);
    });
    connect(m_engine, &toDebugEngine::output, this, [this](quint64 run, const QStringList &lines) {
        if (current(run, "output", true))
            emit output(lines);
    });
    connect(m_engine, &toDebugEngine::handled, this, [this](quint64 run, const QString &error, const toDebugUnit &unit, int line) {
        if (current(run, "handled", true))
            emit handled(error, unit, line);
    });
    connect(m_engine, &toDebugEngine::runningSql, this, [this](quint64 run, const QString &what) {
        if (!current(run, "running SQL") || m_state != Running)
            return;
        TODEBUGLOG(Who, QStringLiteral("the target is running SQL%1").arg(what.isEmpty() ? QString() : QStringLiteral(": ") + what));
        emit runningSql(what);
    });
    connect(m_engine, &toDebugEngine::breakpointSet, this, [this](quint64, int id, int line) {
        TODEBUGLOG(Who, QStringLiteral("breakpoint %1 is at line %2").arg(id).arg(line));
        emit breakpointSet(id, line);
    });
    connect(m_engine, &toDebugEngine::breakpointFailed, this, [this](quint64, int id, const QString &reason) {
        TODEBUGLOG(Who, QStringLiteral("breakpoint %1 failed: %2").arg(id).arg(reason));
        emit breakpointFailed(id, reason);
    });

    connect(m_engine, &toDebugEngine::transactionEnded, this, [this](bool commit, const QString &error) {
        if (m_busyWith != QLatin1String("commit") && m_busyWith != QLatin1String("rollback"))
            return;
        answered(error.isEmpty() ? QStringLiteral("done") : QStringLiteral("failed: %1").arg(error));
        emit transactionEnded(commit, error);
    });

    m_thread->start();
    TODEBUGLOG(Who, QStringLiteral("made, engine %1").arg(m_engine->name()));
}

toDebugSession::~toDebugSession()
{
    TODEBUGLOG(Who, QStringLiteral("closing in state %1").arg(name(m_state)));
    // Nothing the engine still sends is to reach a half-destroyed object
    disconnect(m_engine, nullptr, this, nullptr);

    QThread *thread = m_thread;
    toDebugEngine *engine = m_engine;
    if (m_state != Idle && m_state != Dead)
        engine->requestStop();
    // shutdown() waits for the target thread within its own limit, then the engine's thread ends
    QMetaObject::invokeMethod(
        engine,
        [engine, thread]() {
            engine->shutdown();
            thread->quit();
        },
        Qt::QueuedConnection);
    // Normally a matter of milliseconds. This is the caller's thread (the
    // UI's), so the wait is short; a thread held by a call that does not
    // return cannot be ended from outside and is left behind: it and the
    // engine end by themselves when the call returns (shutdown() gives the
    // target up by its own limit). The engine is not touched after this
    // line: it may be gone at any moment.
    if (!thread->wait(CloseWaitMs))
        TODEBUGLOG(Who, QStringLiteral("the engine's thread has not ended after %1 ms: left to end by itself").arg(CloseWaitMs));
}

int toDebugSession::busySeconds() const
{
    return m_busyWith.isEmpty() ? 0 : int(m_busySince.elapsed() / 1000);
}

QString toDebugSession::engineName() const
{
    return m_engine->name();
}

bool toDebugSession::canPause() const
{
    return m_engine->canPause();
}

void toDebugSession::setState(State state)
{
    if (state == m_state)
        return;
    const State before = m_state;
    m_state = state;
    TODEBUGLOG(Who, QStringLiteral("state %1 -> %2").arg(name(before), name(state)));
    emit stateChanged(state, before);
}

bool toDebugSession::refuse(const QString &request, const QString &reason, QString *why)
{
    TODEBUGLOG(Who, QStringLiteral("request %1 refused: %2").arg(request, reason));
    if (why)
        *why = reason;
    emit refused(request, reason);
    return false;
}

bool toDebugSession::take(const QString &request, Needs needs, State next, QString *why)
{
    if (m_state == Dead)
        return refuse(request, tr("the debugged session was abandoned"), why);
    if (!m_busyWith.isEmpty())
        return refuse(request, tr("busy with %1").arg(m_busyWith), why);
    if (needs == NeedsIdle && m_state != Idle)
        return refuse(request, tr("a debug run exists"), why);
    if (needs == NeedsPaused && m_state != Paused)
        return refuse(request, m_state == Idle ? tr("nothing is being debugged") : tr("the debugged code is running"), why);
    m_busyWith = request;
    m_busySince.start();
    TODEBUGLOG(Who, QStringLiteral("request %1 taken").arg(request));
    setState(next);
    return true;
}

void toDebugSession::answered(const QString &what)
{
    TODEBUGLOG(Who, QStringLiteral("answer to %1 after %2 ms: %3").arg(m_busyWith.isEmpty() ? QStringLiteral("nothing") : m_busyWith).arg(m_busyWith.isEmpty() ? 0 : m_busySince.elapsed()).arg(what));
    m_busyWith.clear();
}

bool toDebugSession::current(quint64 run, const char *what, bool whileStopping) const
{
    if (run == m_run && m_state != Idle && m_state != Dead && (whileStopping || m_state != Stopping))
        return true;
    TODEBUGLOG(Who, QStringLiteral("dropped: %1 of run %2 (run %3, state %4)").arg(QLatin1String(what)).arg(run).arg(m_run).arg(name(m_state)));
    return false;
}

bool toDebugSession::start(const toDebugCall &call, QString *why)
{
    if (!take(QStringLiteral("start"), NeedsIdle, Starting, why))
        return false;
    ++m_run;
    m_pauseAsked = false;
    m_pendingBreakpoints.clear();
    QMetaObject::invokeMethod(
        m_engine, [engine = m_engine, run = m_run, call, breakpoints = m_breakpoints.values()]() { engine->begin(run, call, breakpoints); },
        Qt::QueuedConnection);
    return true;
}

bool toDebugSession::resume(QString *why)
{
    if (!take(QStringLiteral("resume"), NeedsPaused, Running, why))
        return false;
    QMetaObject::invokeMethod(m_engine, &toDebugEngine::resume, Qt::QueuedConnection);
    return true;
}

bool toDebugSession::stepInto(QString *why)
{
    if (!take(QStringLiteral("step into"), NeedsPaused, Running, why))
        return false;
    QMetaObject::invokeMethod(m_engine, &toDebugEngine::stepInto, Qt::QueuedConnection);
    return true;
}

bool toDebugSession::stepOver(QString *why)
{
    if (!take(QStringLiteral("step over"), NeedsPaused, Running, why))
        return false;
    QMetaObject::invokeMethod(m_engine, &toDebugEngine::stepOver, Qt::QueuedConnection);
    return true;
}

bool toDebugSession::stepOut(QString *why)
{
    if (!take(QStringLiteral("step out"), NeedsPaused, Running, why))
        return false;
    QMetaObject::invokeMethod(m_engine, &toDebugEngine::stepOut, Qt::QueuedConnection);
    return true;
}

bool toDebugSession::runTo(const toDebugUnit &unit, int line, QString *why)
{
    if (!take(QStringLiteral("run to %1").arg(place(unit, line)), NeedsPaused, Running, why))
        return false;
    QMetaObject::invokeMethod(m_engine, [engine = m_engine, unit, line]() { engine->runTo(unit, line); }, Qt::QueuedConnection);
    return true;
}

bool toDebugSession::pause(QString *why)
{
    const QString request = QStringLiteral("pause");
    if (m_state != Running)
        return refuse(request, m_state == Starting ? tr("busy with %1").arg(m_busyWith) : tr("the debugged code is not running"), why);
    if (!m_engine->canPause())
        return refuse(request, tr("the %1 engine cannot halt running code").arg(m_engine->name()), why);
    if (m_pauseAsked)
        return refuse(request, tr("busy with %1").arg(request), why);
    m_pauseAsked = true;
    TODEBUGLOG(Who, QStringLiteral("request pause taken"));
    QMetaObject::invokeMethod(m_engine, &toDebugEngine::pause, Qt::QueuedConnection);
    return true;
}

bool toDebugSession::commit(QString *why)
{
    if (!take(QStringLiteral("commit"), NeedsIdle, Idle, why))
        return false;
    QMetaObject::invokeMethod(m_engine, [engine = m_engine]() { engine->endTransaction(true); }, Qt::QueuedConnection);
    return true;
}

bool toDebugSession::rollback(QString *why)
{
    if (!take(QStringLiteral("rollback"), NeedsIdle, Idle, why))
        return false;
    QMetaObject::invokeMethod(m_engine, [engine = m_engine]() { engine->endTransaction(false); }, Qt::QueuedConnection);
    return true;
}

bool toDebugSession::requestStack(QString *why)
{
    if (!take(QStringLiteral("stack"), NeedsPaused, Paused, why))
        return false;
    QMetaObject::invokeMethod(m_engine, &toDebugEngine::requestStack, Qt::QueuedConnection);
    return true;
}

bool toDebugSession::requestVariables(int frame, QString *why)
{
    if (!take(QStringLiteral("variables"), NeedsPaused, Paused, why))
        return false;
    QMetaObject::invokeMethod(m_engine, [engine = m_engine, frame]() { engine->requestVariables(frame); }, Qt::QueuedConnection);
    return true;
}

bool toDebugSession::requestChildren(qint64 variable, QString *why)
{
    if (!take(QStringLiteral("children"), NeedsPaused, Paused, why))
        return false;
    QMetaObject::invokeMethod(m_engine, [engine = m_engine, variable]() { engine->requestChildren(variable); }, Qt::QueuedConnection);
    return true;
}

bool toDebugSession::evaluate(int frame, const QString &what, QString *why)
{
    if (!take(QStringLiteral("evaluate"), NeedsPaused, Paused, why))
        return false;
    QMetaObject::invokeMethod(m_engine, [engine = m_engine, frame, what]() { engine->evaluate(frame, what); }, Qt::QueuedConnection);
    return true;
}

bool toDebugSession::setValue(qint64 variable, const QString &text, QString *why)
{
    if (!take(QStringLiteral("set value"), NeedsPaused, Paused, why))
        return false;
    // The text is not logged: it is the user's data
    QMetaObject::invokeMethod(m_engine, [engine = m_engine, variable, text]() { engine->setValue(variable, text); }, Qt::QueuedConnection);
    return true;
}

bool toDebugSession::stop()
{
    if (m_state == Idle || m_state == Dead)
        return false;
    if (m_state == Stopping)
        return true;  // given already; the limit runs
    TODEBUGLOG(Who, QStringLiteral("request stop taken%1").arg(m_busyWith.isEmpty() ? QString() : QStringLiteral(" (was busy with %1)").arg(m_busyWith)));
    m_busyWith = QStringLiteral("stop");
    m_busySince.start();
    setState(Stopping);
    // The break goes out from this thread, at once: it is the one call that
    // does not wait for the engine's thread, which may sit in the database
    m_engine->requestStop();
    QMetaObject::invokeMethod(m_engine, &toDebugEngine::stop, Qt::QueuedConnection);
    m_stopLimit.start(m_stopLimitMs);
    return true;
}

void toDebugSession::stopLimitPassed()
{
    if (m_state != Stopping)
        return;
    TODEBUGLOG(Who, QStringLiteral("no end of the run %1 ms after stop").arg(m_stopLimitMs));
    m_engine->abandon();
    m_busyWith.clear();
    setState(Dead);
    toDebugOutcome outcome;
    outcome.kind = toDebugOutcome::Abandoned;
    outcome.error = tr("The debugged session did not answer the stop within %1 seconds.").arg(m_stopLimitMs / 1000);
    outcome.hint = tr("Its database session was given up and will be closed. What the run changed is rolled back when that session ends.");
    emit finished(outcome);
}

void toDebugSession::engineStarted(quint64 run)
{
    if (!current(run, "started") || m_state != Starting)
        return;
    // Still busy with "start": the answer is the first halt or the end
    TODEBUGLOG(Who, QStringLiteral("run %1 started").arg(run));
    setState(Running);
}

void toDebugSession::engineStopped(quint64 run, const toDebugStop &stop)
{
    if (!current(run, "stopped", true))
        return;
    if (m_state == Stopping)
    {
        TODEBUGLOG(Who, QStringLiteral("halt at %1 while stopping: not shown").arg(place(stop.unit, stop.line)));
        return;
    }
    answered(QStringLiteral("halted at %1, reason %2").arg(place(stop.unit, stop.line)).arg(int(stop.reason)));
    m_pauseAsked = false;
    setState(Paused);
    sendPending();
    emit stopped(stop);
}

void toDebugSession::engineFinished(quint64 run, const toDebugOutcome &outcome)
{
    if (!current(run, "finished", true))
        return;
    m_stopLimit.stop();
    answered(QStringLiteral("run ended, outcome %1%2").arg(int(outcome.kind)).arg(outcome.error.isEmpty() ? QString() : QStringLiteral(": ") + toDebugLog::cut(outcome.error)));
    m_pauseAsked = false;
    setState(outcome.kind == toDebugOutcome::Abandoned ? Dead : Idle);
    emit finished(outcome);
}

void toDebugSession::sendBreakpoint(const toDebugBreakpoint &breakpoint)
{
    QMetaObject::invokeMethod(m_engine, [engine = m_engine, breakpoint]() { engine->setBreakpoint(breakpoint); }, Qt::QueuedConnection);
}

void toDebugSession::sendPending()
{
    for (int id : std::as_const(m_pendingBreakpoints))
    {
        if (m_breakpoints.contains(id))
            sendBreakpoint(m_breakpoints.value(id));
        else
            QMetaObject::invokeMethod(m_engine, [engine = m_engine, id]() { engine->clearBreakpoint(id); }, Qt::QueuedConnection);
    }
    m_pendingBreakpoints.clear();
}

int toDebugSession::setBreakpoint(const toDebugUnit &unit, int line, int hitCount)
{
    toDebugBreakpoint breakpoint;
    breakpoint.id = m_nextBreakpoint++;
    breakpoint.unit = unit;
    breakpoint.line = line;
    breakpoint.hitCount = hitCount;
    m_breakpoints.insert(breakpoint.id, breakpoint);
    TODEBUGLOG(Who, QStringLiteral("breakpoint %1 at %2").arg(breakpoint.id).arg(place(unit, line)));
    // Without a run there is nothing to tell: start() hands all of them over
    if (m_state == Paused || ((m_state == Running || m_state == Starting) && m_engine->breakpointsWhileRunning()))
        sendBreakpoint(breakpoint);
    else if (m_state == Running || m_state == Starting)
        m_pendingBreakpoints.append(breakpoint.id);
    return breakpoint.id;
}

int toDebugSession::setErrorBreakpoint(int error)
{
    toDebugBreakpoint breakpoint;
    breakpoint.id = m_nextBreakpoint++;
    breakpoint.error = error;
    m_breakpoints.insert(breakpoint.id, breakpoint);
    TODEBUGLOG(Who, QStringLiteral("breakpoint %1 on ORA-%2").arg(breakpoint.id).arg(error, 5, 10, QLatin1Char('0')));
    if (m_state == Paused || ((m_state == Running || m_state == Starting) && m_engine->breakpointsWhileRunning()))
        sendBreakpoint(breakpoint);
    else if (m_state == Running || m_state == Starting)
        m_pendingBreakpoints.append(breakpoint.id);
    return breakpoint.id;
}

void toDebugSession::enableBreakpoint(int id, bool on)
{
    auto found = m_breakpoints.find(id);
    if (found == m_breakpoints.end() || found->enabled == on)
        return;
    found->enabled = on;
    TODEBUGLOG(Who, QStringLiteral("breakpoint %1 %2").arg(id).arg(on ? QStringLiteral("enabled") : QStringLiteral("disabled")));
    if (m_state == Paused || ((m_state == Running || m_state == Starting) && m_engine->breakpointsWhileRunning()))
        sendBreakpoint(*found);
    else if ((m_state == Running || m_state == Starting) && !m_pendingBreakpoints.contains(id))
        m_pendingBreakpoints.append(id);
}

void toDebugSession::clearBreakpoint(int id)
{
    if (!m_breakpoints.remove(id))
        return;
    TODEBUGLOG(Who, QStringLiteral("breakpoint %1 cleared").arg(id));
    if (m_state == Paused || ((m_state == Running || m_state == Starting) && m_engine->breakpointsWhileRunning()))
        QMetaObject::invokeMethod(m_engine, [engine = m_engine, id]() { engine->clearBreakpoint(id); }, Qt::QueuedConnection);
    else if ((m_state == Running || m_state == Starting) && !m_pendingBreakpoints.contains(id))
        m_pendingBreakpoints.append(id);
}
