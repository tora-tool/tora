// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The JDWP commands, replies and events: requests byte for byte as the
// protocol lays them out, replies read back, and replies that are cut
// short, lie about a count or carry an unknown tag refused whole.

#include "debugger/todebugjdwpprotocol.h"

#include <QtCore/QRandomGenerator>

#include <iostream>

namespace
{
int failures = 0;

void check(bool ok, const QString &what)
{
    if (!ok)
    {
        std::cout << "FAILED: " << what.toStdString() << "\n";
        ++failures;
    }
}

using namespace toJdwp;

const IdSizes Oracle{4, 4, 4, 4, 8};  // what the database reports

QByteArray hex(const char *text)
{
    return QByteArray::fromHex(QByteArray(text));
}

Location place(quint64 type, quint64 method, quint64 index)
{
    Location location;
    location.typeTag = 1;
    location.classId = type;
    location.methodId = method;
    location.index = index;
    return location;
}

/** Every proper prefix of a good reply is refused, and *out is left as it was */
template <typename Out, typename Parse>
void checkTruncations(const QByteArray &good, Parse parse, const QString &what)
{
    for (qsizetype length = 0; length < good.size(); ++length)
    {
        Out out{};
        if (parse(good.left(length), &out))
        {
            check(false, QStringLiteral("%1: taken when cut to %2 of %3 bytes").arg(what).arg(length).arg(good.size()));
            return;
        }
    }
}

void requests()
{
    // Written out by hand from the protocol's tables, with the database's id sizes
    check(requestEventSet(Oracle, ClassPrepare, SuspendAll, {Modifier::classMatch(QStringLiteral("$Oracle.*"))})
              == hex("08 02 00000001 05 00000009 244f7261636c652e2a"),
          QStringLiteral("EventRequest.Set, class prepare with a pattern"));
    check(requestEventSet(Oracle, Breakpoint, SuspendAll, {Modifier::at(place(0x21, 0x07, 12))})
              == hex("02 02 00000001 07 01 00000021 00000007 000000000000000c"),
          QStringLiteral("EventRequest.Set, breakpoint at a location"));
    check(requestEventSet(Oracle, SingleStep, SuspendAll,
                          {Modifier::step(1, StepLine, StepOver), Modifier::hitCount(1)})
              == hex("01 02 00000002 0a 00000001 00000001 00000001 01 00000001"),
          QStringLiteral("EventRequest.Set, one step over"));
    check(requestEventSet(Oracle, Exception, SuspendAll, {Modifier::exceptions(0, true, false)})
              == hex("04 02 00000001 08 00000000 01 00"),
          QStringLiteral("EventRequest.Set, exceptions"));
    check(requestEventSet(Oracle, ThreadStart, SuspendNone, {}) == hex("06 00 00000000"),
          QStringLiteral("EventRequest.Set without modifiers"));
    check(requestEventClear(Oracle, Breakpoint, 9) == hex("02 00000009"), QStringLiteral("EventRequest.Clear"));
    check(requestClassesBySignature(Oracle, QStringLiteral("LX;")) == hex("00000003 4c583b"),
          QStringLiteral("ClassesBySignature"));
    check(requestCreateString(Oracle, QString::fromUtf8("\xc3\xa9")) == hex("00000002 c3a9"),
          QStringLiteral("CreateString counts bytes of UTF-8"));
    check(requestOfType(Oracle, 0x1234) == hex("00001234"), QStringLiteral("a type's id"));
    check(requestOfMethod(Oracle, 0x12, 0x34) == hex("00000012 00000034"), QStringLiteral("a method's ids"));
    check(requestOfObject(Oracle, 0x55) == hex("00000055"), QStringLiteral("an object's id"));
    check(requestStaticValues(Oracle, 3, {7, 8}) == hex("00000003 00000002 00000007 00000008"),
          QStringLiteral("ReferenceType.GetValues"));
    check(requestObjectValues(Oracle, 3, {7}) == hex("00000003 00000001 00000007"),
          QStringLiteral("ObjectReference.GetValues"));
    check(requestObjectSetValue(Oracle, 3, 7, Value{'s', 0x99}) == hex("00000003 00000001 00000007 00000099"),
          QStringLiteral("ObjectReference.SetValues sends the value without its tag"));
    check(requestObjectSetValue(Oracle, 3, 7, Value{'I', 0xfffffffe}) == hex("00000003 00000001 00000007 fffffffe"),
          QStringLiteral("ObjectReference.SetValues, an int"));
    check(requestArrayValues(Oracle, 4, 0, 10) == hex("00000004 00000000 0000000a"),
          QStringLiteral("ArrayReference.GetValues"));
    check(requestFrames(Oracle, 1, 0, -1) == hex("00000001 00000000 ffffffff"), QStringLiteral("ThreadReference.Frames"));
    check(requestFrameValues(Oracle, 1, 0x100, {{0, 'L'}, {3, 'I'}})
              == hex("00000001 0000000000000100 00000002 00000000 4c 00000003 49"),
          QStringLiteral("StackFrame.GetValues"));

    // Other id sizes go through the same code
    const IdSizes wide;
    check(requestOfMethod(wide, 0x12, 0x34) == hex("0000000000000012 0000000000000034"),
          QStringLiteral("ids of eight bytes"));
}

void replies()
{
    {
        const QByteArray good = hex("00000003 4f7261 00000001 00000000 00000002 3233 00000001 58");
        VersionInfo info;
        check(parseVersion(good, &info) && info.description == QLatin1String("Ora") && info.jdwpMajor == 1
                  && info.jdwpMinor == 0 && info.vmVersion == QLatin1String("23") && info.vmName == QLatin1String("X"),
              QStringLiteral("Version"));
        checkTruncations<VersionInfo>(good, parseVersion, QStringLiteral("Version"));
    }
    {
        const QByteArray good = hex("00000004 00000004 00000004 00000004 00000008");
        IdSizes sizes;
        check(parseIdSizes(good, &sizes) && sizes.field == 4 && sizes.method == 4 && sizes.object == 4
                  && sizes.referenceType == 4 && sizes.frame == 8,
              QStringLiteral("IDSizes"));
        checkTruncations<IdSizes>(good, parseIdSizes, QStringLiteral("IDSizes"));
        IdSizes kept = Oracle;
        check(!parseIdSizes(hex("00000004 00000004 00000000 00000004 00000008"), &kept) && kept.object == 4,
              QStringLiteral("IDSizes: a size of nothing refused"));
        check(!parseIdSizes(hex("00000004 00000004 00000004 00000010 00000008"), &kept),
              QStringLiteral("IDSizes: a size of sixteen refused"));
        check(!parseIdSizes(hex("00000004 ffffffff 00000004 00000004 00000008"), &kept),
              QStringLiteral("IDSizes: a negative size refused"));
    }
    {
        // Two classes; the signature is the sample schema's
        const QByteArray name = QByteArrayLiteral("L$Oracle/Procedure/HR/ADD_JOB_HISTORY;");
        QByteArray good = hex("00000002 01 00000021") + hex("00000026") + name + hex("00000007");
        good += hex("01 00000022 00000002 4c3b 00000003");
        QList<ClassInfo> classes;
        check(name.size() == 0x26 && parseAllClasses(good, Oracle, &classes) && classes.size() == 2
                  && classes[0].typeTag == 1 && classes[0].typeId == 0x21
                  && classes[0].signature == QString::fromLatin1(name) && classes[0].status == 7
                  && classes[1].typeId == 0x22 && classes[1].signature == QLatin1String("L;"),
              QStringLiteral("AllClasses"));
        checkTruncations<QList<ClassInfo>>(
            good, [](const QByteArray &data, QList<ClassInfo> *out) { return parseAllClasses(data, Oracle, out); },
            QStringLiteral("AllClasses"));

        // A count no reply of this size could hold: refused before a list is made
        QList<ClassInfo> kept;
        kept.append(ClassInfo());
        check(!parseAllClasses(hex("7fffffff 01 00000021"), Oracle, &kept) && kept.size() == 1,
              QStringLiteral("AllClasses: a count beyond the data refused, the list untouched"));
        check(!parseAllClasses(hex("ffffffff"), Oracle, &kept), QStringLiteral("AllClasses: a count of four thousand million"));
        // A string whose length runs past the end
        check(!parseAllClasses(hex("00000001 01 00000021 000000ff 4c3b 00000007"), Oracle, &kept),
              QStringLiteral("AllClasses: a string longer than the data"));
        check(parseAllClasses(hex("00000000"), Oracle, &kept) && kept.isEmpty(), QStringLiteral("AllClasses: none"));
    }
    {
        QList<ClassInfo> classes;
        check(parseClassesBySignature(hex("00000001 01 00000021 00000007"), Oracle, &classes) && classes.size() == 1
                  && classes[0].typeId == 0x21 && classes[0].status == 7,
              QStringLiteral("ClassesBySignature"));
    }
    {
        QList<quint64> threads;
        check(parseThreads(hex("00000001 00000001"), Oracle, &threads) && threads == QList<quint64>{1},
              QStringLiteral("AllThreads"));
        check(!parseThreads(hex("00000002 00000001"), Oracle, &threads), QStringLiteral("AllThreads: one short"));
    }
    {
        QString text;
        check(parseString(hex("00000002 c3a9"), &text) && text == QString::fromUtf8("\xc3\xa9"),
              QStringLiteral("a string"));
        check(parseString(hex("00000000"), &text) && text.isEmpty(), QStringLiteral("an empty string"));
        check(!parseString(hex("80000000 41"), &text), QStringLiteral("a string of a negative length"));
    }
    {
        const QByteArray good = hex("00000002"
                                    "0000000a 00000006 5f76616c7565 00000002 4c3b 00000000"
                                    "0000000b 00000001 58 00000001 49 00000008");
        QList<FieldInfo> fields;
        check(parseFields(good, Oracle, &fields) && fields.size() == 2 && fields[0].id == 10
                  && fields[0].name == QLatin1String("_value") && fields[0].signature == QLatin1String("L;")
                  && !fields[0].isStatic() && fields[1].id == 11 && fields[1].isStatic(),
              QStringLiteral("Fields"));
        checkTruncations<QList<FieldInfo>>(
            good, [](const QByteArray &data, QList<FieldInfo> *out) { return parseFields(data, Oracle, out); },
            QStringLiteral("Fields"));
        QList<MethodInfo> methods;
        check(parseMethods(good, Oracle, &methods) && methods.size() == 2 && methods[1].id == 11
                  && methods[1].name == QLatin1String("X"),
              QStringLiteral("Methods"));
    }
    {
        const QByteArray good = hex("0000000000000001 0000000000000009 00000002"
                                    "0000000000000003 00000003"
                                    "0000000000000005 00000005");
        LineTable table;
        check(parseLineTable(good, &table) && table.start == 1 && table.end == 9 && table.lines.size() == 2
                  && table.lines[1].codeIndex == 5 && table.lines[1].line == 5,
              QStringLiteral("LineTable"));
        checkTruncations<LineTable>(good, parseLineTable, QStringLiteral("LineTable"));
        check(!parseLineTable(hex("0000000000000001 0000000000000009 10000000"), &table) && table.lines.size() == 2,
              QStringLiteral("LineTable: a count beyond the data, the table untouched"));
    }
    {
        const QByteArray good = hex("00000001 00000001"
                                    "0000000000000002 00000001 41 00000002 4c3b 00000007 00000003");
        VariableTable table;
        check(parseVariableTable(good, &table) && table.argumentSlots == 1 && table.variables.size() == 1
                  && table.variables[0].codeIndex == 2 && table.variables[0].name == QLatin1String("A")
                  && table.variables[0].length == 7 && table.variables[0].slot == 3,
              QStringLiteral("VariableTable"));
        checkTruncations<VariableTable>(good, parseVariableTable, QStringLiteral("VariableTable"));
    }
    {
        const QByteArray good = hex("00000003 4c 00000031 49 fffffffe 5a 01");
        QList<Value> values;
        check(parseValues(good, Oracle, &values) && values.size() == 3 && values[0] == Value{'L', 0x31}
                  && values[1] == Value{'I', 0xfffffffe} && values[2] == Value{'Z', 1},
              QStringLiteral("tagged values"));
        checkTruncations<QList<Value>>(
            good, [](const QByteArray &data, QList<Value> *out) { return parseValues(data, Oracle, out); },
            QStringLiteral("tagged values"));
        check(!parseValues(hex("00000001 51 00000031"), Oracle, &values) && values.size() == 3,
              QStringLiteral("a value of a tag that does not exist refused"));
    }
    {
        QList<Value> values;
        check(parseArrayValues(hex("4c 00000002 4c 00000031 73 00000032"), Oracle, &values) && values.size() == 2
                  && values[0] == Value{'L', 0x31} && values[1] == Value{'s', 0x32},
              QStringLiteral("an array of objects: each with its tag"));
        check(parseArrayValues(hex("49 00000002 00000005 00000006"), Oracle, &values) && values.size() == 2
                  && values[1] == Value{'I', 6},
              QStringLiteral("an array of ints: no tags"));
        check(!parseArrayValues(hex("49 00000003 00000005 00000006"), Oracle, &values) && values.size() == 2,
              QStringLiteral("an array one int short"));
        check(!parseArrayValues(hex("56 7fffffff"), Oracle, &values), QStringLiteral("an array of void refused"));
        check(!parseArrayValues(hex("51 00000000"), Oracle, &values), QStringLiteral("an array of an unknown tag refused"));
        check(!parseArrayValues(QByteArray(), Oracle, &values), QStringLiteral("an array reply of nothing"));
    }
    {
        const QByteArray good = hex("00000002"
                                    "0000000000000100 01 00000021 00000007 000000000000000c"
                                    "0000000000000101 01 00000022 00000001 0000000000000002");
        QList<Frame> frames;
        check(parseFrames(good, Oracle, &frames) && frames.size() == 2 && frames[0].id == 0x100
                  && frames[0].location == place(0x21, 7, 12) && frames[1].location == place(0x22, 1, 2),
              QStringLiteral("Frames"));
        checkTruncations<QList<Frame>>(
            good, [](const QByteArray &data, QList<Frame> *out) { return parseFrames(data, Oracle, out); },
            QStringLiteral("Frames"));
    }
    {
        ThreadStatus status;
        check(parseThreadStatus(hex("00000001 00000001"), &status) && status.thread == 1 && status.suspend == 1,
              QStringLiteral("ThreadReference.Status"));
        check(!parseThreadStatus(hex("00000001 000000"), &status), QStringLiteral("ThreadReference.Status cut"));
        qint32 number = 0;
        check(parseInt(hex("0000002a"), &number) && number == 42, QStringLiteral("an int"));
        check(!parseInt(hex("0000"), &number) && number == 42, QStringLiteral("an int cut"));
        quint64 id = 0;
        check(parseObjectId(hex("00000031"), Oracle, &id) && id == 0x31, QStringLiteral("an object id"));
        check(!parseObjectId(hex("000031"), Oracle, &id), QStringLiteral("an object id cut"));
        TypedId typed;
        check(parseTypedId(hex("01 00000021"), Oracle, &typed) && typed.typeTag == 1 && typed.typeId == 0x21,
              QStringLiteral("ObjectReference.ReferenceType"));
        check(!parseTypedId(hex("01 000000"), Oracle, &typed), QStringLiteral("ObjectReference.ReferenceType cut"));
    }
}

void events()
{
    {
        // What a database sends first
        Composite composite;
        check(parseComposite(hex("02 00000001 5a 00000000 00000001"), Oracle, &composite)
                  && composite.suspendPolicy == SuspendAll && composite.events.size() == 1
                  && composite.events[0].kind == VMStart && composite.events[0].thread == 1,
              QStringLiteral("VM start"));
    }
    {
        const QByteArray name = QByteArrayLiteral("L$Oracle/Package/HR/EMP_PKG;");
        const QByteArray good = hex("02 00000003"
                                    "08 00000002 00000001 01 00000021 0000001c")
            + name
            + hex("00000007"
                  "02 00000009 00000001 01 00000021 00000007 000000000000000c"
                  "04 00000003 00000001 01 00000021 00000007 000000000000000e 4c 00000041"
                  "01 00000021 00000007 0000000000000018");
        Composite composite;
        check(name.size() == 0x1c && parseComposite(good, Oracle, &composite) && composite.events.size() == 3,
              QStringLiteral("class prepare, breakpoint and exception in one composite"));
        if (composite.events.size() == 3)
        {
            const Event &prepare = composite.events[0];
            check(prepare.kind == ClassPrepare && prepare.requestId == 2 && prepare.thread == 1
                      && prepare.prepared.typeId == 0x21 && prepare.prepared.signature == QString::fromLatin1(name)
                      && prepare.prepared.status == 7,
                  QStringLiteral("class prepare read"));
            const Event &hit = composite.events[1];
            check(hit.kind == Breakpoint && hit.requestId == 9 && hit.location == place(0x21, 7, 12),
                  QStringLiteral("breakpoint read"));
            const Event &raised = composite.events[2];
            check(raised.kind == Exception && raised.location == place(0x21, 7, 14)
                      && raised.exception == Value{'L', 0x41} && raised.caught()
                      && raised.catchLocation == place(0x21, 7, 0x18),
                  QStringLiteral("exception read, with where it is caught"));
        }
        // Cut anywhere it is refused, and never reports more events than were whole
        for (qsizetype length = 0; length < good.size(); ++length)
        {
            Composite cut;
            if (parseComposite(good.left(length), Oracle, &cut) || cut.events.size() > 2)
            {
                check(false, QStringLiteral("composite cut to %1 bytes").arg(length));
                break;
            }
        }
    }
    {
        // Nowhere to be caught: a location of zeros
        Composite composite;
        check(parseComposite(hex("02 00000001"
                                 "04 00000003 00000001 01 00000021 00000007 000000000000000e 4c 00000041"
                                 "00 00000000 00000000 0000000000000000"),
                             Oracle, &composite)
                  && composite.events.size() == 1 && !composite.events[0].caught(),
              QStringLiteral("an exception nothing catches"));
    }
    {
        Composite composite;
        check(parseComposite(hex("02 00000004"
                                 "06 00000004 00000001"
                                 "07 00000005 00000001"
                                 "01 0000000a 00000001 01 00000021 00000007 000000000000000d"
                                 "63 00000000"),
                             Oracle, &composite)
                  && composite.events.size() == 4 && composite.events[0].kind == ThreadStart
                  && composite.events[1].kind == ThreadDeath && composite.events[2].kind == SingleStep
                  && composite.events[2].location.index == 13 && composite.events[3].kind == VMDeath,
              QStringLiteral("thread start and death, a step, VM death"));
        check(parseComposite(hex("00 00000001 09 00000000 00000002 4c3b"), Oracle, &composite)
                  && composite.events.size() == 1 && composite.events[0].kind == ClassUnload
                  && composite.events[0].signature == QLatin1String("L;"),
              QStringLiteral("class unload"));
    }
    {
        // An event of a kind this does not read: refused, but the suspension
        // and the event before it are known
        Composite composite;
        check(!parseComposite(hex("02 00000002"
                                  "02 00000009 00000001 01 00000021 00000007 000000000000000c"
                                  "14 00000001 00000001"),
                              Oracle, &composite)
                  && composite.suspendPolicy == SuspendAll && composite.events.size() == 1
                  && composite.events[0].kind == Breakpoint,
              QStringLiteral("an unknown event kind"));
        check(!parseComposite(hex("02 7fffffff 5a 00000000 00000001"), Oracle, &composite) && composite.events.isEmpty()
                  && composite.suspendPolicy == SuspendAll,
              QStringLiteral("a composite with a count beyond its data"));
        check(!parseComposite(QByteArray(), Oracle, &composite), QStringLiteral("a composite of nothing"));
        check(parseComposite(hex("00 00000000"), Oracle, &composite) && composite.events.isEmpty(),
              QStringLiteral("a composite of no events"));
    }
}

void names()
{
    check(commandName(Cmd::Resume) == QLatin1String("VirtualMachine.Resume"), QStringLiteral("a command's name"));
    check(commandName(Cmd::EventComposite) == QLatin1String("Event.Composite"), QStringLiteral("the event command's name"));
    check(commandName(Command{3, 7}) == QLatin1String("command 3,7"), QStringLiteral("a command without a name"));
    check(errorName(35) == QLatin1String("INVALID_SLOT (35)"), QStringLiteral("an error's name"));
    check(errorName(99) == QLatin1String("NOT_IMPLEMENTED (99)"), QStringLiteral("the error the database gives most"));
    check(errorName(9999) == QLatin1String("error 9999"), QStringLiteral("an error without a name"));
}

/** Random bytes through every parser, with random id sizes: nothing may
 * crash, read past the end (the sanitizer build says) or build a list
 * larger than the data it came from. */
void noise()
{
    QRandomGenerator random(20261208);
    for (int round = 0; round < 20000; ++round)
    {
        IdSizes sizes;
        sizes.field = 1 + int(random.bounded(8));
        sizes.method = 1 + int(random.bounded(8));
        sizes.object = 1 + int(random.bounded(8));
        sizes.referenceType = 1 + int(random.bounded(8));
        sizes.frame = 1 + int(random.bounded(8));
        QByteArray data(int(random.bounded(96)), Qt::Uninitialized);
        for (char &byte : data)
            // Mostly small numbers, so that counts and lengths are often plausible
            byte = random.bounded(4) ? char(random.bounded(6)) : char(random.bounded(256));
        const qsizetype size = data.size();

        VersionInfo version;
        parseVersion(data, &version);
        IdSizes read;
        if (parseIdSizes(data, &read))
            check(read.valid(), QStringLiteral("noise: id sizes taken that are not valid"));
        QList<ClassInfo> classes;
        parseAllClasses(data, sizes, &classes);
        check(classes.size() <= size, QStringLiteral("noise: more classes than bytes"));
        parseClassesBySignature(data, sizes, &classes);
        check(classes.size() <= size, QStringLiteral("noise: more classes by signature than bytes"));
        QList<quint64> threads;
        parseThreads(data, sizes, &threads);
        check(threads.size() <= size, QStringLiteral("noise: more threads than bytes"));
        QString text;
        parseString(data, &text);
        QList<FieldInfo> fields;
        parseFields(data, sizes, &fields);
        check(fields.size() <= size, QStringLiteral("noise: more fields than bytes"));
        QList<MethodInfo> methods;
        parseMethods(data, sizes, &methods);
        check(methods.size() <= size, QStringLiteral("noise: more methods than bytes"));
        LineTable lines;
        parseLineTable(data, &lines);
        check(lines.lines.size() <= size, QStringLiteral("noise: more lines than bytes"));
        VariableTable variables;
        parseVariableTable(data, &variables);
        check(variables.variables.size() <= size, QStringLiteral("noise: more variables than bytes"));
        QList<Value> values;
        parseValues(data, sizes, &values);
        check(values.size() <= size, QStringLiteral("noise: more values than bytes"));
        parseArrayValues(data, sizes, &values);
        check(values.size() <= size, QStringLiteral("noise: more array values than bytes"));
        QList<Frame> frames;
        parseFrames(data, sizes, &frames);
        check(frames.size() <= size, QStringLiteral("noise: more frames than bytes"));
        ThreadStatus status;
        parseThreadStatus(data, &status);
        qint32 number;
        parseInt(data, &number);
        quint64 id;
        parseObjectId(data, sizes, &id);
        TypedId typed;
        parseTypedId(data, sizes, &typed);
        Composite composite;
        parseComposite(data, sizes, &composite);
        check(composite.events.size() <= size, QStringLiteral("noise: more events than bytes"));
    }
}
}

int main()
{
    requests();
    replies();
    events();
    names();
    noise();
    if (failures)
    {
        std::cout << failures << " failure(s)\n";
        return 1;
    }
    std::cout << "jdwp protocol: all passed\n";
    return 0;
}
