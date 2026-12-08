// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

// The Java Debug Wire Protocol as bytes: the handshake, packets, and the
// reading and writing of what is in them. No sockets and no threads here.
//
// Everything read comes from the network. The database is expected at the
// other end, but whoever reaches the port may connect, so nothing here
// trusts a length or a count it is given: a packet has a size limit, a
// reader never goes past the end of its packet, and a count is checked
// against the bytes that are left before anything is made of it. A reader
// that was asked for more than there is stays failed and gives zeros; the
// caller looks at ok() once, after reading.

#include <QtCore/QByteArray>
#include <QtCore/QList>
#include <QtCore/QString>

namespace toJdwp
{
/** What both sides send first */
inline constexpr char Handshake[] = "JDWP-Handshake";
inline constexpr int HandshakeSize = 14;
inline constexpr int HeaderSize = 11;
inline constexpr quint8 ReplyFlag = 0x80;
/** The largest packet taken. The database's are a few kilobytes; a class
 * list of a large schema may reach hundreds. */
inline constexpr quint32 MaxPacket = 16 * 1024 * 1024;

struct Packet
{
    quint32 id = 0;
    bool reply = false;
    quint8 commandSet = 0;  // of a command
    quint8 command = 0;
    quint16 error = 0;  // of a reply
    QByteArray data;

    bool operator==(const Packet &other) const = default;
};

/** The packet as it is sent */
QByteArray encode(const Packet &packet);

/** Bytes as they arrive, cut into packets.
 *
 * It begins by expecting the handshake and fails at the first byte that
 * is not the handshake's (something else has connected). After it, packets:
 * one whose length is less than a header or more than the limit fails the
 * stream. A failed framer takes nothing more.
 */
class Framer
{
public:
    enum State
    {
        AwaitingHandshake,
        Packets,
        Failed
    };

    explicit Framer(quint32 maxPacket = MaxPacket);

    /** Takes the bytes and gives the packets now complete */
    QList<Packet> feed(const QByteArray &bytes);

    State state() const
    {
        return m_state;
    }
    /** Why it failed, for the log and the user */
    QString failure() const
    {
        return m_failure;
    }
    /** Bytes of an incomplete packet (or handshake) held */
    qsizetype pending() const
    {
        return m_buffer.size();
    }

private:
    void fail(const QString &why);

    quint32 m_maxPacket;
    State m_state = AwaitingHandshake;
    QString m_failure;
    QByteArray m_buffer;
};

/** How many bytes the VM's ids take (VirtualMachine.IDSizes) */
struct IdSizes
{
    int field = 8;
    int method = 8;
    int object = 8;
    int referenceType = 8;
    int frame = 8;

    /** Each from 1 to 8 */
    bool valid() const;
};

struct Location
{
    quint8 typeTag = 0;  // 1 class, 2 interface, 3 array
    quint64 classId = 0;
    quint64 methodId = 0;
    quint64 index = 0;

    bool operator==(const Location &other) const = default;
};

/** A value with its tag: a primitive's bits, or an object's id */
struct Value
{
    quint8 tag = 0;
    quint64 bits = 0;

    bool isObject() const;
    bool operator==(const Value &other) const = default;
};

/** The bytes a value of this tag takes, the tag not counted; -1 for a tag that does not exist */
int valueSize(quint8 tag, const IdSizes &sizes);

/** Reads a packet's data, never past its end */
class Reader
{
public:
    Reader(const QByteArray &data, const IdSizes &sizes);

    quint8 u8();
    quint16 u16();
    quint32 u32();
    quint64 u64();
    qint32 i32();
    bool boolean();

    quint64 objectId();
    quint64 referenceTypeId();
    quint64 methodId();
    quint64 fieldId();
    quint64 frameId();
    quint64 threadId()
    {
        return objectId();
    }

    /** A length and that many bytes of UTF-8 */
    QString string();
    Location location();
    /** A tag and the value of it */
    Value value();
    /** The value of a tag given elsewhere (the elements of an array of primitives) */
    Value untagged(quint8 tag);

    /** A count of things that take at least so many bytes each: fails,
     * and gives 0, if that many cannot be in what is left */
    quint32 count(int atLeastBytesEach);

    /** False once anything was asked for that was not there */
    bool ok() const
    {
        return m_ok;
    }
    bool atEnd() const
    {
        return m_at == m_data.size();
    }
    qsizetype remaining() const
    {
        return m_data.size() - m_at;
    }

private:
    bool take(qsizetype bytes);
    quint64 number(int bytes);

    QByteArray m_data;
    IdSizes m_sizes;
    qsizetype m_at = 0;
    bool m_ok = true;
};

/** Writes a packet's data */
class Writer
{
public:
    explicit Writer(const IdSizes &sizes);

    Writer &u8(quint8 value);
    Writer &u16(quint16 value);
    Writer &u32(quint32 value);
    Writer &u64(quint64 value);
    Writer &i32(qint32 value);
    Writer &boolean(bool value);

    Writer &objectId(quint64 id);
    Writer &referenceTypeId(quint64 id);
    Writer &methodId(quint64 id);
    Writer &fieldId(quint64 id);
    Writer &frameId(quint64 id);
    Writer &threadId(quint64 id)
    {
        return objectId(id);
    }

    Writer &string(const QString &text);
    Writer &location(const Location &location);
    Writer &value(const Value &value);
    Writer &untagged(const Value &value);

    QByteArray data() const
    {
        return m_data;
    }

private:
    Writer &number(quint64 value, int bytes);

    IdSizes m_sizes;
    QByteArray m_data;
};
}
