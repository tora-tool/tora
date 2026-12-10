// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "debugger/todebugengine.h"
#include "debugger/todebugjdwpprotocol.h"

#include <QtCore/QHash>
#include <QtCore/QMap>
#include <QtCore/QPointer>
#include <QtCore/QSet>

#include <memory>

class QThread;
class QTimer;
class toConnection;
class toDebugJdwpConnection;

/** The engine on SYS.DBMS_DEBUG_JDWP (docs/DEBUGGER-PLAN.md, "The JDWP
 * engine"): the database plays a Java VM and connects back to TOra, which
 * is the debugger. It can halt running code, and reads values as the
 * database holds them; it needs DEBUG CONNECT SESSION, a 'jdwp' access
 * control entry for the login and a network path from the database server
 * to this computer.
 *
 * One session of the connection's pool, the target, which a thread of the
 * engine's own uses: it calls CONNECT_TCP, runs the user's call and
 * disconnects. The engine's thread holds the listener and the debug
 * connection of the run (todebugjdwpconnection.h) and is driven by its
 * event loop; while the target is halted it reads by asking and waiting.
 * Each run has a debug connection of its own.
 *
 * The session is kept from one run to the next (it holds what the run left
 * uncommitted) and closed, not given back to the pool, when the engine
 * goes.
 */
class toDebugEngineJdwp : public toDebugEngine
{
    Q_OBJECT

public:
    /** Where the database is told to connect to */
    struct Callback
    {
        /** Empty: the address the database session sees this client as */
        QString host;
        /** 0: any free port; else the first free from firstPort to lastPort */
        quint16 firstPort = 0;
        quint16 lastPort = 0;
    };

    explicit toDebugEngineJdwp(toConnection &connection);
    toDebugEngineJdwp(toConnection &connection, const Callback &callback);
    ~toDebugEngineJdwp() override;

    /** What to do about an error of the database's attempt to connect
     * back (ORA-24247, ORA-30683, ORA-30699, ORA-01031); empty for others
     */
    static QString hintFor(const QString &error, const QString &host, int port, const QString &user);
    /** Where this computer's own firewall is told to let TOra be reached */
    static QString firewallHint();

    /** The statement a DBA runs so that the user's sessions may connect to host for debugging */
    static QString aclStatement(const QString &host, const QString &user);

    QString name() const override;
    bool canPause() const override
    {
        return true;
    }
    bool breakpointsWhileRunning() const override
    {
        return false;
    }

    /** What the target thread and the engine share; public for the thread's function only */
    struct Target;

    /** The unit a class of the database's VM stands for, from its
     * signature ("L$Oracle/Procedure/HR/ADD_JOB_HISTORY;"). The type is
     * empty for an anonymous block, and the name is empty for a class that
     * is no unit (a value's type).
     */
    static toDebugUnit unitOf(const QString &signature);
    /** The error of an exception's class ("L$Oracle/Builtin/EXCEPTION_ORA_1476;" is 1476); 0 if it names none */
    static int errorOf(const QString &signature);

public slots:
    void setBreakpoint(const toDebugBreakpoint &breakpoint) override;
    void clearBreakpoint(int id) override;
    void resume() override;
    void stepInto() override;
    void stepOver() override;
    void stepOut() override;
    void runTo(const toDebugUnit &unit, int line) override;
    void pause() override;
    void stop() override;
    void requestStack() override;
    void requestVariables(int frame) override;
    void requestChildren(qint64 variable) override;
    void evaluate(int frame, const QString &name) override;
    void setValue(qint64 variable, const QString &text) override;
    void endTransaction(bool commit) override;
    void shutdown() override;

protected:
    void start(const toDebugCall &call, const QList<toDebugBreakpoint> &breakpoints) override;
    void interruptTarget() override;
    void abandonTarget() override;

private:
    struct Method
    {
        quint64 id = 0;
        QString name;
        bool linesRead = false;
        toJdwp::LineTable lines;
        bool variablesRead = false;
        toJdwp::VariableTable variables;
    };
    /** A class of the VM: a unit, an anonymous block, or the type of a value */
    struct Class
    {
        enum Kind
        {
            Data,
            Unit,
            Block
        };
        quint64 id = 0;
        quint8 tag = 1;
        QString signature;
        Kind kind = Data;
        toDebugUnit unit;
        bool inspected = false;
        QList<Method> methods;  // of units and blocks only: other classes are never asked
    };
    /** A value shown to the user: the VM's object, to read it again, its parts, or to change it */
    struct Held
    {
        quint64 object = 0;  // 0: null
        QString name;
        QString signature;  // of its declared type
    };
    /** Something that has a value: a variable, a field, an element */
    struct Named
    {
        QString name;
        QString signature;
        toJdwp::Value value;
    };
    /** A frame as the VM has it; m_frames holds those shown */
    struct Place
    {
        quint64 frame = 0;
        toJdwp::Location location;
    };

    static void runTarget(const std::shared_ptr<Target> &target, const toDebugCall &call);

    void targetReady(const QString &clientAddress);
    void finishRun(const toDebugOutcome &outcome, const QStringList &lines);
    void report(const toDebugOutcome &outcome, const QStringList &lines);
    void dropWire();

    void wireOpened();
    void wireEvent(const toJdwp::Composite &composite, bool whole);
    void wireClosed(const QString &why);
    void takeEvents();
    void take(const toJdwp::Composite &composite, bool whole);
    void setUp();

    /** Asks and waits; false when there was no answer or it was an error (*error says which, 0 = none came) */
    bool ask(toJdwp::Command command, const QByteArray &data, QByteArray *reply, quint16 *error = nullptr);
    void resumeVm();

    Class *known(quint64 id, quint8 tag, const QString &signature);
    Class *classOf(quint64 id);
    bool inspect(Class *of);
    bool readLines(Class *of, Method *method);
    Method *methodOf(Class *of, quint64 id);

    void placeIn(Class *unit);
    /** The request's id, 0 with *why when it could not be set; *line is where it went */
    qint32 place(Class *unit, int wanted, int *line, QString *why);
    void unplace(int id);
    void clearRequest(toJdwp::EventKind kind, qint32 request);
    Class *loaded(const toDebugUnit &unit);

    void halt(toDebugStop stop);
    bool readFrames(QString *why);
    void step(qint32 depth, const QString &request);

    const QList<toJdwp::FieldInfo> *fieldsOf(Class *of);
    Class *classOfObject(quint64 object, const QString &declared);
    /** The variables alive at the frame's line, then its package's; false with *why */
    bool namesIn(int frame, QList<Named> *names, QString *why);
    bool statics(Class *of, const QString &prefix, QList<Named> *names);
    bool members(quint64 object, Class *of, QList<Named> *names);
    QString textOf(const toJdwp::Value &value, bool *isNull, bool *ok);
    /** SQLERRM of an exception the VM reports, empty where the database keeps none */
    QString messageOf(quint64 exception);
    toDebugValue show(const Named &named);

    toConnection &m_connection;
    Callback m_callback;
    std::shared_ptr<Target> m_target;
    QPointer<QThread> m_thread;
    toDebugJdwpConnection *m_wire = nullptr;
    QTimer *m_sqlTimer = nullptr;

    toDebugCall m_call;
    bool m_active = false;    // a run goes on
    bool m_reported = false;  // finished() was sent for this run
    bool m_halted = false;
    bool m_setUp = false;     // VMStart was seen and answered
    bool m_pausing = false;   // a Suspend is on its way
    int m_seeking = 0;        // a pause caught the code outside of any unit: steps made since to reach one
    int m_suspended = 0;      // how many times the VM is suspended: as many Resumes are owed
    quint64 m_threadId = 0;
    QSet<int> m_ignored;
    bool m_onExceptions = false;  // exception events are asked for
    QString m_raised;             // the error of the last halt for an exception
    toDebugUnit m_caughtIn;       // and where it will be handled, if anywhere
    int m_caughtAt = 0;
    int m_passed = 0;

    QList<QPair<toJdwp::Composite, bool>> m_events;
    bool m_taking = false;

    QHash<quint64, Class> m_classes;
    QMap<int, toDebugBreakpoint> m_breakpoints;  // by TOra's id
    QMap<int, qint32> m_requests;                // TOra's id -> the VM's request
    QMap<int, int> m_hits;
    qint32 m_stepRequest = 0;
    qint32 m_runToRequest = 0;
    toDebugUnit m_runToUnit;  // a Run to whose unit is not loaded yet
    int m_runToLine = 0;

    QList<toDebugFrame> m_frames;  // read while halted, else empty
    QList<Place> m_places;         // the VM's frame of each of m_frames
    QList<Held> m_values;          // id - 1 -> the value; valid while halted
    QHash<quint64, QList<toJdwp::FieldInfo>> m_fields;  // of a class, once asked
    QHash<QString, quint64> m_bySignature;
};
