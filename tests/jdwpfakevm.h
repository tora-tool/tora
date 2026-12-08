// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

// The database's end of a JDWP conversation, for tests: connects to the
// debugger's port as DBMS_DEBUG_JDWP.CONNECT_TCP does, sends the handshake
// first, and then does what the test tells it. No database is involved.

#include "debugger/todebugjdwpprotocol.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtNetwork/QHostAddress>
#include <QtCore/QEventLoop>
#include <QtCore/QSemaphore>
#include <QtCore/QThread>
#include <QtNetwork/QTcpSocket>

#include <functional>

/** Runs the event loop until the condition holds; false if it did not in time */
inline bool jdwpWaitFor(const std::function<bool()> &condition, int milliseconds = 5000)
{
    QElapsedTimer timer;
    timer.start();
    while (!condition())
    {
        if (timer.elapsed() > milliseconds)
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
    return true;
}

class toJdwpFakeVm : public QObject
{
public:
    /** The id sizes a database has */
    static toJdwp::IdSizes oracleSizes()
    {
        return toJdwp::IdSizes{4, 4, 4, 4, 8};
    }

    explicit toJdwpFakeVm(QObject *parent = nullptr)
        : QObject(parent)
        , m_framer(toJdwp::MaxPacket)
    {
        connect(&m_socket, &QTcpSocket::readyRead, this, [this]() { read(); });
    }

    /** Called for each command the debugger sends, in order; the test
     * answers from it, or later
     */
    std::function<void(const toJdwp::Packet &)> onCommand;

    /** Connects; with handshake, sends it as a database does */
    bool connectTo(quint16 port, bool handshake = true)
    {
        m_socket.connectToHost(QHostAddress(QHostAddress::LocalHost), port);
        if (!m_socket.waitForConnected(3000))
            return false;
        if (handshake)
            raw(QByteArray(toJdwp::Handshake, toJdwp::HandshakeSize));
        return true;
    }

    void raw(const QByteArray &bytes)
    {
        m_socket.write(bytes);
        m_socket.flush();
    }

    void reply(quint32 id, const QByteArray &data = QByteArray(), quint16 error = 0)
    {
        toJdwp::Packet packet;
        packet.id = id;
        packet.reply = true;
        packet.error = error;
        packet.data = data;
        raw(toJdwp::encode(packet));
    }

    /** An Event.Composite command with this data */
    void event(const QByteArray &data)
    {
        toJdwp::Packet packet;
        packet.id = ++m_eventId;
        packet.commandSet = toJdwp::Cmd::EventComposite.set;
        packet.command = toJdwp::Cmd::EventComposite.command;
        packet.data = data;
        raw(toJdwp::encode(packet));
    }

    /** The VMStart a database sends first: suspend all, thread 1 */
    static QByteArray vmStart()
    {
        return QByteArray::fromHex("02000000015a0000000000000001");
    }

    void hangUp()
    {
        m_socket.disconnectFromHost();
    }

    bool connected() const
    {
        return m_socket.state() == QAbstractSocket::ConnectedState;
    }
    /** The debugger answered the handshake */
    bool greeted() const
    {
        return m_greeted;
    }
    /** Every byte the debugger sent, the handshake included */
    qsizetype bytesFromDebugger() const
    {
        return m_received;
    }
    const QList<toJdwp::Packet> &commands() const
    {
        return m_commands;
    }
    /** The debugger sent something that is not the protocol */
    bool confused() const
    {
        return m_framer.state() == toJdwp::Framer::Failed;
    }

private:
    void read()
    {
        const QByteArray bytes = m_socket.readAll();
        m_received += bytes.size();
        const QList<toJdwp::Packet> packets = m_framer.feed(bytes);
        if (m_framer.state() == toJdwp::Framer::Packets)
            m_greeted = true;
        for (const toJdwp::Packet &packet : packets)
        {
            m_commands.append(packet);
            if (onCommand)
                onCommand(packet);
        }
    }

    QTcpSocket m_socket;
    toJdwp::Framer m_framer;
    bool m_greeted = false;
    qsizetype m_received = 0;
    quint32 m_eventId = 0;
    QList<toJdwp::Packet> m_commands;
};

/** A VM in a thread of its own, for a debugger that asks and waits without
 * running its event loop. What is given to the constructor and to post()
 * runs in that thread.
 */
class toJdwpFakeVmThread
{
public:
    toJdwpFakeVmThread(quint16 port, const std::function<void(toJdwpFakeVm &)> &setup, bool handshake = true)
    {
        m_thread = QThread::create([this, port, setup, handshake]() {
            toJdwpFakeVm vm;
            QEventLoop loop;
            m_vm = &vm;
            m_loop = &loop;
            if (setup)
                setup(vm);
            vm.connectTo(port, handshake);
            m_ready.release();
            loop.exec();
            m_vm = nullptr;
        });
        m_thread->start();
        m_ready.acquire();
    }
    ~toJdwpFakeVmThread()
    {
        QMetaObject::invokeMethod(m_loop, [loop = m_loop]() { loop->quit(); }, Qt::QueuedConnection);
        m_thread->wait();
        delete m_thread;
    }

    /** Runs in the VM's thread, after what it is doing */
    void post(const std::function<void(toJdwpFakeVm &)> &what)
    {
        QMetaObject::invokeMethod(m_vm, [vm = m_vm, what]() { what(*vm); }, Qt::QueuedConnection);
    }

    /** The same, and done when this returns: for what the VM has to know
        before the debugger's next packet reaches it */
    void postAndWait(const std::function<void(toJdwpFakeVm &)> &what)
    {
        QMetaObject::invokeMethod(m_vm, [vm = m_vm, what]() { what(*vm); }, Qt::BlockingQueuedConnection);
    }

private:
    QThread *m_thread = nullptr;
    toJdwpFakeVm *m_vm = nullptr;
    QEventLoop *m_loop = nullptr;
    QSemaphore m_ready;
};
