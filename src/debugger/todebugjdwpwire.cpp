// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "debugger/todebugjdwpwire.h"

#include <QtCore/QCoreApplication>

namespace toJdwp
{
namespace
{
QString tr(const char *text)
{
    return QCoreApplication::translate("toJdwp", text);
}

quint32 bigEndian32(const char *at)
{
    const auto *bytes = reinterpret_cast<const unsigned char *>(at);
    return (quint32(bytes[0]) << 24) | (quint32(bytes[1]) << 16) | (quint32(bytes[2]) << 8) | quint32(bytes[3]);
}

void append32(QByteArray &to, quint32 value)
{
    to.append(char(value >> 24));
    to.append(char(value >> 16));
    to.append(char(value >> 8));
    to.append(char(value));
}
}

QByteArray encode(const Packet &packet)
{
    QByteArray bytes;
    bytes.reserve(HeaderSize + packet.data.size());
    append32(bytes, quint32(HeaderSize + packet.data.size()));
    append32(bytes, packet.id);
    if (packet.reply)
    {
        bytes.append(char(ReplyFlag));
        bytes.append(char(packet.error >> 8));
        bytes.append(char(packet.error));
    }
    else
    {
        bytes.append(char(0));
        bytes.append(char(packet.commandSet));
        bytes.append(char(packet.command));
    }
    bytes.append(packet.data);
    return bytes;
}

// ---- Framer ----

Framer::Framer(quint32 maxPacket)
    : m_maxPacket(maxPacket < quint32(HeaderSize) ? quint32(HeaderSize) : maxPacket)
{
}

void Framer::fail(const QString &why)
{
    m_state = Failed;
    m_failure = why;
    m_buffer.clear();
}

QList<Packet> Framer::feed(const QByteArray &bytes)
{
    QList<Packet> packets;
    if (m_state == Failed)
        return packets;
    qsizetype from = 0;
    if (m_state == AwaitingHandshake)
    {
        // Byte by byte against the handshake: what is not it is refused at
        // once, without waiting for 14 bytes of it
        while (from < bytes.size() && m_buffer.size() < HandshakeSize)
        {
            if (bytes.at(from) != Handshake[m_buffer.size()])
            {
                fail(tr("What connected did not begin with the debugger handshake: it is not a database's debug connection."));
                return packets;
            }
            m_buffer.append(bytes.at(from));
            ++from;
        }
        if (m_buffer.size() < HandshakeSize)
            return packets;
        m_buffer.clear();
        m_state = Packets;
    }
    // At most one packet's bytes are ever held: the rest is taken as it completes
    while (from < bytes.size())
    {
        if (m_buffer.size() < 4)
        {
            const qsizetype want = qMin<qsizetype>(4 - m_buffer.size(), bytes.size() - from);
            m_buffer.append(bytes.constData() + from, want);
            from += want;
            if (m_buffer.size() < 4)
                break;
        }
        const quint32 length = bigEndian32(m_buffer.constData());
        if (length < quint32(HeaderSize))
        {
            fail(tr("A debug packet gave its length as %1 bytes, less than its own header.").arg(length));
            return packets;
        }
        if (length > m_maxPacket)
        {
            fail(tr("A debug packet of %1 bytes was announced; more than %2 are not taken.").arg(length).arg(m_maxPacket));
            return packets;
        }
        const qsizetype want = qMin<qsizetype>(qsizetype(length) - m_buffer.size(), bytes.size() - from);
        m_buffer.append(bytes.constData() + from, want);
        from += want;
        if (m_buffer.size() < qsizetype(length))
            break;
        Packet packet;
        packet.id = bigEndian32(m_buffer.constData() + 4);
        const auto flags = quint8(m_buffer.at(8));
        packet.reply = (flags & ReplyFlag) != 0;
        if (packet.reply)
            packet.error = quint16((quint8(m_buffer.at(9)) << 8) | quint8(m_buffer.at(10)));
        else
        {
            packet.commandSet = quint8(m_buffer.at(9));
            packet.command = quint8(m_buffer.at(10));
        }
        packet.data = m_buffer.mid(HeaderSize);
        packets.append(packet);
        m_buffer.clear();
    }
    return packets;
}

// ---- Sizes and values ----

bool IdSizes::valid() const
{
    for (int size : {field, method, object, referenceType, frame})
        if (size < 1 || size > 8)
            return false;
    return true;
}

bool Value::isObject() const
{
    switch (tag)
    {
    case '[':
    case 'L':
    case 's':
    case 't':
    case 'g':
    case 'l':
    case 'c':
        return true;
    default:
        return false;
    }
}

int valueSize(quint8 tag, const IdSizes &sizes)
{
    switch (tag)
    {
    case 'V':
        return 0;
    case 'B':
    case 'Z':
        return 1;
    case 'C':
    case 'S':
        return 2;
    case 'F':
    case 'I':
        return 4;
    case 'D':
    case 'J':
        return 8;
    case '[':
    case 'L':
    case 's':
    case 't':
    case 'g':
    case 'l':
    case 'c':
        return sizes.object;
    default:
        return -1;
    }
}

// ---- Reader ----

Reader::Reader(const QByteArray &data, const IdSizes &sizes)
    : m_data(data)
    , m_sizes(sizes)
    , m_ok(sizes.valid())
{
}

bool Reader::take(qsizetype bytes)
{
    if (!m_ok || bytes < 0 || bytes > m_data.size() - m_at)
    {
        m_ok = false;
        return false;
    }
    return true;
}

quint64 Reader::number(int bytes)
{
    if (bytes < 1 || bytes > 8 || !take(bytes))
    {
        m_ok = false;
        return 0;
    }
    quint64 value = 0;
    for (int i = 0; i < bytes; ++i)
        value = (value << 8) | quint8(m_data.at(m_at + i));
    m_at += bytes;
    return value;
}

quint8 Reader::u8()
{
    return quint8(number(1));
}

quint16 Reader::u16()
{
    return quint16(number(2));
}

quint32 Reader::u32()
{
    return quint32(number(4));
}

quint64 Reader::u64()
{
    return number(8);
}

qint32 Reader::i32()
{
    return qint32(quint32(number(4)));
}

bool Reader::boolean()
{
    return number(1) != 0;
}

quint64 Reader::objectId()
{
    return number(m_sizes.object);
}

quint64 Reader::referenceTypeId()
{
    return number(m_sizes.referenceType);
}

quint64 Reader::methodId()
{
    return number(m_sizes.method);
}

quint64 Reader::fieldId()
{
    return number(m_sizes.field);
}

quint64 Reader::frameId()
{
    return number(m_sizes.frame);
}

QString Reader::string()
{
    const quint32 length = u32();
    if (!m_ok || !take(qsizetype(length)))
    {
        m_ok = false;
        return QString();
    }
    const QString text = QString::fromUtf8(m_data.constData() + m_at, qsizetype(length));
    m_at += qsizetype(length);
    return text;
}

Location Reader::location()
{
    Location location;
    location.typeTag = u8();
    location.classId = referenceTypeId();
    location.methodId = methodId();
    location.index = u64();
    return m_ok ? location : Location();
}

Value Reader::untagged(quint8 tag)
{
    Value value;
    const int size = valueSize(tag, m_sizes);
    if (size < 0)
    {
        m_ok = false;
        return value;
    }
    value.tag = tag;
    value.bits = size ? number(size) : 0;
    return m_ok ? value : Value();
}

Value Reader::value()
{
    const quint8 tag = u8();
    return m_ok ? untagged(tag) : Value();
}

quint32 Reader::count(int atLeastBytesEach)
{
    const quint32 number = u32();
    if (!m_ok)
        return 0;
    if (atLeastBytesEach < 1 || quint64(number) * quint64(atLeastBytesEach) > quint64(remaining()))
    {
        m_ok = false;
        return 0;
    }
    return number;
}

// ---- Writer ----

Writer::Writer(const IdSizes &sizes)
    : m_sizes(sizes)
{
}

Writer &Writer::number(quint64 value, int bytes)
{
    for (int i = bytes - 1; i >= 0; --i)
        m_data.append(char(value >> (8 * i)));
    return *this;
}

Writer &Writer::u8(quint8 value)
{
    return number(value, 1);
}

Writer &Writer::u16(quint16 value)
{
    return number(value, 2);
}

Writer &Writer::u32(quint32 value)
{
    return number(value, 4);
}

Writer &Writer::u64(quint64 value)
{
    return number(value, 8);
}

Writer &Writer::i32(qint32 value)
{
    return number(quint32(value), 4);
}

Writer &Writer::boolean(bool value)
{
    return number(value ? 1 : 0, 1);
}

Writer &Writer::objectId(quint64 id)
{
    return number(id, m_sizes.object);
}

Writer &Writer::referenceTypeId(quint64 id)
{
    return number(id, m_sizes.referenceType);
}

Writer &Writer::methodId(quint64 id)
{
    return number(id, m_sizes.method);
}

Writer &Writer::fieldId(quint64 id)
{
    return number(id, m_sizes.field);
}

Writer &Writer::frameId(quint64 id)
{
    return number(id, m_sizes.frame);
}

Writer &Writer::string(const QString &text)
{
    const QByteArray bytes = text.toUtf8();
    u32(quint32(bytes.size()));
    m_data.append(bytes);
    return *this;
}

Writer &Writer::location(const Location &location)
{
    u8(location.typeTag);
    referenceTypeId(location.classId);
    methodId(location.methodId);
    return u64(location.index);
}

Writer &Writer::untagged(const Value &value)
{
    const int size = valueSize(value.tag, m_sizes);
    return size > 0 ? number(value.bits, size) : *this;
}

Writer &Writer::value(const Value &value)
{
    u8(value.tag);
    return untagged(value);
}
}
