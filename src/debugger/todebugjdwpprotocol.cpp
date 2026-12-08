// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "debugger/todebugjdwpprotocol.h"

namespace toJdwp
{
namespace
{
// The least a thing takes on the wire, for checking a count before
// anything is made of it
int locationSize(const IdSizes &sizes)
{
    return 1 + sizes.referenceType + sizes.method + 8;
}

struct Name
{
    Command command;
    const char *name;
};

const Name Names[] = {
    {Cmd::Version, "VirtualMachine.Version"},
    {Cmd::ClassesBySignature, "VirtualMachine.ClassesBySignature"},
    {Cmd::AllClasses, "VirtualMachine.AllClasses"},
    {Cmd::AllThreads, "VirtualMachine.AllThreads"},
    {Cmd::Dispose, "VirtualMachine.Dispose"},
    {Cmd::IDSizes, "VirtualMachine.IDSizes"},
    {Cmd::Suspend, "VirtualMachine.Suspend"},
    {Cmd::Resume, "VirtualMachine.Resume"},
    {Cmd::Exit, "VirtualMachine.Exit"},
    {Cmd::CreateString, "VirtualMachine.CreateString"},
    {Cmd::Capabilities, "VirtualMachine.Capabilities"},
    {Cmd::RefSignature, "ReferenceType.Signature"},
    {Cmd::RefFields, "ReferenceType.Fields"},
    {Cmd::RefMethods, "ReferenceType.Methods"},
    {Cmd::RefGetValues, "ReferenceType.GetValues"},
    {Cmd::RefSourceFile, "ReferenceType.SourceFile"},
    {Cmd::MethodLineTable, "Method.LineTable"},
    {Cmd::MethodVariableTable, "Method.VariableTable"},
    {Cmd::ObjReferenceType, "ObjectReference.ReferenceType"},
    {Cmd::ObjGetValues, "ObjectReference.GetValues"},
    {Cmd::ObjSetValues, "ObjectReference.SetValues"},
    {Cmd::StringValue, "StringReference.Value"},
    {Cmd::ThreadName, "ThreadReference.Name"},
    {Cmd::ThreadStatus, "ThreadReference.Status"},
    {Cmd::ThreadFrames, "ThreadReference.Frames"},
    {Cmd::ThreadFrameCount, "ThreadReference.FrameCount"},
    {Cmd::ArrayLength, "ArrayReference.Length"},
    {Cmd::ArrayGetValues, "ArrayReference.GetValues"},
    {Cmd::EventSet, "EventRequest.Set"},
    {Cmd::EventClear, "EventRequest.Clear"},
    {Cmd::EventClearAllBreakpoints, "EventRequest.ClearAllBreakpoints"},
    {Cmd::FrameGetValues, "StackFrame.GetValues"},
    {Cmd::FrameSetValues, "StackFrame.SetValues"},
    {Cmd::EventComposite, "Event.Composite"},
};

struct ErrorName
{
    quint16 error;
    const char *name;
};

const ErrorName Errors[] = {
    {0, "NONE"},
    {10, "INVALID_THREAD"},
    {11, "INVALID_THREAD_GROUP"},
    {13, "THREAD_NOT_SUSPENDED"},
    {14, "THREAD_SUSPENDED"},
    {15, "THREAD_NOT_ALIVE"},
    {20, "INVALID_OBJECT"},
    {21, "INVALID_CLASS"},
    {22, "CLASS_NOT_PREPARED"},
    {23, "INVALID_METHODID"},
    {24, "INVALID_LOCATION"},
    {25, "INVALID_FIELDID"},
    {30, "INVALID_FRAMEID"},
    {31, "NO_MORE_FRAMES"},
    {32, "OPAQUE_FRAME"},
    {33, "NOT_CURRENT_FRAME"},
    {34, "TYPE_MISMATCH"},
    {35, "INVALID_SLOT"},
    {40, "DUPLICATE"},
    {41, "NOT_FOUND"},
    {50, "INVALID_MONITOR"},
    {51, "NOT_MONITOR_OWNER"},
    {52, "INTERRUPT"},
    {60, "INVALID_CLASS_FORMAT"},
    {99, "NOT_IMPLEMENTED"},
    {100, "NULL_POINTER"},
    {101, "ABSENT_INFORMATION"},
    {102, "INVALID_EVENT_TYPE"},
    {103, "ILLEGAL_ARGUMENT"},
    {110, "OUT_OF_MEMORY"},
    {111, "ACCESS_DENIED"},
    {112, "VM_DEAD"},
    {113, "INTERNAL"},
    {115, "UNATTACHED_THREAD"},
    {500, "INVALID_TAG"},
    {502, "ALREADY_INVOKING"},
    {503, "INVALID_INDEX"},
    {504, "INVALID_LENGTH"},
    {506, "INVALID_STRING"},
    {507, "INVALID_CLASS_LOADER"},
    {508, "INVALID_ARRAY"},
    {509, "TRANSPORT_LOAD"},
    {510, "TRANSPORT_INIT"},
    {511, "NATIVE_METHOD"},
    {512, "INVALID_COUNT"},
};

// The header's parse functions without ids in what they read
const IdSizes NoIds;

bool parseTaggedValues(Reader &reader, QList<Value> *out)
{
    QList<Value> list;
    const quint32 n = reader.count(1);
    for (quint32 i = 0; i < n && reader.ok(); ++i)
        list.append(reader.value());
    if (!reader.ok())
        return false;
    *out = list;
    return true;
}
}

QString commandName(Command command)
{
    for (const Name &name : Names)
        if (name.command == command)
            return QString::fromLatin1(name.name);
    return QStringLiteral("command %1,%2").arg(command.set).arg(command.command);
}

QString errorName(quint16 error)
{
    for (const ErrorName &name : Errors)
        if (name.error == error)
            return QStringLiteral("%1 (%2)").arg(QString::fromLatin1(name.name)).arg(error);
    return QStringLiteral("error %1").arg(error);
}

// ---- Requests ----

Modifier Modifier::hitCount(qint32 count)
{
    Modifier modifier;
    modifier.kind = Count;
    modifier.count = count;
    return modifier;
}

Modifier Modifier::classMatch(const QString &pattern)
{
    Modifier modifier;
    modifier.kind = ClassMatch;
    modifier.pattern = pattern;
    return modifier;
}

Modifier Modifier::at(const Location &location)
{
    Modifier modifier;
    modifier.kind = LocationOnly;
    modifier.location = location;
    return modifier;
}

Modifier Modifier::exceptions(quint64 type, bool caught, bool uncaught)
{
    Modifier modifier;
    modifier.kind = ExceptionOnly;
    modifier.exceptionType = type;
    modifier.caught = caught;
    modifier.uncaught = uncaught;
    return modifier;
}

Modifier Modifier::step(quint64 thread, qint32 size, qint32 depth)
{
    Modifier modifier;
    modifier.kind = Step;
    modifier.thread = thread;
    modifier.size = size;
    modifier.depth = depth;
    return modifier;
}

QByteArray requestEventSet(const IdSizes &sizes, EventKind kind, SuspendPolicy policy, const QList<Modifier> &modifiers)
{
    Writer writer(sizes);
    writer.u8(kind).u8(policy).i32(qint32(modifiers.size()));
    for (const Modifier &modifier : modifiers)
    {
        writer.u8(modifier.kind);
        switch (modifier.kind)
        {
        case Modifier::Count:
            writer.i32(modifier.count);
            break;
        case Modifier::ClassMatch:
            writer.string(modifier.pattern);
            break;
        case Modifier::LocationOnly:
            writer.location(modifier.location);
            break;
        case Modifier::ExceptionOnly:
            writer.referenceTypeId(modifier.exceptionType).boolean(modifier.caught).boolean(modifier.uncaught);
            break;
        case Modifier::Step:
            writer.threadId(modifier.thread).i32(modifier.size).i32(modifier.depth);
            break;
        }
    }
    return writer.data();
}

QByteArray requestEventClear(const IdSizes &sizes, EventKind kind, qint32 requestId)
{
    return Writer(sizes).u8(kind).i32(requestId).data();
}

QByteArray requestClassesBySignature(const IdSizes &sizes, const QString &signature)
{
    return Writer(sizes).string(signature).data();
}

QByteArray requestCreateString(const IdSizes &sizes, const QString &text)
{
    return Writer(sizes).string(text).data();
}

QByteArray requestOfType(const IdSizes &sizes, quint64 typeId)
{
    return Writer(sizes).referenceTypeId(typeId).data();
}

QByteArray requestOfMethod(const IdSizes &sizes, quint64 typeId, quint64 methodId)
{
    return Writer(sizes).referenceTypeId(typeId).methodId(methodId).data();
}

QByteArray requestOfObject(const IdSizes &sizes, quint64 objectId)
{
    return Writer(sizes).objectId(objectId).data();
}

QByteArray requestStaticValues(const IdSizes &sizes, quint64 typeId, const QList<quint64> &fields)
{
    Writer writer(sizes);
    writer.referenceTypeId(typeId).i32(qint32(fields.size()));
    for (quint64 field : fields)
        writer.fieldId(field);
    return writer.data();
}

QByteArray requestObjectValues(const IdSizes &sizes, quint64 objectId, const QList<quint64> &fields)
{
    Writer writer(sizes);
    writer.objectId(objectId).i32(qint32(fields.size()));
    for (quint64 field : fields)
        writer.fieldId(field);
    return writer.data();
}

QByteArray requestObjectSetValue(const IdSizes &sizes, quint64 objectId, quint64 field, const Value &value)
{
    return Writer(sizes).objectId(objectId).i32(1).fieldId(field).untagged(value).data();
}

QByteArray requestArrayValues(const IdSizes &sizes, quint64 arrayId, qint32 first, qint32 length)
{
    return Writer(sizes).objectId(arrayId).i32(first).i32(length).data();
}

QByteArray requestFrames(const IdSizes &sizes, quint64 thread, qint32 start, qint32 length)
{
    return Writer(sizes).threadId(thread).i32(start).i32(length).data();
}

QByteArray requestFrameValues(const IdSizes &sizes, quint64 thread, quint64 frame, const QList<SlotRequest> &wanted)
{
    Writer writer(sizes);
    writer.threadId(thread).frameId(frame).i32(qint32(wanted.size()));
    for (const SlotRequest &one : wanted)
        writer.i32(one.slot).u8(one.tag);
    return writer.data();
}

// ---- Replies ----

bool parseVersion(const QByteArray &data, VersionInfo *out)
{
    Reader reader(data, NoIds);
    VersionInfo info;
    info.description = reader.string();
    info.jdwpMajor = reader.i32();
    info.jdwpMinor = reader.i32();
    info.vmVersion = reader.string();
    info.vmName = reader.string();
    if (!reader.ok())
        return false;
    *out = info;
    return true;
}

bool parseIdSizes(const QByteArray &data, IdSizes *out)
{
    Reader reader(data, NoIds);
    qint32 read[5];
    for (qint32 &one : read)
        one = reader.i32();
    if (!reader.ok())
        return false;
    for (qint32 one : read)
        if (one < 1 || one > 8)
            return false;
    IdSizes sizes;
    sizes.field = read[0];
    sizes.method = read[1];
    sizes.object = read[2];
    sizes.referenceType = read[3];
    sizes.frame = read[4];
    *out = sizes;
    return true;
}

bool parseAllClasses(const QByteArray &data, const IdSizes &sizes, QList<ClassInfo> *out)
{
    Reader reader(data, sizes);
    QList<ClassInfo> list;
    const quint32 n = reader.count(1 + sizes.referenceType + 4 + 4);
    for (quint32 i = 0; i < n && reader.ok(); ++i)
    {
        ClassInfo info;
        info.typeTag = reader.u8();
        info.typeId = reader.referenceTypeId();
        info.signature = reader.string();
        info.status = reader.i32();
        list.append(info);
    }
    if (!reader.ok())
        return false;
    *out = list;
    return true;
}

bool parseClassesBySignature(const QByteArray &data, const IdSizes &sizes, QList<ClassInfo> *out)
{
    Reader reader(data, sizes);
    QList<ClassInfo> list;
    const quint32 n = reader.count(1 + sizes.referenceType + 4);
    for (quint32 i = 0; i < n && reader.ok(); ++i)
    {
        ClassInfo info;
        info.typeTag = reader.u8();
        info.typeId = reader.referenceTypeId();
        info.status = reader.i32();
        list.append(info);
    }
    if (!reader.ok())
        return false;
    *out = list;
    return true;
}

bool parseThreads(const QByteArray &data, const IdSizes &sizes, QList<quint64> *out)
{
    Reader reader(data, sizes);
    QList<quint64> list;
    const quint32 n = reader.count(sizes.object);
    for (quint32 i = 0; i < n && reader.ok(); ++i)
        list.append(reader.threadId());
    if (!reader.ok())
        return false;
    *out = list;
    return true;
}

bool parseString(const QByteArray &data, QString *out)
{
    Reader reader(data, NoIds);
    const QString text = reader.string();
    if (!reader.ok())
        return false;
    *out = text;
    return true;
}

bool parseFields(const QByteArray &data, const IdSizes &sizes, QList<FieldInfo> *out)
{
    Reader reader(data, sizes);
    QList<FieldInfo> list;
    const quint32 n = reader.count(sizes.field + 4 + 4 + 4);
    for (quint32 i = 0; i < n && reader.ok(); ++i)
    {
        FieldInfo info;
        info.id = reader.fieldId();
        info.name = reader.string();
        info.signature = reader.string();
        info.modifiers = reader.i32();
        list.append(info);
    }
    if (!reader.ok())
        return false;
    *out = list;
    return true;
}

bool parseMethods(const QByteArray &data, const IdSizes &sizes, QList<MethodInfo> *out)
{
    Reader reader(data, sizes);
    QList<MethodInfo> list;
    const quint32 n = reader.count(sizes.method + 4 + 4 + 4);
    for (quint32 i = 0; i < n && reader.ok(); ++i)
    {
        MethodInfo info;
        info.id = reader.methodId();
        info.name = reader.string();
        info.signature = reader.string();
        info.modifiers = reader.i32();
        list.append(info);
    }
    if (!reader.ok())
        return false;
    *out = list;
    return true;
}

bool parseLineTable(const QByteArray &data, LineTable *out)
{
    Reader reader(data, NoIds);
    LineTable table;
    table.start = reader.u64();
    table.end = reader.u64();
    const quint32 n = reader.count(8 + 4);
    for (quint32 i = 0; i < n && reader.ok(); ++i)
    {
        LineTable::Line line;
        line.codeIndex = reader.u64();
        line.line = reader.i32();
        table.lines.append(line);
    }
    if (!reader.ok())
        return false;
    *out = table;
    return true;
}

bool parseVariableTable(const QByteArray &data, VariableTable *out)
{
    Reader reader(data, NoIds);
    VariableTable table;
    table.argumentSlots = reader.i32();
    const quint32 n = reader.count(8 + 4 + 4 + 4 + 4);
    for (quint32 i = 0; i < n && reader.ok(); ++i)
    {
        VariableTable::Slot slot;
        slot.codeIndex = reader.u64();
        slot.name = reader.string();
        slot.signature = reader.string();
        slot.length = reader.u32();
        slot.slot = reader.i32();
        table.variables.append(slot);
    }
    if (!reader.ok())
        return false;
    *out = table;
    return true;
}

bool parseValues(const QByteArray &data, const IdSizes &sizes, QList<Value> *out)
{
    Reader reader(data, sizes);
    return parseTaggedValues(reader, out);
}

bool parseArrayValues(const QByteArray &data, const IdSizes &sizes, QList<Value> *out)
{
    Reader reader(data, sizes);
    const quint8 tag = reader.u8();
    if (!reader.ok())
        return false;
    Value kind;
    kind.tag = tag;
    if (kind.isObject())
        return parseTaggedValues(reader, out);
    const int size = valueSize(tag, sizes);
    if (size < 1)  // no such tag; and there are no arrays of void
        return false;
    QList<Value> list;
    const quint32 n = reader.count(size);
    for (quint32 i = 0; i < n && reader.ok(); ++i)
        list.append(reader.untagged(tag));
    if (!reader.ok())
        return false;
    *out = list;
    return true;
}

bool parseFrames(const QByteArray &data, const IdSizes &sizes, QList<Frame> *out)
{
    Reader reader(data, sizes);
    QList<Frame> list;
    const quint32 n = reader.count(sizes.frame + locationSize(sizes));
    for (quint32 i = 0; i < n && reader.ok(); ++i)
    {
        Frame frame;
        frame.id = reader.frameId();
        frame.location = reader.location();
        list.append(frame);
    }
    if (!reader.ok())
        return false;
    *out = list;
    return true;
}

bool parseThreadStatus(const QByteArray &data, ThreadStatus *out)
{
    Reader reader(data, NoIds);
    ThreadStatus status;
    status.thread = reader.i32();
    status.suspend = reader.i32();
    if (!reader.ok())
        return false;
    *out = status;
    return true;
}

bool parseInt(const QByteArray &data, qint32 *out)
{
    Reader reader(data, NoIds);
    const qint32 value = reader.i32();
    if (!reader.ok())
        return false;
    *out = value;
    return true;
}

bool parseObjectId(const QByteArray &data, const IdSizes &sizes, quint64 *out)
{
    Reader reader(data, sizes);
    const quint64 id = reader.objectId();
    if (!reader.ok())
        return false;
    *out = id;
    return true;
}

bool parseTypedId(const QByteArray &data, const IdSizes &sizes, TypedId *out)
{
    Reader reader(data, sizes);
    TypedId id;
    id.typeTag = reader.u8();
    id.typeId = reader.referenceTypeId();
    if (!reader.ok())
        return false;
    *out = id;
    return true;
}

// ---- Events ----

bool parseComposite(const QByteArray &data, const IdSizes &sizes, Composite *out)
{
    Reader reader(data, sizes);
    Composite composite;
    composite.suspendPolicy = reader.u8();
    // An event is at least its kind and its request id
    const quint32 n = reader.count(1 + 4);
    bool good = reader.ok();
    for (quint32 i = 0; good && i < n; ++i)
    {
        Event event;
        const quint8 kind = reader.u8();
        event.requestId = reader.i32();
        switch (kind)
        {
        case VMStart:
        case ThreadStart:
        case ThreadDeath:
            event.thread = reader.threadId();
            break;
        case SingleStep:
        case Breakpoint:
        case MethodEntry:
        case MethodExit:
            event.thread = reader.threadId();
            event.location = reader.location();
            break;
        case Exception:
            event.thread = reader.threadId();
            event.location = reader.location();
            event.exception = reader.value();
            event.catchLocation = reader.location();
            break;
        case ClassPrepare:
            event.thread = reader.threadId();
            event.prepared.typeTag = reader.u8();
            event.prepared.typeId = reader.referenceTypeId();
            event.prepared.signature = reader.string();
            event.prepared.status = reader.i32();
            break;
        case ClassUnload:
            event.signature = reader.string();
            break;
        case VMDeath:
            break;
        default:
            good = false;
            break;
        }
        good = good && reader.ok();
        if (good)
        {
            event.kind = EventKind(kind);
            composite.events.append(event);
        }
    }
    // What was read whole is given even when the rest was not: the caller
    // has to know of a suspension to end it
    *out = composite;
    return good;
}
}
