// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "debugger/todebugenginefake.h"

#include "debugger/todebuglog.h"

#include <QtCore/QDeadlineTimer>
#include <QtCore/QMap>
#include <QtCore/QMutex>
#include <QtCore/QThread>
#include <QtCore/QWaitCondition>

namespace
{
const QString Controller = QStringLiteral("fake controller");
const QString Target = QStringLiteral("fake target");

enum Command
{
    None,
    Resume,
    Into,
    Over,
    Out
};

enum Step
{
    Free,
    StepInto,
    StepOver,
    StepOut
};

struct Abort
{
};

struct Raised
{
    QString text;
    toDebugUnit unit;
    int line;
};
}

/** Everything the two threads share, under one lock. The target thread
 * holds a reference of its own, so that it may outlive the engine.
 */
struct toDebugEngineFake::State
{
    struct Frame
    {
        int unit = 0;
        int line = 0;
        QList<QPair<QString, QString>> variables;  // in the order first assigned
    };

    QMutex lock;
    QWaitCondition wake;
    toDebugEngineFake *engine = nullptr;  // null: nobody is to be told anything any more

    QList<toDebugFakeUnit> units;
    QMap<int, toDebugBreakpoint> breakpoints;
    QMap<int, int> hits;

    quint64 run = 0;
    QList<Frame> frames;  // the outermost first
    Command command = None;
    Step step = Free;
    int stepDepth = 0;
    toDebugUnit runToUnit;
    int runToLine = 0;
    bool paused = false;
    bool pauseAsked = false;
    bool abort = false;
    bool uncommitted = false;
    QStringList output;
    QList<QPair<int, QString>> ids;  // id - 1 -> frame (counted from the outermost) and name; valid while paused

    // All with the lock held
    void halt(toDebugStop::Reason reason, int breakpoint);
    void checkpoint(bool fresh);
    void call(int unit);
    void execute(const toDebugFakeStatement &statement);
    Frame *frame(int index)
    {
        return index >= 0 && index < frames.size() ? &frames[frames.size() - 1 - index] : nullptr;
    }
    toDebugValue value(int frameFromOutermost, const QString &name, const QString &shown);
};

toDebugValue toDebugEngineFake::State::value(int at, const QString &name, const QString &shown)
{
    toDebugValue result;
    result.name = shown;
    const Frame &where = frames.at(at);
    bool record = false;
    for (const auto &variable : where.variables)
    {
        if (variable.first == name)
        {
            result.type = QStringLiteral("VARCHAR2");
            result.text = variable.second;
            result.isNull = variable.second.isNull();
            result.changeable = true;
            ids.append({at, name});
            result.id = ids.size();
            return result;
        }
        if (variable.first.startsWith(name + QLatin1Char('.')))
            record = true;
    }
    if (record)
    {
        result.type = QStringLiteral("RECORD");
        result.hasChildren = true;
        ids.append({at, name});
        result.id = ids.size();
    }
    else
    {
        result.available = false;
        result.text = QStringLiteral("not declared here");
    }
    return result;
}

void toDebugEngineFake::State::halt(toDebugStop::Reason reason, int breakpoint)
{
    toDebugStop stop;
    stop.reason = reason;
    stop.unit = units.at(frames.last().unit).unit;
    stop.line = frames.last().line;
    stop.frames = int(frames.size());
    stop.breakpoint = breakpoint;
    step = Free;
    runToLine = 0;
    paused = true;
    command = None;
    TODEBUGLOG(Target, QStringLiteral("halted at %1:%2, reason %3").arg(stop.unit.text()).arg(stop.line).arg(int(reason)));
    if (engine)
    {
        const QStringList lines = output;
        output.clear();
        const quint64 of = run;
        QMetaObject::invokeMethod(
            engine,
            [to = engine, of, stop, lines]() {
                if (!lines.isEmpty())
                    emit to->output(of, lines);
                emit to->stopped(of, stop);
            },
            Qt::QueuedConnection);
    }
    while (command == None && !abort)
        wake.wait(&lock);
    paused = false;
    ids.clear();
    if (abort)
        throw Abort();
    TODEBUGLOG(Target, QStringLiteral("goes on, command %1").arg(int(command)));
    switch (command)
    {
    case Into:
        step = StepInto;
        break;
    case Over:
        step = StepOver;
        break;
    case Out:
        step = StepOut;
        break;
    default:
        break;
    }
    stepDepth = int(frames.size());
}

/** The target is about to execute a line (fresh), or is in the middle of
 * one that takes long (not fresh): the place where it can be halted
 */
void toDebugEngineFake::State::checkpoint(bool fresh)
{
    if (abort)
        throw Abort();
    if (pauseAsked)
    {
        pauseAsked = false;
        halt(toDebugStop::Pause, 0);
        return;
    }
    if (!fresh)
        return;
    const toDebugUnit &unit = units.at(frames.last().unit).unit;
    const int line = frames.last().line;
    for (const toDebugBreakpoint &breakpoint : std::as_const(breakpoints))
    {
        if (!breakpoint.enabled || breakpoint.line != line || !(breakpoint.unit == unit))
            continue;
        const int count = ++hits[breakpoint.id];
        if (breakpoint.hitCount == 0 || count == breakpoint.hitCount)
        {
            halt(toDebugStop::Breakpoint, breakpoint.id);
            return;
        }
    }
    const int depth = int(frames.size());
    if ((runToLine == line && runToUnit == unit) || step == StepInto || (step == StepOver && depth <= stepDepth) || (step == StepOut && depth < stepDepth))
        halt(toDebugStop::Step, 0);
}

void toDebugEngineFake::State::execute(const toDebugFakeStatement &statement)
{
    switch (statement.kind)
    {
    case toDebugFakeStatement::Assign:
    {
        for (auto &variable : frames.last().variables)
        {
            if (variable.first == statement.name)
            {
                variable.second = statement.text;
                return;
            }
        }
        frames.last().variables.append({statement.name, statement.text});
        return;
    }
    case toDebugFakeStatement::Output:
        output.append(statement.text);
        return;
    case toDebugFakeStatement::Raise:
        throw Raised{statement.text, units.at(frames.last().unit).unit, statement.line};
    case toDebugFakeStatement::Call:
        for (int i = 0; i < units.size(); ++i)
        {
            if (units.at(i).unit.name == statement.name)
            {
                call(i);
                return;
            }
        }
        throw Raised{QStringLiteral("PLS-00201: identifier '%1' must be declared").arg(statement.name), units.at(frames.last().unit).unit, statement.line};
    case toDebugFakeStatement::Sql:
    {
        uncommitted = true;
        TODEBUGLOG(Target, QStringLiteral("in SQL for %1 ms").arg(statement.ms));
        if (engine)
            QMetaObject::invokeMethod(engine, [to = engine, of = run, what = statement.text]() { emit to->runningSql(of, what); }, Qt::QueuedConnection);
        QDeadlineTimer deadline(statement.ms);
        while (!deadline.hasExpired())
        {
            if (abort && !statement.ignoresBreak)
            {
                TODEBUGLOG(Target, QStringLiteral("SQL ended by the break"));
                throw Abort();
            }
            wake.wait(&lock, deadline);
        }
        return;
    }
    case toDebugFakeStatement::Spin:
    {
        QDeadlineTimer deadline(statement.ms);
        while (!deadline.hasExpired())
        {
            wake.wait(&lock, 5);
            checkpoint(false);
        }
        return;
    }
    }
}

void toDebugEngineFake::State::call(int unit)
{
    Frame entered;
    entered.unit = unit;
    frames.append(entered);
    // (a copy: the list of units is not changed while a run exists, the frames are)
    const QList<toDebugFakeStatement> statements = units.at(unit).statements;
    for (const toDebugFakeStatement &statement : statements)
    {
        frames.last().line = statement.line;
        checkpoint(true);
        execute(statement);
    }
    frames.removeLast();
}

namespace
{
void runTarget(const std::shared_ptr<toDebugEngineFake::State> &state)
{
    QMutexLocker locker(&state->lock);
    toDebugOutcome outcome;
    try
    {
        state->call(0);
    }
    catch (const Abort &)
    {
        outcome.kind = toDebugOutcome::Stopped;
    }
    catch (const Raised &raised)
    {
        outcome.kind = toDebugOutcome::Failed;
        outcome.error = raised.text;
        outcome.unit = raised.unit;
        outcome.line = raised.line;
    }
    outcome.uncommitted = state->uncommitted;
    state->frames.clear();
    state->paused = false;
    TODEBUGLOG(Target, QStringLiteral("call returned, outcome %1").arg(int(outcome.kind)));
    if (!state->engine)
        return;
    const QStringList lines = state->output;
    state->output.clear();
    QMetaObject::invokeMethod(
        state->engine,
        [to = state->engine, of = state->run, outcome, lines]() {
            if (!lines.isEmpty())
                emit to->output(of, lines);
            emit to->finished(of, outcome);
        },
        Qt::QueuedConnection);
}
}

toDebugEngineFake::toDebugEngineFake(const QList<toDebugFakeUnit> &units, const toDebugFakeOptions &options)
    : m_options(options)
    , m_state(std::make_shared<State>())
{
    m_state->units = units;
    m_state->engine = this;
}

toDebugEngineFake::~toDebugEngineFake()
{
    // A target thread that is still there must not call into this object
    QMutexLocker locker(&m_state->lock);
    m_state->engine = nullptr;
    m_state->abort = true;
    m_state->wake.wakeAll();
}

void toDebugEngineFake::delay() const
{
    if (m_options.controllerDelayMs > 0)
        QThread::msleep(m_options.controllerDelayMs);
}

void toDebugEngineFake::start(const toDebugCall &call, const QList<toDebugBreakpoint> &breakpoints)
{
    TODEBUGLOG(Controller, QStringLiteral("-> start run %1, %2 breakpoint(s)").arg(run()).arg(breakpoints.size()));
    Q_UNUSED(call);
    delay();
    if (!m_options.startError.isEmpty())
    {
        toDebugOutcome outcome;
        outcome.kind = toDebugOutcome::EngineLost;
        outcome.error = m_options.startError;
        TODEBUGLOG(Controller, QStringLiteral("<- start failed: %1").arg(outcome.error));
        emit finished(run(), outcome);
        return;
    }
    {
        QMutexLocker locker(&m_state->lock);
        m_state->run = run();
        m_state->breakpoints.clear();
        for (const toDebugBreakpoint &breakpoint : breakpoints)
            m_state->breakpoints.insert(breakpoint.id, breakpoint);
        m_state->hits.clear();
        m_state->frames.clear();
        m_state->command = None;
        m_state->step = Free;
        m_state->runToLine = 0;
        m_state->paused = m_state->pauseAsked = m_state->abort = m_state->uncommitted = false;
        m_state->output.clear();
    }
    QThread *target = QThread::create([state = m_state]() { runTarget(state); });
    connect(target, &QThread::finished, target, &QObject::deleteLater);
    m_target = target;
    TODEBUGLOG(Controller, QStringLiteral("<- started"));
    emit started(run());
    target->start();
}

void toDebugEngineFake::setBreakpoint(const toDebugBreakpoint &breakpoint)
{
    TODEBUGLOG(Controller, QStringLiteral("-> breakpoint %1 at %2:%3").arg(breakpoint.id).arg(breakpoint.unit.text()).arg(breakpoint.line));
    bool found = false;
    {
        QMutexLocker locker(&m_state->lock);
        for (const toDebugFakeUnit &unit : std::as_const(m_state->units))
        {
            if (!(unit.unit == breakpoint.unit))
                continue;
            for (const toDebugFakeStatement &statement : unit.statements)
                found = found || statement.line == breakpoint.line;
        }
        if (found)
            m_state->breakpoints.insert(breakpoint.id, breakpoint);
    }
    if (found)
        emit breakpointSet(run(), breakpoint.id, breakpoint.line);
    else
        emit breakpointFailed(run(), breakpoint.id, QStringLiteral("no code at line %1 of %2").arg(breakpoint.line).arg(breakpoint.unit.text()));
}

void toDebugEngineFake::clearBreakpoint(int id)
{
    TODEBUGLOG(Controller, QStringLiteral("-> clear breakpoint %1").arg(id));
    QMutexLocker locker(&m_state->lock);
    m_state->breakpoints.remove(id);
    m_state->hits.remove(id);
}

void toDebugEngineFake::command(int which, const QString &request)
{
    TODEBUGLOG(Controller, QStringLiteral("-> %1").arg(request));
    delay();
    {
        QMutexLocker locker(&m_state->lock);
        if (m_state->paused)
        {
            m_state->command = Command(which);
            m_state->wake.wakeAll();
            return;
        }
    }
    TODEBUGLOG(Controller, QStringLiteral("<- %1 failed: the target is not halted").arg(request));
    emit requestFailed(run(), request, QStringLiteral("the target is not halted"));
}

void toDebugEngineFake::resume()
{
    command(Resume, QStringLiteral("resume"));
}

void toDebugEngineFake::stepInto()
{
    command(Into, QStringLiteral("step into"));
}

void toDebugEngineFake::stepOver()
{
    command(Over, QStringLiteral("step over"));
}

void toDebugEngineFake::stepOut()
{
    command(Out, QStringLiteral("step out"));
}

void toDebugEngineFake::runTo(const toDebugUnit &unit, int line)
{
    {
        QMutexLocker locker(&m_state->lock);
        m_state->runToUnit = unit;
        m_state->runToLine = line;
    }
    command(Resume, QStringLiteral("run to"));
}

void toDebugEngineFake::pause()
{
    TODEBUGLOG(Controller, QStringLiteral("-> pause"));
    QMutexLocker locker(&m_state->lock);
    m_state->pauseAsked = true;
}

void toDebugEngineFake::interruptTarget()
{
    // Any thread: what OCIBreak is to the real engines
    QMutexLocker locker(&m_state->lock);
    m_state->abort = true;
    m_state->wake.wakeAll();
}

void toDebugEngineFake::abandonTarget()
{
    QMutexLocker locker(&m_state->lock);
    m_state->engine = nullptr;
    m_state->abort = true;
    m_state->wake.wakeAll();
}

void toDebugEngineFake::stop()
{
    TODEBUGLOG(Controller, QStringLiteral("-> stop"));
    delay();
    // requestStop() did the work; the target reports the end itself. Without a target there is none to wait for.
    interruptTarget();
    if (!m_target)
    {
        toDebugOutcome outcome;
        outcome.kind = toDebugOutcome::Stopped;
        emit finished(run(), outcome);
    }
}

void toDebugEngineFake::requestStack()
{
    TODEBUGLOG(Controller, QStringLiteral("-> stack"));
    delay();
    QList<toDebugFrame> frames;
    {
        QMutexLocker locker(&m_state->lock);
        if (m_state->paused)
        {
            for (int i = 0; i < m_state->frames.size(); ++i)
            {
                const State::Frame *from = m_state->frame(i);
                toDebugFrame frame;
                frame.index = i;
                frame.unit = m_state->units.at(from->unit).unit;
                frame.routine = m_state->units.at(from->unit).routine;
                frame.line = from->line;
                frames.append(frame);
            }
        }
    }
    if (frames.isEmpty())
    {
        emit requestFailed(run(), QStringLiteral("stack"), QStringLiteral("the target is not halted"));
        return;
    }
    TODEBUGLOG(Controller, QStringLiteral("<- stack, %1 frame(s), top %2:%3").arg(frames.size()).arg(frames.first().unit.text()).arg(frames.first().line));
    emit stack(run(), frames);
}

void toDebugEngineFake::requestVariables(int frame)
{
    TODEBUGLOG(Controller, QStringLiteral("-> variables of frame %1").arg(frame));
    delay();
    QList<toDebugValue> values;
    {
        QMutexLocker locker(&m_state->lock);
        const State::Frame *from = m_state->paused ? m_state->frame(frame) : nullptr;
        if (!from)
        {
            locker.unlock();
            emit requestFailed(run(), QStringLiteral("variables"), QStringLiteral("no such frame, or the target is not halted"));
            return;
        }
        const int at = int(m_state->frames.size()) - 1 - frame;
        QStringList seen;
        for (const auto &variable : from->variables)
        {
            const QString top = variable.first.section(QLatin1Char('.'), 0, 0);
            if (seen.contains(top))
                continue;
            seen.append(top);
            values.append(m_state->value(at, top, top));
        }
    }
    TODEBUGLOG(Controller, QStringLiteral("<- variables, %1").arg(values.size()));
    emit variables(run(), frame, values);
}

void toDebugEngineFake::requestChildren(qint64 variable)
{
    TODEBUGLOG(Controller, QStringLiteral("-> children of %1").arg(variable));
    delay();
    QList<toDebugValue> values;
    {
        QMutexLocker locker(&m_state->lock);
        if (!m_state->paused || variable < 1 || variable > m_state->ids.size())
        {
            locker.unlock();
            emit requestFailed(run(), QStringLiteral("children"), QStringLiteral("the value is gone: the target ran since it was read"));
            return;
        }
        const auto parent = m_state->ids.at(variable - 1);
        const QString prefix = parent.second + QLatin1Char('.');
        const auto all = m_state->frames.at(parent.first).variables;
        for (const auto &member : all)
        {
            if (member.first.startsWith(prefix))
                values.append(m_state->value(parent.first, member.first, member.first.mid(prefix.size())));
        }
    }
    TODEBUGLOG(Controller, QStringLiteral("<- children, %1").arg(values.size()));
    emit children(run(), variable, values);
}

void toDebugEngineFake::evaluate(int frame, const QString &name)
{
    TODEBUGLOG(Controller, QStringLiteral("-> evaluate %1 in frame %2").arg(name).arg(frame));
    delay();
    toDebugValue value;
    {
        QMutexLocker locker(&m_state->lock);
        if (!m_state->paused || !m_state->frame(frame))
        {
            locker.unlock();
            emit requestFailed(run(), QStringLiteral("evaluate"), QStringLiteral("no such frame, or the target is not halted"));
            return;
        }
        value = m_state->value(int(m_state->frames.size()) - 1 - frame, name, name);
    }
    TODEBUGLOG(Controller, QStringLiteral("<- %1 = %2").arg(name, toDebugLog::cut(value.text)));
    emit evaluated(run(), frame, name, value);
}

void toDebugEngineFake::setValue(qint64 variable, const QString &text)
{
    TODEBUGLOG(Controller, QStringLiteral("-> set value of %1").arg(variable));
    delay();
    toDebugValue value;
    {
        QMutexLocker locker(&m_state->lock);
        bool done = false;
        if (m_state->paused && variable >= 1 && variable <= m_state->ids.size())
        {
            const auto which = m_state->ids.at(variable - 1);
            for (auto &candidate : m_state->frames[which.first].variables)
            {
                if (candidate.first == which.second)
                {
                    candidate.second = text;
                    value = m_state->value(which.first, which.second, which.second);
                    done = true;
                }
            }
        }
        if (!done)
        {
            locker.unlock();
            emit requestFailed(run(), QStringLiteral("set value"), QStringLiteral("the value cannot be changed"));
            return;
        }
    }
    TODEBUGLOG(Controller, QStringLiteral("<- value set"));
    emit valueSet(run(), variable, value);
}

void toDebugEngineFake::endTransaction(bool commit)
{
    TODEBUGLOG(Controller, commit ? QStringLiteral("-> commit") : QStringLiteral("-> rollback"));
    emit transactionEnded(commit, QString());
}

void toDebugEngineFake::shutdown()
{
    TODEBUGLOG(Controller, QStringLiteral("-> shutdown"));
    interruptTarget();
    // (QPointer: the thread object deletes itself when the thread has ended)
    if (QThread *target = m_target)
    {
        if (target->wait(m_options.shutdownWaitMs))
        {
            // This thread's event loop ends after this function, so the
            // deleteLater the thread's end asked for would never be run
            delete target;
        }
        else
        {
            TODEBUGLOG(Controller, QStringLiteral("the target did not end in %1 ms: abandoned").arg(m_options.shutdownWaitMs));
            abandon();
        }
    }
    TODEBUGLOG(Controller, QStringLiteral("<- shut down"));
}
