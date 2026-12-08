// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "debugger/todebugjdwpprotocol.h"

#include <QtCore/QElapsedTimer>
#include <QtCore/QHash>
#include <QtCore/QObject>
#include <QtNetwork/QHostAddress>

#include <functional>

class QTcpServer;
class QTcpSocket;
class QTimer;

/** The debugger's end of a JDWP conversation: listens, takes the one
 * connection the database makes, and after the handshake sends commands,
 * gives each reply to whoever asked, and announces the events.
 *
 * It lives in one thread (the engine's) and is driven by that thread's
 * event loop: nothing here blocks, and a reply is waited for as long as it
 * takes (the database answers a Suspend only when the SQL statement it is
 * in returns).
 *
 * The port is open to whatever can reach it, so:
 *  - only what sends the handshake becomes the connection. Something else
 *    that connects (a port scanner, a browser) is dropped, gets no byte
 *    from TOra, and the listener goes on waiting for the database; one that
 *    connects and says nothing is dropped after the handshake timeout;
 *  - once the handshake is done the listener is closed: there is no second
 *    connection;
 *  - what arrives is read by the bounds-checked readers of the wire and
 *    protocol layers; a stream that breaks the framing, replies to
 *    questions never asked, or commands other than events end the
 *    connection.
 * A reply or a signal may send, close() or deleteLater() the connection;
 * it may not delete it.
 *
 * It cannot tell a database from a program that speaks the protocol as a
 * database would. Such a peer learns the names in the requests (units,
 * owners) and can show the user wrong values; it is given nothing to run
 * and TOra runs nothing for it. Listening on the address the database is
 * to call, and not on every interface, is the engine's part.
 */
class toDebugJdwpConnection : public QObject
{
    Q_OBJECT

public:
    enum State
    {
        Idle,
        Listening,
        Open,
        Closed
    };

    struct Answer
    {
        /** The connection ended before the reply came (or was not open) */
        bool lost = false;
        quint16 error = 0;
        QByteArray data;

        bool ok() const
        {
            return !lost && error == 0;
        }
    };
    using Reply = std::function<void(const Answer &)>;

    explicit toDebugJdwpConnection(QObject *parent = nullptr);
    /** Replies still owed are not given: nothing is called from here */
    ~toDebugJdwpConnection() override;

    /** For a connection that says nothing; before listen(). Default 10 s. */
    void setHandshakeTimeout(int milliseconds);

    /** Listens on the first free port from firstPort to lastPort; 0 for any
     * port the system gives. False with errorString() if none could be had.
     */
    bool listen(const QHostAddress &address, quint16 firstPort = 0, quint16 lastPort = 0);
    quint16 port() const;
    QString errorString() const
    {
        return m_error;
    }

    State state() const
    {
        return m_state;
    }
    /** Who connected; null before */
    QHostAddress peer() const
    {
        return m_peer;
    }

    /** The id sizes the VM gave. Until they are set, events that arrive are
     * held (the database sends VMStart before it is asked anything), and
     * given, in order, when they are.
     */
    void setSizes(const toJdwp::IdSizes &sizes);
    const toJdwp::IdSizes &sizes() const
    {
        return m_sizes;
    }
    bool sizesKnown() const
    {
        return m_sizesKnown;
    }

    /** Sends a command. The reply is given later, from the event loop,
     * never from inside send(): once, with the answer or with lost. Returns
     * the packet's id, 0 when the connection is not open.
     */
    quint32 send(toJdwp::Command command, const QByteArray &data = QByteArray(), Reply reply = Reply());

    /** For asking and waiting in one place: waits up to so long for bytes
     * and takes them (replies are given, events announced) without running
     * the event loop. False when the connection is not open (any more).
     */
    bool pump(int milliseconds);

    /** Ends it: the socket and the listener are closed, every reply owed is
     * given as lost, closed() is emitted. Not while the VM is suspended,
     * unless the database session is to die (ORA-30687).
     */
    void close(const QString &why = QString());

signals:
    /** The handshake is done: commands can be sent */
    void opened();
    /** whole is false when the composite could not be read to its end: the
     * events before the bad one and the suspend policy are in it
     */
    void event(const toJdwp::Composite &composite, bool whole);
    /** Once; why is for the log and the user */
    void closed(const QString &why);

private:
    struct Candidate
    {
        QTcpSocket *socket = nullptr;
        QTimer *timer = nullptr;
        toJdwp::Framer framer;
    };
    struct Pending
    {
        toJdwp::Command command;
        Reply reply;
        QElapsedTimer since;
    };

    void accept();
    void candidateReads(QTcpSocket *socket);
    void dropCandidate(QTcpSocket *socket, const QString &why);
    void dropCandidates();
    void promote(QTcpSocket *socket, const QList<toJdwp::Packet> &packets);
    void read();
    void drain();
    void takeEvent(const toJdwp::Packet &packet);
    void stray(const QString &what);
    void finish(const QString &why);

    State m_state = Idle;
    QString m_error;
    int m_handshakeTimeout = 10000;
    QTcpServer *m_server = nullptr;
    QHash<QTcpSocket *, Candidate> m_candidates;
    QTcpSocket *m_socket = nullptr;
    QHostAddress m_peer;
    toJdwp::Framer m_framer;
    toJdwp::IdSizes m_sizes;
    bool m_sizesKnown = false;
    QList<toJdwp::Packet> m_held;
    QList<toJdwp::Packet> m_inbox;
    quint32 m_nextId = 0;
    QHash<quint32, Pending> m_pending;
    int m_strays = 0;
};
