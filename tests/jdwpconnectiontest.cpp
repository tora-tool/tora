// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The debugger's JDWP connection against a scripted VM on the loopback
// interface: who gets in, what is done with replies and events, and how it
// ends. No database.

#include "debugger/todebugjdwpconnection.h"
#include "debugger/todebuglog.h"
#include "jdwpfakevm.h"

#include <QtCore/QCoreApplication>
#include <QtNetwork/QTcpServer>

#include <iostream>
#include <memory>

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
using Answer = toDebugJdwpConnection::Answer;

const QHostAddress Loopback(QHostAddress::LocalHost);

struct Watch
{
    explicit Watch(toDebugJdwpConnection *connection)
    {
        QObject::connect(connection, &toDebugJdwpConnection::opened, connection, [this]() { ++opened; });
        QObject::connect(connection, &toDebugJdwpConnection::closed, connection, [this](const QString &why) {
            ++closed;
            reason = why;
        });
        QObject::connect(connection, &toDebugJdwpConnection::event, connection,
                         [this](const Composite &composite, bool whole) {
                             events.append(composite);
                             wholes.append(whole);
                         });
    }
    int opened = 0;
    int closed = 0;
    QString reason;
    QList<Composite> events;
    QList<bool> wholes;
};

/** A connection, open, with a VM that has the database's id sizes */
struct Pair
{
    Pair()
        : watch(&connection)
    {
        connection.listen(Loopback);
        vm.connectTo(connection.port());
        jdwpWaitFor([this]() { return watch.opened == 1 && vm.greeted(); });
        connection.setSizes(toJdwpFakeVm::oracleSizes());
    }
    toDebugJdwpConnection connection;
    Watch watch;
    toJdwpFakeVm vm;
};

void listening()
{
    toDebugJdwpConnection first;
    check(first.state() == toDebugJdwpConnection::Idle && first.port() == 0, QStringLiteral("idle before it listens"));
    check(first.listen(Loopback) && first.port() != 0 && first.state() == toDebugJdwpConnection::Listening,
          QStringLiteral("listens on a port the system gives"));

    toDebugJdwpConnection second;
    check(!second.listen(Loopback, first.port()) && second.state() == toDebugJdwpConnection::Idle
              && second.errorString().contains(QString::number(first.port())),
          QStringLiteral("a port in use is refused, and named: ") + second.errorString());

    // A range: the taken port is passed over (the next may be taken by
    // something else on this machine, so a few are given)
    toDebugJdwpConnection third;
    const quint16 last = quint16(qMin(65535, first.port() + 20));
    check(third.listen(Loopback, first.port(), last) && third.port() > first.port() && third.port() <= last,
          QStringLiteral("a range gives its first free port"));
    check(!third.listen(Loopback), QStringLiteral("it listens once"));
}

void strangersStayOut()
{
    toDebugJdwpConnection connection;
    Watch watch(&connection);
    connection.setHandshakeTimeout(300);
    check(connection.listen(Loopback), QStringLiteral("listens"));
    const quint16 port = connection.port();

    // Something that is not a database
    toJdwpFakeVm browser;
    check(browser.connectTo(port, false), QStringLiteral("a stranger reaches the port"));
    browser.raw(QByteArrayLiteral("GET / HTTP/1.1\r\nHost: localhost\r\n\r\n"));
    check(jdwpWaitFor([&]() { return !browser.connected(); }), QStringLiteral("what does not send the handshake is dropped"));
    check(browser.bytesFromDebugger() == 0, QStringLiteral("and was sent nothing"));

    // Almost the handshake
    toJdwpFakeVm almost;
    almost.connectTo(port, false);
    almost.raw(QByteArrayLiteral("JDWP-Handshakf"));
    check(jdwpWaitFor([&]() { return !almost.connected(); }) && almost.bytesFromDebugger() == 0,
          QStringLiteral("a handshake wrong in its last byte is dropped"));

    // One that says nothing, and one that stops halfway
    toJdwpFakeVm silent;
    silent.connectTo(port, false);
    toJdwpFakeVm half;
    half.connectTo(port, false);
    half.raw(QByteArrayLiteral("JDWP-Hand"));
    QElapsedTimer timer;
    timer.start();
    check(jdwpWaitFor([&]() { return !silent.connected() && !half.connected(); }, 3000) && timer.elapsed() >= 250,
          QStringLiteral("a connection that does not finish the handshake is dropped after the timeout"));
    check(silent.bytesFromDebugger() == 0 && half.bytesFromDebugger() == 0, QStringLiteral("both were sent nothing"));

    check(connection.state() == toDebugJdwpConnection::Listening && watch.opened == 0 && watch.closed == 0,
          QStringLiteral("none of them counted: still listening"));

    // More than are let wait at once: the listener is still there after
    QList<toJdwpFakeVm *> crowd;
    for (int i = 0; i < 12; ++i)
    {
        crowd.append(new toJdwpFakeVm);
        crowd.last()->connectTo(port, false);
    }
    check(jdwpWaitFor([&]() {
        for (toJdwpFakeVm *one : crowd)
            if (one->connected())
                return false;
        return true;
    }, 4000),
          QStringLiteral("a crowd of silent connections is dropped"));
    qDeleteAll(crowd);

    // The database
    toJdwpFakeVm vm;
    check(vm.connectTo(port), QStringLiteral("the database connects"));
    check(jdwpWaitFor([&]() { return watch.opened == 1 && vm.greeted(); }), QStringLiteral("the handshake is answered"));
    check(vm.bytesFromDebugger() == HandshakeSize, QStringLiteral("with the handshake and nothing more"));
    check(connection.state() == toDebugJdwpConnection::Open && connection.peer() == Loopback,
          QStringLiteral("open, and the peer is known"));

    // Nobody else after it
    QTcpSocket late;
    late.connectToHost(Loopback, port);
    check(!late.waitForConnected(500) || jdwpWaitFor([&]() { return late.state() != QAbstractSocket::ConnectedState; }, 1000),
          QStringLiteral("the listener is closed once the database is in"));
    check(connection.port() == 0, QStringLiteral("no port any more"));
}

void firstEventWaitsForTheSizes()
{
    toDebugJdwpConnection connection;
    Watch watch(&connection);
    connection.listen(Loopback);
    toJdwpFakeVm vm;
    vm.onCommand = [&](const Packet &packet) {
        if (Command{packet.commandSet, packet.command} == Cmd::IDSizes)
            vm.reply(packet.id, QByteArray::fromHex("0000000400000004000000040000000400000008"));
    };
    // As the database does: handshake and VMStart, before it is asked anything
    vm.connectTo(connection.port(), false);
    vm.raw(QByteArray(Handshake, HandshakeSize) + [&]() {
        Packet packet;
        packet.id = 1;
        packet.commandSet = 64;
        packet.command = 100;
        packet.data = toJdwpFakeVm::vmStart();
        return encode(packet);
    }());
    check(jdwpWaitFor([&]() { return watch.opened == 1; }), QStringLiteral("opened"));
    jdwpWaitFor([]() { return false; }, 100);
    check(watch.events.isEmpty() && !connection.sizesKnown(), QStringLiteral("VMStart is kept while the id sizes are not known"));

    bool answered = false;
    connection.send(Cmd::IDSizes, QByteArray(), [&](const Answer &answer) {
        IdSizes sizes;
        check(answer.ok() && parseIdSizes(answer.data, &sizes), QStringLiteral("IDSizes answered"));
        connection.setSizes(sizes);
        answered = true;
    });
    check(jdwpWaitFor([&]() { return answered; }), QStringLiteral("the reply came"));
    check(watch.events.size() == 1 && watch.wholes.value(0) && watch.events[0].suspendPolicy == SuspendAll
              && watch.events[0].events.size() == 1 && watch.events[0].events[0].kind == VMStart
              && watch.events[0].events[0].thread == 1,
          QStringLiteral("VMStart is given once the sizes are set, read with them"));
    check(connection.sizes().object == 4 && connection.sizes().frame == 8, QStringLiteral("the sizes are kept"));
}

void repliesFindTheirQuestions()
{
    Pair pair;
    QList<Packet> asked;
    pair.vm.onCommand = [&](const Packet &packet) { asked.append(packet); };

    QStringList order;
    const quint32 suspend = pair.connection.send(Cmd::Suspend, QByteArray(), [&](const Answer &answer) {
        order.append(QStringLiteral("suspend"));
        check(answer.ok() && answer.data.isEmpty(), QStringLiteral("Suspend answered"));
    });
    const quint32 version = pair.connection.send(Cmd::Version, QByteArray(), [&](const Answer &answer) {
        order.append(QStringLiteral("version"));
        check(answer.ok() && answer.data == QByteArrayLiteral("v"), QStringLiteral("Version got its own data"));
    });
    const quint32 newer = pair.connection.send(Command{1, 17}, QByteArray(), [&](const Answer &answer) {
        order.append(QStringLiteral("capabilities"));
        check(!answer.ok() && !answer.lost && answer.error == ErrorNotImplemented,
              QStringLiteral("an error reply is given as the error"));
    });
    pair.connection.send(Cmd::Resume);  // nobody waits for this one
    check(suspend != 0 && version != suspend && newer != version, QStringLiteral("each command has its id"));
    check(order.isEmpty(), QStringLiteral("nothing is answered from inside send()"));
    check(jdwpWaitFor([&]() { return asked.size() == 4; }), QStringLiteral("the VM got four commands"));
    check(asked.value(0).commandSet == 1 && asked.value(0).command == 8 && !asked.value(0).reply
              && asked.value(1).command == 1 && asked.value(2).command == 17 && asked.value(3).command == 9,
          QStringLiteral("as they were sent"));

    // Answered backwards, the Suspend last and late (as when the target is in SQL)
    pair.vm.reply(asked.value(3).id);
    pair.vm.reply(newer, QByteArray(), ErrorNotImplemented);
    pair.vm.reply(version, QByteArrayLiteral("v"));
    check(jdwpWaitFor([&]() { return order.size() == 2; }), QStringLiteral("two replies"));
    jdwpWaitFor([]() { return false; }, 300);
    check(order.size() == 2 && pair.connection.state() == toDebugJdwpConnection::Open,
          QStringLiteral("a reply that takes long is waited for: no timeout"));
    pair.vm.reply(suspend);
    check(jdwpWaitFor([&]() { return order.size() == 3; })
              && order == QStringList({QStringLiteral("capabilities"), QStringLiteral("version"), QStringLiteral("suspend")}),
          QStringLiteral("each reply went to its question, in the order they came"));

    // A reply may ask the next question
    int depth = 0;
    std::function<void(const Answer &)> again = [&](const Answer &answer) {
        if (answer.ok() && ++depth < 50)
            pair.connection.send(Cmd::AllThreads, QByteArray(), again);
    };
    pair.vm.onCommand = [&](const Packet &packet) { pair.vm.reply(packet.id); };
    pair.connection.send(Cmd::AllThreads, QByteArray(), again);
    check(jdwpWaitFor([&]() { return depth == 50; }), QStringLiteral("fifty questions, each asked from the reply before"));
    check(!pair.vm.confused() && pair.watch.closed == 0, QStringLiteral("and the VM understood all of it"));
}

void eventsArrive()
{
    Pair pair;
    // A breakpoint, in two halves of a write, then bytes one at a time
    Packet packet;
    packet.id = 7;
    packet.commandSet = 64;
    packet.command = 100;
    packet.data = QByteArray::fromHex("0200000001" "02000000090000000101000000210000000700" "0000000000000c");
    const QByteArray bytes = encode(packet);
    pair.vm.raw(bytes.left(9));
    jdwpWaitFor([]() { return false; }, 50);
    check(pair.watch.events.isEmpty(), QStringLiteral("half an event is no event"));
    pair.vm.raw(bytes.mid(9));
    check(jdwpWaitFor([&]() { return pair.watch.events.size() == 1; }), QStringLiteral("the event came"));
    if (pair.watch.events.size() == 1)
    {
        const Composite &composite = pair.watch.events[0];
        check(pair.watch.wholes[0] && composite.events.size() == 1 && composite.events[0].kind == Breakpoint
                  && composite.events[0].requestId == 9 && composite.events[0].location.classId == 0x21
                  && composite.events[0].location.index == 12,
              QStringLiteral("and reads as the breakpoint it is"));
    }
    for (char byte : bytes)
        pair.vm.raw(QByteArray(1, byte));
    check(jdwpWaitFor([&]() { return pair.watch.events.size() == 2; }), QStringLiteral("an event sent a byte at a time"));

    // One that cannot be read to its end is still told, marked
    pair.vm.event(QByteArray::fromHex("0200000002" "02000000090000000101000000210000000700" "0000000000000c" "1400000001"));
    check(jdwpWaitFor([&]() { return pair.watch.events.size() == 3; }) && !pair.watch.wholes.value(2)
              && pair.watch.events.value(2).suspendPolicy == SuspendAll && pair.watch.events.value(2).events.size() == 1,
          QStringLiteral("an event with an unknown kind in it: told, marked, with what could be read"));
    check(pair.connection.state() == toDebugJdwpConnection::Open, QStringLiteral("the connection stays open for the engine to resume"));
}

void askingAndWaiting()
{
    // The VM in a thread of its own: the debugger waits without its event loop
    toDebugJdwpConnection connection;
    Watch watch(&connection);
    connection.listen(Loopback);
    toJdwpFakeVmThread vm(connection.port(), [](toJdwpFakeVm &it) {
        it.onCommand = [&it](const Packet &packet) {
            if (packet.command != 8)  // the Suspend is answered later
                it.reply(packet.id, QByteArray::number(packet.command));
        };
    });
    check(jdwpWaitFor([&]() { return watch.opened == 1; }), QStringLiteral("opened"));
    connection.setSizes(toJdwpFakeVm::oracleSizes());

    QStringList order;
    const auto ask = [&](Command command) {
        auto got = std::make_shared<QByteArray>();
        auto done = std::make_shared<bool>(false);
        connection.send(command, QByteArray(), [got, done](const Answer &answer) {
            *got = answer.lost ? QByteArrayLiteral("lost") : answer.data;
            *done = true;
        });
        QElapsedTimer timer;
        timer.start();
        while (!*done && timer.elapsed() < 5000)
            if (!connection.pump(100))
                break;
        return *done ? *got : QByteArrayLiteral("never");
    };
    check(ask(Cmd::Version) == QByteArrayLiteral("1") && ask(Cmd::AllThreads) == QByteArrayLiteral("4"),
          QStringLiteral("a question is answered while its asker waits, the event loop not running"));

    // From inside what an event started, with more behind the event in the
    // same read: nothing overtakes anything
    QObject::connect(&connection, &toDebugJdwpConnection::event, &connection, [&](const Composite &composite, bool) {
        const int request = composite.events.value(0).requestId;
        order.append(QStringLiteral("event %1").arg(request));
        if (request == 1)
            order.append(QStringLiteral("asked ") + QString::fromLatin1(ask(Cmd::AllClasses)));
    });
    const quint32 suspend = connection.send(Cmd::Suspend, QByteArray(), [&](const Answer &) { order.append(QStringLiteral("suspend")); });
    const auto step = [](int request) {
        Packet packet;
        packet.id = 100 + request;
        packet.commandSet = 64;
        packet.command = 100;
        packet.data = QByteArray::fromHex("0200000001" "01") + QByteArray::fromHex(QByteArray::number(request).rightJustified(8, '0'))
            + QByteArray::fromHex("00000001" "01" "00000021" "00000007" "0000000000000005");
        return encode(packet);
    };
    Packet late;
    late.id = suspend;
    late.reply = true;
    const QByteArray together = step(1) + encode(late) + step(2);
    jdwpWaitFor([]() { return false; }, 100);  // the Suspend is with the VM
    vm.post([together](toJdwpFakeVm &it) { it.raw(together); });
    check(jdwpWaitFor([&]() { return order.size() == 4; }), QStringLiteral("all four came"));
    check(order == QStringList({QStringLiteral("event 1"), QStringLiteral("suspend"), QStringLiteral("event 2"), QStringLiteral("asked 3")}),
          QStringLiteral("what came with the event is taken in its order while the event's handler waits: ") + order.join(QStringLiteral(", ")));

    // The database goes while an answer is waited for
    vm.postAndWait([](toJdwpFakeVm &it) { it.onCommand = [&it](const Packet &) { it.hangUp(); }; });
    QElapsedTimer timer;
    timer.start();
    check(ask(Cmd::Version) == QByteArrayLiteral("lost") && timer.elapsed() < 3000 && watch.closed == 1,
          QStringLiteral("the wait ends when the database goes: the answer is lost"));
    check(!connection.pump(10), QStringLiteral("nothing to wait for on a closed connection"));
}

void endings()
{
    {
        // The database goes away with questions open
        Pair pair;
        QStringList lost;
        for (int i = 0; i < 3; ++i)
            pair.connection.send(Cmd::Resume, QByteArray(), [&lost, i](const Answer &answer) {
                if (answer.lost && !answer.ok())
                    lost.append(QString::number(i));
            });
        check(jdwpWaitFor([&]() { return pair.vm.commands().size() == 3; }), QStringLiteral("three sent"));
        pair.vm.hangUp();
        check(jdwpWaitFor([&]() { return pair.watch.closed == 1; }), QStringLiteral("closed is told"));
        check(lost == QStringList({QStringLiteral("0"), QStringLiteral("1"), QStringLiteral("2")}),
              QStringLiteral("every open question is answered as lost, in order"));
        check(pair.connection.state() == toDebugJdwpConnection::Closed && !pair.watch.reason.isEmpty(),
              QStringLiteral("closed, with a reason: ") + pair.watch.reason);

        // Asking after the end
        bool late = false;
        check(pair.connection.send(Cmd::Resume, QByteArray(), [&](const Answer &answer) { late = answer.lost; }) == 0 && !late,
              QStringLiteral("a command after the end is not sent, and not answered from inside send()"));
        check(jdwpWaitFor([&]() { return late; }), QStringLiteral("it is answered as lost from the event loop"));
        pair.connection.close();
        jdwpWaitFor([]() { return false; }, 50);
        check(pair.watch.closed == 1, QStringLiteral("closed is told once"));
    }
    {
        // What the database sent just before it left is not lost
        Pair pair;
        bool answered = false;
        pair.vm.onCommand = [&](const Packet &packet) {
            pair.vm.reply(packet.id, QByteArrayLiteral("last words"));
            pair.vm.event(QByteArray::fromHex("00000000016300000000"));  // VMDeath
            pair.vm.hangUp();
        };
        pair.connection.send(Cmd::Dispose, QByteArray(), [&](const Answer &answer) {
            answered = answer.ok() && answer.data == QByteArrayLiteral("last words");
        });
        check(jdwpWaitFor([&]() { return pair.watch.closed == 1; }) && answered && pair.watch.events.size() == 1
                  && pair.watch.events.value(0).events.value(0).kind == VMDeath,
              QStringLiteral("a reply and VMDeath sent before the hang-up are both read"));
    }
    {
        // TOra ends it
        Pair pair;
        bool lost = false;
        pair.connection.send(Cmd::Suspend, QByteArray(), [&](const Answer &answer) { lost = answer.lost; });
        pair.connection.close(QStringLiteral("enough"));
        check(lost && pair.watch.closed == 1 && pair.watch.reason == QLatin1String("enough"),
              QStringLiteral("close() answers what is open and says why"));
        check(jdwpWaitFor([&]() { return !pair.vm.connected(); }), QStringLiteral("the VM sees the connection go"));
    }
    {
        // Not the protocol: a packet shorter than its own header
        Pair pair;
        bool lost = false;
        pair.connection.send(Cmd::Suspend, QByteArray(), [&](const Answer &answer) { lost = answer.lost; });
        pair.vm.raw(QByteArray::fromHex("00000005aabbccdd00"));
        check(jdwpWaitFor([&]() { return pair.watch.closed == 1; }) && lost
                  && pair.connection.state() == toDebugJdwpConnection::Closed,
              QStringLiteral("a stream that breaks the framing ends the connection: ") + pair.watch.reason);
    }
    {
        // A packet said to be larger than any is taken
        Pair pair;
        pair.vm.raw(QByteArray::fromHex("7fffffff0000000100"));
        check(jdwpWaitFor([&]() { return pair.watch.closed == 1; }),
              QStringLiteral("a packet of two thousand megabytes ends the connection before any of it is kept"));
    }
    {
        // Replies to nothing, and commands that are not events
        Pair pair;
        pair.vm.reply(999);
        Packet command;
        command.id = 5;
        command.commandSet = 1;
        command.command = 10;  // "Exit", sent the wrong way
        pair.vm.raw(encode(command));
        jdwpWaitFor([]() { return false; }, 100);
        check(pair.watch.closed == 0 && pair.watch.events.isEmpty() && pair.vm.bytesFromDebugger() == HandshakeSize,
              QStringLiteral("a stray reply and a command from the VM are ignored and not answered"));
        for (int i = 0; i < 40; ++i)
            pair.vm.reply(1000 + i);
        check(jdwpWaitFor([&]() { return pair.watch.closed == 1; }), QStringLiteral("many of them end the connection"));
    }
    {
        // Events before the sizes are asked for, without end
        toDebugJdwpConnection connection;
        Watch watch(&connection);
        connection.listen(Loopback);
        toJdwpFakeVm vm;
        vm.connectTo(connection.port());
        jdwpWaitFor([&]() { return watch.opened == 1; });
        for (int i = 0; i < 100; ++i)
            vm.event(toJdwpFakeVm::vmStart());
        check(jdwpWaitFor([&]() { return watch.closed == 1; }) && watch.events.isEmpty(),
              QStringLiteral("a flood of events before any answer ends the connection"));
    }
    {
        // A reply's owner closes the connection in the middle of a batch
        Pair pair;
        int after = 0;
        pair.connection.send(Cmd::Version, QByteArray(), [&](const Answer &) { pair.connection.close(); });
        pair.connection.send(Cmd::AllThreads, QByteArray(), [&](const Answer &answer) {
            if (!answer.lost)
                ++after;
        });
        check(jdwpWaitFor([&]() { return pair.vm.commands().size() == 2; }), QStringLiteral("two sent"));
        Packet first;
        first.id = pair.vm.commands().value(0).id;
        first.reply = true;
        Packet second = first;
        second.id = pair.vm.commands().value(1).id;
        pair.vm.raw(encode(first) + encode(second) + QByteArray::fromHex("0000000f00000009004064") + toJdwpFakeVm::vmStart().left(4));
        check(jdwpWaitFor([&]() { return pair.watch.closed == 1; }) && after == 0 && pair.watch.events.isEmpty(),
              QStringLiteral("what came in the same read after a close() is not given"));
    }
    {
        // A reply's owner is done with the connection
        auto *connection = new toDebugJdwpConnection;
        connection->listen(Loopback);
        toJdwpFakeVm vm;
        vm.connectTo(connection->port());
        bool open = false;
        QObject::connect(connection, &toDebugJdwpConnection::opened, connection, [&]() { open = true; });
        jdwpWaitFor([&]() { return open; });
        vm.onCommand = [&](const Packet &packet) { vm.reply(packet.id); };
        bool gone = false;
        QObject::connect(connection, &QObject::destroyed, [&]() { gone = true; });
        connection->send(Cmd::Version, QByteArray(), [&](const Answer &) { connection->deleteLater(); });
        connection->send(Cmd::Version);
        check(jdwpWaitFor([&]() { return gone && !vm.connected(); }),
              QStringLiteral("deleteLater() from a reply: the connection goes, the VM sees it"));
    }
    {
        // Deleted while it listens, with something waiting
        auto *connection = new toDebugJdwpConnection;
        connection->listen(Loopback);
        toJdwpFakeVm silent;
        silent.connectTo(connection->port(), false);
        jdwpWaitFor([]() { return false; }, 50);
        delete connection;
        check(jdwpWaitFor([&]() { return !silent.connected(); }), QStringLiteral("deleted while listening: what waited is let go"));
    }
}

void logged()
{
    QStringList lines;
    toDebugLog::setSink([&](const QString &line) { lines.append(line); });
    toDebugLog::setEnabled(true);
    {
        Pair pair;
        pair.vm.onCommand = [&](const Packet &packet) { pair.vm.reply(packet.id, QByteArray(), 99); };
        bool done = false;
        pair.connection.send(Command{1, 17}, QByteArray(), [&](const Answer &) { done = true; });
        jdwpWaitFor([&]() { return done; });
        pair.vm.event(toJdwpFakeVm::vmStart());
        jdwpWaitFor([&]() { return pair.watch.events.size() == 1; });
        pair.connection.close();
    }
    toDebugLog::setEnabled(false);
    toDebugLog::setSink({});
    const QString all = lines.join(QLatin1Char('\n'));
    check(all.contains(QLatin1String("listening on 127.0.0.1 port")) && all.contains(QLatin1String("handshake with 127.0.0.1"))
              && all.contains(QLatin1String("-> #1 command 1,17, 0 bytes"))
              && all.contains(QLatin1String("<- #1 reply to command 1,17, NOT_IMPLEMENTED (99), 0 bytes"))
              && all.contains(QLatin1String("suspend all: VMStart thread 1")) && all.contains(QLatin1String("closed:")),
          QStringLiteral("the log names what was sent and what came:\n") + all);
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    listening();
    strangersStayOut();
    firstEventWaitsForTheSizes();
    repliesFindTheirQuestions();
    eventsArrive();
    askingAndWaiting();
    endings();
    logged();
    if (failures)
    {
        std::cout << failures << " failure(s)\n";
        return 1;
    }
    std::cout << "jdwp connection: all passed\n";
    return 0;
}
