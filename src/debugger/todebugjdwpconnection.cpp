// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "debugger/todebugjdwpconnection.h"

#include "debugger/todebuglog.h"

#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>

#include <algorithm>

using namespace toJdwp;

namespace
{
const QString Who = QStringLiteral("jdwp");

// Connections that have not yet sent the handshake, at one time
const int MaxCandidates = 8;
// Events kept until the id sizes are known. The database sends one.
const int MaxHeld = 32;
// Replies to nothing asked and commands that are not events, before the
// connection is given up
const int MaxStrays = 16;

QString where(const Location &location)
{
    return QStringLiteral("class %1 method %2 line %3").arg(location.classId).arg(location.methodId).arg(location.index);
}

QString describe(const Event &event)
{
    switch (event.kind)
    {
    case VMStart:
        return QStringLiteral("VMStart thread %1").arg(event.thread);
    case VMDeath:
        return QStringLiteral("VMDeath");
    case ThreadStart:
        return QStringLiteral("ThreadStart thread %1").arg(event.thread);
    case ThreadDeath:
        return QStringLiteral("ThreadDeath thread %1").arg(event.thread);
    case SingleStep:
        return QStringLiteral("SingleStep request %1 at %2").arg(event.requestId).arg(where(event.location));
    case Breakpoint:
        return QStringLiteral("Breakpoint request %1 at %2").arg(event.requestId).arg(where(event.location));
    case MethodEntry:
        return QStringLiteral("MethodEntry request %1 at %2").arg(event.requestId).arg(where(event.location));
    case MethodExit:
        return QStringLiteral("MethodExit request %1 at %2").arg(event.requestId).arg(where(event.location));
    case Exception:
        return QStringLiteral("Exception request %1 object %2 at %3, %4")
            .arg(event.requestId)
            .arg(event.exception.bits)
            .arg(where(event.location),
                 event.caught() ? QStringLiteral("caught at ") + where(event.catchLocation) : QStringLiteral("not caught"));
    case ClassPrepare:
        return QStringLiteral("ClassPrepare request %1 class %2 %3")
            .arg(event.requestId)
            .arg(event.prepared.typeId)
            .arg(toDebugLog::cut(event.prepared.signature));
    case ClassUnload:
        return QStringLiteral("ClassUnload %1").arg(toDebugLog::cut(event.signature));
    }
    return QStringLiteral("event %1").arg(int(event.kind));
}

QString describe(const Composite &composite, bool whole)
{
    QStringList events;
    for (const Event &event : composite.events)
        events.append(describe(event));
    return QStringLiteral("suspend %1: %2%3")
        .arg(composite.suspendPolicy == SuspendAll ? QStringLiteral("all")
                 : composite.suspendPolicy == SuspendNone ? QStringLiteral("none") : QStringLiteral("thread"),
             events.isEmpty() ? QStringLiteral("no events") : events.join(QStringLiteral("; ")),
             whole ? QString() : QStringLiteral(" (NOT READ TO ITS END)"));
}

QString address(const QTcpSocket *socket)
{
    return QStringLiteral("%1:%2").arg(socket->peerAddress().toString()).arg(socket->peerPort());
}
}

toDebugJdwpConnection::toDebugJdwpConnection(QObject *parent)
    : QObject(parent)
{
}

toDebugJdwpConnection::~toDebugJdwpConnection() = default;

void toDebugJdwpConnection::setHandshakeTimeout(int milliseconds)
{
    m_handshakeTimeout = milliseconds;
}

bool toDebugJdwpConnection::listen(const QHostAddress &address, quint16 firstPort, quint16 lastPort)
{
    if (m_state != Idle)
    {
        m_error = tr("The debug connection was used before.");
        return false;
    }
    if (lastPort < firstPort)
        lastPort = firstPort;
    m_server = new QTcpServer(this);
    m_server->setMaxPendingConnections(MaxCandidates);
    for (quint32 port = firstPort; port <= lastPort; ++port)
    {
        if (m_server->listen(address, quint16(port)))
        {
            connect(m_server, &QTcpServer::newConnection, this, &toDebugJdwpConnection::accept);
            m_state = Listening;
            m_error.clear();
            TODEBUGLOG(Who, QStringLiteral("listening on %1 port %2").arg(address.toString()).arg(m_server->serverPort()));
            return true;
        }
        m_error = m_server->errorString();
    }
    if (firstPort == lastPort)
        m_error = firstPort ? tr("Cannot listen on %1 port %2: %3").arg(address.toString()).arg(firstPort).arg(m_error)
                            : tr("Cannot listen on %1: %2").arg(address.toString(), m_error);
    else
        m_error = tr("Cannot listen on %1, no port from %2 to %3 is free: %4")
                      .arg(address.toString())
                      .arg(firstPort)
                      .arg(lastPort)
                      .arg(m_error);
    TODEBUGLOG(Who, m_error);
    delete m_server;
    m_server = nullptr;
    return false;
}

quint16 toDebugJdwpConnection::port() const
{
    return m_server ? m_server->serverPort() : quint16(0);
}

void toDebugJdwpConnection::accept()
{
    while (m_server && m_server->hasPendingConnections())
    {
        QTcpSocket *socket = m_server->nextPendingConnection();
        if (!socket)
            break;
        socket->setParent(this);  // not the listener's: that goes when the handshake is done
        if (m_state != Listening || m_candidates.size() >= MaxCandidates)
        {
            TODEBUGLOG(Who, QStringLiteral("connection from %1 refused: too many wait").arg(address(socket)));
            socket->abort();
            socket->deleteLater();
            continue;
        }
        TODEBUGLOG(Who, QStringLiteral("connection from %1").arg(address(socket)));
        Candidate candidate;
        candidate.socket = socket;
        candidate.timer = new QTimer(socket);
        candidate.timer->setSingleShot(true);
        connect(candidate.timer, &QTimer::timeout, this,
                [this, socket]() { dropCandidate(socket, QStringLiteral("no handshake in time")); });
        candidate.timer->start(m_handshakeTimeout);
        m_candidates.insert(socket, candidate);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket]() { candidateReads(socket); });
        connect(socket, &QTcpSocket::disconnected, this,
                [this, socket]() { dropCandidate(socket, QStringLiteral("it went away")); });
        if (socket->bytesAvailable() > 0)
            candidateReads(socket);
    }
}

void toDebugJdwpConnection::candidateReads(QTcpSocket *socket)
{
    auto found = m_candidates.find(socket);
    if (found == m_candidates.end())
        return;
    const QList<Packet> packets = found->framer.feed(socket->readAll());
    switch (found->framer.state())
    {
    case Framer::Failed:
        dropCandidate(socket, found->framer.failure());
        break;
    case Framer::Packets:
        promote(socket, packets);
        break;
    case Framer::AwaitingHandshake:
        break;
    }
}

void toDebugJdwpConnection::dropCandidate(QTcpSocket *socket, const QString &why)
{
    if (!m_candidates.contains(socket))
        return;
    m_candidates.remove(socket);
    TODEBUGLOG(Who, QStringLiteral("connection from %1 dropped: %2").arg(address(socket), why));
    socket->disconnect(this);
    socket->abort();
    socket->deleteLater();  // its timer with it
}

void toDebugJdwpConnection::dropCandidates()
{
    const QList<QTcpSocket *> sockets = m_candidates.keys();
    for (QTcpSocket *socket : sockets)
        dropCandidate(socket, QStringLiteral("not needed any more"));
}

void toDebugJdwpConnection::promote(QTcpSocket *socket, const QList<Packet> &packets)
{
    const Candidate candidate = m_candidates.take(socket);
    delete candidate.timer;
    socket->disconnect(this);
    dropCandidates();
    if (m_server)
    {
        m_server->close();
        m_server->deleteLater();
        m_server = nullptr;
    }

    m_socket = socket;
    m_framer = candidate.framer;
    m_peer = socket->peerAddress();
    m_socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    m_socket->setSocketOption(QAbstractSocket::KeepAliveOption, 1);
    connect(m_socket, &QTcpSocket::readyRead, this, &toDebugJdwpConnection::read);
    connect(m_socket, &QTcpSocket::disconnected, this, [this]() {
        const QPointer<toDebugJdwpConnection> self(this);
        read();  // what it sent before it left
        if (self)
            finish(tr("The database closed the debug connection."));
    });
    m_socket->write(Handshake, HandshakeSize);
    m_state = Open;
    TODEBUGLOG(Who, QStringLiteral("handshake with %1 done, listener closed").arg(address(m_socket)));

    const QPointer<toDebugJdwpConnection> self(this);
    emit opened();
    if (self && m_state == Open)
    {
        m_inbox += packets;
        drain();
    }
}

void toDebugJdwpConnection::setSizes(const IdSizes &sizes)
{
    m_sizes = sizes;
    m_sizesKnown = true;
    const QList<Packet> held = m_held;
    m_held.clear();
    const QPointer<toDebugJdwpConnection> self(this);
    for (const Packet &packet : held)
    {
        if (!self || m_state != Open)
            return;
        takeEvent(packet);
    }
}

quint32 toDebugJdwpConnection::send(Command command, const QByteArray &data, Reply reply)
{
    if (m_state != Open)
    {
        TODEBUGLOG(Who, QStringLiteral("-> %1 not sent: the connection is not open").arg(commandName(command)));
        if (reply)
            QMetaObject::invokeMethod(
                this,
                [reply]() {
                    Answer answer;
                    answer.lost = true;
                    reply(answer);
                },
                Qt::QueuedConnection);
        return 0;
    }
    if (++m_nextId == 0)
        ++m_nextId;
    Packet packet;
    packet.id = m_nextId;
    packet.commandSet = command.set;
    packet.command = command.command;
    packet.data = data;
    Pending pending;
    pending.command = command;
    pending.reply = std::move(reply);
    pending.since.start();
    m_pending.insert(packet.id, pending);
    TODEBUGLOG(Who, QStringLiteral("-> #%1 %2, %3 bytes").arg(packet.id).arg(commandName(command)).arg(data.size()));
    m_socket->write(encode(packet));
    return packet.id;
}

void toDebugJdwpConnection::read()
{
    if (m_state != Open || !m_socket)
        return;
    m_inbox += m_framer.feed(m_socket->readAll());
    const QPointer<toDebugJdwpConnection> self(this);
    drain();
    if (self && m_state == Open && m_framer.state() == Framer::Failed)
    {
        TODEBUGLOG(Who, QStringLiteral("the stream cannot be read: %1").arg(m_framer.failure()));
        finish(tr("The debug connection sent what is not the debugging protocol (%1).").arg(m_framer.failure()));
    }
}

bool toDebugJdwpConnection::pump(int milliseconds)
{
    if (m_state != Open || !m_socket)
        return false;
    const QPointer<toDebugJdwpConnection> self(this);
    if (m_socket->bytesAvailable() == 0)
        m_socket->waitForReadyRead(milliseconds);
    if (!self)
        return false;
    // Not left to the socket's signal: it is not given inside itself, and
    // this may be called from what a packet started
    if (m_state == Open && m_socket && m_socket->state() != QAbstractSocket::ConnectedState)
    {
        read();
        if (self && m_state == Open)
            finish(tr("The database closed the debug connection."));
    }
    else
        read();
    return self && m_state == Open;
}

void toDebugJdwpConnection::drain()
{
    // One list for all: when what a packet starts reads more (pump()), the
    // packets that came with it are taken there, in their order, and not
    // after the later ones
    const QPointer<toDebugJdwpConnection> self(this);
    while (self && m_state == Open && !m_inbox.isEmpty())
    {
        const Packet packet = m_inbox.takeFirst();
        if (packet.reply)
        {
            auto found = m_pending.find(packet.id);
            if (found == m_pending.end())
            {
                stray(QStringLiteral("a reply #%1 to nothing asked").arg(packet.id));
                continue;
            }
            // Taken out before it is called: it may send, or close
            const Pending pending = *found;
            m_pending.erase(found);
            TODEBUGLOG(Who, QStringLiteral("<- #%1 reply to %2, %3%4 bytes, %5 ms")
                                .arg(packet.id)
                                .arg(commandName(pending.command),
                                     packet.error ? errorName(packet.error) + QStringLiteral(", ") : QString())
                                .arg(packet.data.size())
                                .arg(pending.since.elapsed()));
            if (pending.reply)
            {
                Answer answer;
                answer.error = packet.error;
                answer.data = packet.data;
                pending.reply(answer);
            }
        }
        else if (Command{packet.commandSet, packet.command} == Cmd::EventComposite)
            takeEvent(packet);
        else
            stray(QStringLiteral("a command that is not an event (%1)")
                      .arg(commandName(Command{packet.commandSet, packet.command})));
    }
}

void toDebugJdwpConnection::takeEvent(const Packet &packet)
{
    if (!m_sizesKnown)
    {
        if (m_held.size() >= MaxHeld)
        {
            finish(tr("The debug connection sent events without answering."));
            return;
        }
        TODEBUGLOG(Who, QStringLiteral("<- event, %1 bytes, kept until the id sizes are known").arg(packet.data.size()));
        m_held.append(packet);
        return;
    }
    Composite composite;
    const bool whole = parseComposite(packet.data, m_sizes, &composite);
    TODEBUGLOG(Who, QStringLiteral("<- event, %1 bytes, %2").arg(packet.data.size()).arg(describe(composite, whole)));
    emit event(composite, whole);
}

void toDebugJdwpConnection::stray(const QString &what)
{
    ++m_strays;
    TODEBUGLOG(Who, QStringLiteral("<- %1, ignored (%2 of %3)").arg(what).arg(m_strays).arg(MaxStrays));
    if (m_strays >= MaxStrays)
        finish(tr("The debug connection sent what TOra did not ask for."));
}

void toDebugJdwpConnection::close(const QString &why)
{
    finish(why.isEmpty() ? tr("The debug connection was closed.") : why);
}

void toDebugJdwpConnection::finish(const QString &why)
{
    if (m_state == Closed)
        return;
    m_state = Closed;
    TODEBUGLOG(Who, QStringLiteral("closed: %1 (%2 replies owed)").arg(why).arg(m_pending.size()));
    dropCandidates();
    if (m_server)
    {
        m_server->close();
        m_server->deleteLater();
        m_server = nullptr;
    }
    if (m_socket)
    {
        m_socket->disconnect(this);
        m_socket->flush();
        m_socket->abort();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
    m_held.clear();
    m_inbox.clear();

    // Taken out before any is called: a reply may send again
    const QHash<quint32, Pending> owed = m_pending;
    m_pending.clear();
    QList<quint32> ids = owed.keys();
    std::sort(ids.begin(), ids.end());
    const QPointer<toDebugJdwpConnection> self(this);
    Answer answer;
    answer.lost = true;
    for (quint32 id : ids)
    {
        const Reply reply = owed.value(id).reply;
        if (reply)
            reply(answer);
        if (!self)
            return;
    }
    emit closed(why);
}
