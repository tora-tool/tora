// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

// The JDWP commands the debugger sends, the replies it reads, and the
// events the VM (the database) sends: the part of the Java Debug Wire
// Protocol, as published with the JDK, that a PL/SQL debugger needs.
//
// A request is the data of a command packet; a reply is read with a parse
// function that answers false when the data is not what the protocol says
// (too short, a count that cannot be, an unknown tag), leaving nothing
// half-read to be used. Bytes after a well-formed reply are let be.

#include "debugger/todebugjdwpwire.h"

namespace toJdwp
{
struct Command
{
    quint8 set = 0;
    quint8 command = 0;

    bool operator==(const Command &other) const = default;
};

namespace Cmd
{
inline constexpr Command Version{1, 1};
inline constexpr Command ClassesBySignature{1, 2};
inline constexpr Command AllClasses{1, 3};
inline constexpr Command AllThreads{1, 4};
inline constexpr Command Dispose{1, 6};
inline constexpr Command IDSizes{1, 7};
inline constexpr Command Suspend{1, 8};
inline constexpr Command Resume{1, 9};
inline constexpr Command Exit{1, 10};
inline constexpr Command CreateString{1, 11};
inline constexpr Command Capabilities{1, 12};
inline constexpr Command RefSignature{2, 1};
inline constexpr Command RefFields{2, 4};
inline constexpr Command RefMethods{2, 5};
inline constexpr Command RefGetValues{2, 6};
inline constexpr Command RefSourceFile{2, 7};
inline constexpr Command MethodLineTable{6, 1};
inline constexpr Command MethodVariableTable{6, 2};
inline constexpr Command ObjReferenceType{9, 1};
inline constexpr Command ObjGetValues{9, 2};
inline constexpr Command ObjSetValues{9, 3};
inline constexpr Command StringValue{10, 1};
inline constexpr Command ThreadName{11, 1};
inline constexpr Command ThreadStatus{11, 4};
inline constexpr Command ThreadFrames{11, 6};
inline constexpr Command ThreadFrameCount{11, 7};
inline constexpr Command ArrayLength{13, 1};
inline constexpr Command ArrayGetValues{13, 2};
inline constexpr Command EventSet{15, 1};
inline constexpr Command EventClear{15, 2};
inline constexpr Command EventClearAllBreakpoints{15, 3};
inline constexpr Command FrameGetValues{16, 1};
inline constexpr Command FrameSetValues{16, 2};
/** The one command the VM sends */
inline constexpr Command EventComposite{64, 100};
}

/** For the log: "VirtualMachine.Resume", or "command 3,7" */
QString commandName(Command command);
/** For the log and messages: "INVALID_SLOT (35)" */
QString errorName(quint16 error);

inline constexpr quint16 ErrorNotImplemented = 99;
inline constexpr quint16 ErrorAbsentInformation = 101;
inline constexpr quint16 ErrorVmDead = 112;

enum EventKind : quint8
{
    SingleStep = 1,
    Breakpoint = 2,
    Exception = 4,
    ThreadStart = 6,
    ThreadDeath = 7,
    ClassPrepare = 8,
    ClassUnload = 9,
    MethodEntry = 40,
    MethodExit = 41,
    VMStart = 90,
    VMDeath = 99
};

enum SuspendPolicy : quint8
{
    SuspendNone = 0,
    SuspendEventThread = 1,
    SuspendAll = 2
};

enum StepSize : qint32
{
    StepMin = 0,
    StepLine = 1
};

enum StepDepth : qint32
{
    StepInto = 0,
    StepOver = 1,
    StepOut = 2
};

// ---- What replies hold ----

struct VersionInfo
{
    QString description;
    qint32 jdwpMajor = 0;
    qint32 jdwpMinor = 0;
    QString vmVersion;
    QString vmName;
};

struct ClassInfo
{
    quint8 typeTag = 0;
    quint64 typeId = 0;
    QString signature;  // "L$Oracle/Procedure/HR/ADD_RAISE;"
    qint32 status = 0;
};

struct FieldInfo
{
    quint64 id = 0;
    QString name;
    QString signature;
    qint32 modifiers = 0;

    bool isStatic() const
    {
        return (modifiers & 0x0008) != 0;
    }
};

struct MethodInfo
{
    quint64 id = 0;
    QString name;
    QString signature;
    qint32 modifiers = 0;
};

struct LineTable
{
    quint64 start = 0;
    quint64 end = 0;
    struct Line
    {
        quint64 codeIndex = 0;
        qint32 line = 0;
    };
    QList<Line> lines;
};

struct VariableTable
{
    qint32 argumentSlots = 0;
    struct Slot
    {
        quint64 codeIndex = 0;  // where it begins to live
        QString name;
        QString signature;
        quint32 length = 0;  // for how many code indexes
        qint32 slot = 0;
    };
    QList<Slot> variables;
};

struct Frame
{
    quint64 id = 0;
    Location location;
};

struct ThreadStatus
{
    qint32 thread = 0;
    qint32 suspend = 0;
};

struct TypedId
{
    quint8 typeTag = 0;
    quint64 typeId = 0;
};

// ---- Requests ----

/** One condition of an event request */
struct Modifier
{
    enum Kind : quint8
    {
        Count = 1,
        ClassMatch = 5,
        LocationOnly = 7,
        ExceptionOnly = 8,
        Step = 10
    };
    Kind kind = Count;
    qint32 count = 0;                 // Count
    QString pattern;                  // ClassMatch
    Location location;                // LocationOnly
    quint64 exceptionType = 0;        // ExceptionOnly: 0 = every exception
    bool caught = true;
    bool uncaught = true;
    quint64 thread = 0;               // Step
    qint32 size = StepLine;
    qint32 depth = StepOver;

    static Modifier hitCount(qint32 count);
    static Modifier classMatch(const QString &pattern);
    static Modifier at(const Location &location);
    static Modifier exceptions(quint64 type, bool caught, bool uncaught);
    static Modifier step(quint64 thread, qint32 size, qint32 depth);
};

QByteArray requestEventSet(const IdSizes &sizes, EventKind kind, SuspendPolicy policy, const QList<Modifier> &modifiers);
QByteArray requestEventClear(const IdSizes &sizes, EventKind kind, qint32 requestId);
QByteArray requestClassesBySignature(const IdSizes &sizes, const QString &signature);
QByteArray requestCreateString(const IdSizes &sizes, const QString &text);
/** Signature, Fields, Methods, SourceFile */
QByteArray requestOfType(const IdSizes &sizes, quint64 typeId);
/** LineTable, VariableTable */
QByteArray requestOfMethod(const IdSizes &sizes, quint64 typeId, quint64 methodId);
/** ObjectReference.ReferenceType, StringReference.Value, ArrayReference.Length; ThreadReference.Name, Status, FrameCount */
QByteArray requestOfObject(const IdSizes &sizes, quint64 objectId);
QByteArray requestStaticValues(const IdSizes &sizes, quint64 typeId, const QList<quint64> &fields);
QByteArray requestObjectValues(const IdSizes &sizes, quint64 objectId, const QList<quint64> &fields);
QByteArray requestObjectSetValue(const IdSizes &sizes, quint64 objectId, quint64 field, const Value &value);
QByteArray requestArrayValues(const IdSizes &sizes, quint64 arrayId, qint32 first, qint32 length);
/** Frames from start; length -1 for all the rest */
QByteArray requestFrames(const IdSizes &sizes, quint64 thread, qint32 start, qint32 length);
struct SlotRequest
{
    qint32 slot = 0;
    quint8 tag = 'L';
};
QByteArray requestFrameValues(const IdSizes &sizes, quint64 thread, quint64 frame, const QList<SlotRequest> &wanted);

// ---- Replies ----

bool parseVersion(const QByteArray &data, VersionInfo *out);
/** False also for sizes that cannot be (not 1 to 8 bytes) */
bool parseIdSizes(const QByteArray &data, IdSizes *out);
bool parseAllClasses(const QByteArray &data, const IdSizes &sizes, QList<ClassInfo> *out);
/** The signature asked for is not in the reply: the caller knows it */
bool parseClassesBySignature(const QByteArray &data, const IdSizes &sizes, QList<ClassInfo> *out);
bool parseThreads(const QByteArray &data, const IdSizes &sizes, QList<quint64> *out);
bool parseString(const QByteArray &data, QString *out);
bool parseFields(const QByteArray &data, const IdSizes &sizes, QList<FieldInfo> *out);
bool parseMethods(const QByteArray &data, const IdSizes &sizes, QList<MethodInfo> *out);
bool parseLineTable(const QByteArray &data, LineTable *out);
bool parseVariableTable(const QByteArray &data, VariableTable *out);
/** ReferenceType.GetValues, ObjectReference.GetValues, StackFrame.GetValues: a count and tagged values */
bool parseValues(const QByteArray &data, const IdSizes &sizes, QList<Value> *out);
/** ArrayReference.GetValues: untagged when the elements are primitives */
bool parseArrayValues(const QByteArray &data, const IdSizes &sizes, QList<Value> *out);
bool parseFrames(const QByteArray &data, const IdSizes &sizes, QList<Frame> *out);
bool parseThreadStatus(const QByteArray &data, ThreadStatus *out);
bool parseInt(const QByteArray &data, qint32 *out);
bool parseObjectId(const QByteArray &data, const IdSizes &sizes, quint64 *out);
bool parseTypedId(const QByteArray &data, const IdSizes &sizes, TypedId *out);

// ---- Events ----

struct Event
{
    EventKind kind = VMDeath;
    qint32 requestId = 0;
    quint64 thread = 0;
    Location location;       // SingleStep, Breakpoint, Exception, MethodEntry, MethodExit
    ClassInfo prepared;      // ClassPrepare
    QString signature;       // ClassUnload
    Value exception;         // Exception: its object
    Location catchLocation;  // Exception: where it will be caught; all zero if nowhere
    bool caught() const
    {
        return catchLocation.classId != 0;
    }
};

struct Composite
{
    quint8 suspendPolicy = SuspendNone;
    QList<Event> events;
};

/** The data of an Event.Composite command. False if it is not well formed
 * or holds an event of a kind not listed above (its size is not known, so
 * what follows cannot be read); the events before it and the suspend
 * policy are in *out all the same, since the VM may be waiting suspended.
 */
bool parseComposite(const QByteArray &data, const IdSizes &sizes, Composite *out);
}
