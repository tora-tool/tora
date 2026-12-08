// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The JDWP bytes: the handshake, the cutting of a stream into packets, and
// readers that never go past the end of what they were given, whatever
// arrives. What connects to the debugger's port need not be a database.

#include "debugger/todebugjdwpwire.h"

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

QByteArray handshake()
{
    return QByteArray(Handshake, HandshakeSize);
}

Packet command(quint32 id, quint8 set, quint8 number, const QByteArray &data = QByteArray())
{
    Packet packet;
    packet.id = id;
    packet.commandSet = set;
    packet.command = number;
    packet.data = data;
    return packet;
}

Packet reply(quint32 id, quint16 error, const QByteArray &data = QByteArray())
{
    Packet packet;
    packet.id = id;
    packet.reply = true;
    packet.error = error;
    packet.data = data;
    return packet;
}

void packets()
{
    // The header as the protocol gives it: length, id, flags, set and command or error
    const QByteArray sent = encode(command(0x01020304, 1, 7, QByteArray("ab")));
    check(sent == QByteArray::fromHex("0000000d" "01020304" "00" "01" "07" "6162"), QStringLiteral("a command's bytes: ") + QString::fromLatin1(sent.toHex()));
    const QByteArray answered = encode(reply(9, 99));
    check(answered == QByteArray::fromHex("0000000b" "00000009" "80" "0063"), QStringLiteral("a reply's bytes: ") + QString::fromLatin1(answered.toHex()));

    // Whole, in one piece
    Framer whole;
    const QList<Packet> got = whole.feed(handshake() + sent + answered);
    check(whole.state() == Framer::Packets && got.size() == 2 && got.at(0) == command(0x01020304, 1, 7, QByteArray("ab")) && got.at(1) == reply(9, 99),
          QStringLiteral("handshake and two packets in one piece"));
    check(whole.pending() == 0, QStringLiteral("nothing held after whole packets"));

    // A byte at a time
    Framer slow;
    QList<Packet> one;
    const QByteArray stream = handshake() + sent + answered + encode(command(3, 64, 100, QByteArray(300, 'x')));
    for (char byte : stream)
        one += slow.feed(QByteArray(1, byte));
    check(slow.state() == Framer::Packets && one.size() == 3 && one.at(0) == got.at(0) && one.at(1) == got.at(1) && one.at(2).data.size() == 300,
          QStringLiteral("the same a byte at a time"));

    // The handshake alone gives no packet; an empty packet is one
    Framer start;
    check(start.feed(handshake().left(5)).isEmpty() && start.state() == Framer::AwaitingHandshake && start.pending() == 5, QStringLiteral("half a handshake waits"));
    check(start.feed(handshake().mid(5)).isEmpty() && start.state() == Framer::Packets, QStringLiteral("the rest of it opens the stream"));
    const QList<Packet> empty = start.feed(encode(command(1, 1, 1)));
    check(empty.size() == 1 && empty.first().data.isEmpty(), QStringLiteral("a packet with no data"));
}

void refused()
{
    // Not the handshake: refused at the first wrong byte
    Framer http;
    check(http.feed(QByteArray("GET / HTTP/1.1\r\n")).isEmpty() && http.state() == Framer::Failed && !http.failure().isEmpty(), QStringLiteral("a web request is refused"));
    check(http.feed(handshake() + encode(command(1, 1, 1))).isEmpty() && http.state() == Framer::Failed, QStringLiteral("a failed stream takes nothing more"));
    Framer nearly;
    check(nearly.feed(QByteArray("JDWP-Handshakf")).isEmpty() && nearly.state() == Framer::Failed, QStringLiteral("a handshake wrong in its last byte"));
    Framer early;
    early.feed(QByteArray("JDWP-"));
    check(early.feed(QByteArray("X")).isEmpty() && early.state() == Framer::Failed && early.pending() == 0, QStringLiteral("wrong in the middle, nothing kept"));

    // A length less than the header
    Framer shortOne;
    check(shortOne.feed(handshake() + QByteArray::fromHex("0000000a" "00000001" "00" "0101")).isEmpty() && shortOne.state() == Framer::Failed,
          QStringLiteral("a packet shorter than its header fails the stream"));
    Framer zero;
    check(zero.feed(handshake() + QByteArray::fromHex("00000000")).isEmpty() && zero.state() == Framer::Failed, QStringLiteral("length zero"));

    // A length over the limit: failed when the length is read, before any of it is held
    Framer huge;
    check(huge.feed(handshake() + QByteArray::fromHex("ffffffff")).isEmpty() && huge.state() == Framer::Failed && huge.pending() == 0,
          QStringLiteral("four gigabytes announced: refused, nothing held"));
    Framer limited(64);
    check(limited.feed(handshake() + encode(command(1, 1, 1, QByteArray(53, 'a')))).size() == 1 && limited.state() == Framer::Packets, QStringLiteral("a packet of exactly the limit"));
    check(limited.feed(encode(command(2, 1, 1, QByteArray(54, 'a')))).isEmpty() && limited.state() == Framer::Failed, QStringLiteral("one byte over the limit"));

    // The packets before a bad one are still given
    Framer mixed;
    const QList<Packet> before = mixed.feed(handshake() + encode(command(1, 1, 1)) + QByteArray::fromHex("00000003"));
    check(before.size() == 1 && mixed.state() == Framer::Failed, QStringLiteral("the packet before a bad one is given"));
}

void reading()
{
    Writer writer(Oracle);
    writer.u8(7).u16(0x1234).u32(0xdeadbeef).u64(0x0102030405060708ULL).i32(-2).boolean(true);
    writer.objectId(0xaabbccdd).referenceTypeId(5).methodId(6).fieldId(7).frameId(0x1122334455667788ULL);
    writer.string(QStringLiteral("L$Oracle/Procedure/HR/ADD_RAISE;")).string(QString());
    const Location place{1, 0x21, 0x22, 12};
    writer.location(place);
    writer.value({'I', 42}).value({'L', 0x99}).value({'Z', 1}).value({'V', 0}).untagged({'J', 5});
    check(writer.data().size() == 1 + 2 + 4 + 8 + 4 + 1 + 4 * 4 + 8 + (4 + 32) + 4 + (1 + 4 + 4 + 8) + 5 + 5 + 2 + 1 + 8,
          QStringLiteral("the sizes written, ids at the VM's sizes: %1").arg(writer.data().size()));

    Reader reader(writer.data(), Oracle);
    bool same = reader.u8() == 7 && reader.u16() == 0x1234 && reader.u32() == 0xdeadbeef && reader.u64() == 0x0102030405060708ULL && reader.i32() == -2 && reader.boolean();
    same = same && reader.objectId() == 0xaabbccdd && reader.referenceTypeId() == 5 && reader.methodId() == 6 && reader.fieldId() == 7 && reader.frameId() == 0x1122334455667788ULL;
    same = same && reader.string() == QLatin1String("L$Oracle/Procedure/HR/ADD_RAISE;") && reader.string().isEmpty();
    same = same && reader.location() == place;
    same = same && reader.value() == Value{'I', 42} && reader.value() == Value{'L', 0x99} && reader.value() == Value{'Z', 1} && reader.value() == Value{'V', 0} && reader.untagged('J') == Value{'J', 5};
    check(same && reader.ok() && reader.atEnd(), QStringLiteral("what was written is read back"));
    check(Value{'L', 1}.isObject() && Value{'s', 1}.isObject() && Value{'[', 1}.isObject() && !Value{'I', 1}.isObject(), QStringLiteral("which values are objects"));

    // Non-ASCII text
    Writer text(Oracle);
    text.string(QStringLiteral("Größe €"));
    check(Reader(text.data(), Oracle).string() == QStringLiteral("Größe €"), QStringLiteral("text beyond ASCII"));
}

void overruns()
{
    // Past the end: zero, and failed from then on
    Reader shortOne(QByteArray::fromHex("0102"), Oracle);
    check(shortOne.u32() == 0 && !shortOne.ok(), QStringLiteral("four bytes asked of two"));
    check(shortOne.u8() == 0 && !shortOne.ok(), QStringLiteral("a failed reader gives nothing more, though a byte was there"));

    Reader empty(QByteArray(), Oracle);
    check(empty.ok() && empty.atEnd() && empty.u8() == 0 && !empty.ok(), QStringLiteral("a byte asked of nothing"));

    // A string longer than what is left: no allocation of what it claims
    Reader liar(QByteArray::fromHex("7fffffff" "6162"), Oracle);
    check(liar.string().isEmpty() && !liar.ok(), QStringLiteral("a string claiming two gigabytes"));
    Reader over(QByteArray::fromHex("00000003" "6162"), Oracle);
    check(over.string().isEmpty() && !over.ok(), QStringLiteral("a string one byte longer than the data"));
    Reader negative(QByteArray::fromHex("ffffffff"), Oracle);
    check(negative.string().isEmpty() && !negative.ok(), QStringLiteral("a string of length 0xffffffff"));

    // A count that cannot be: refused before anything is made of it
    Reader many(QByteArray::fromHex("00100000" "0000000100000002"), Oracle);
    check(many.count(4) == 0 && !many.ok(), QStringLiteral("a million entries announced in eight bytes"));
    Reader fits(QByteArray::fromHex("00000002" "0000000100000002"), Oracle);
    check(fits.count(4) == 2 && fits.ok() && fits.u32() == 1 && fits.u32() == 2 && fits.atEnd(), QStringLiteral("a count that fits"));
    Reader overflow(QByteArray::fromHex("ffffffff") + QByteArray(64, '\0'), Oracle);
    check(overflow.count(1 << 30) == 0 && !overflow.ok(), QStringLiteral("a count whose size overflows 32 bits"));
    Reader noSize(QByteArray::fromHex("00000001" "00"), Oracle);
    check(noSize.count(0) == 0 && !noSize.ok(), QStringLiteral("things of no size cannot be counted"));

    // A value with a tag that does not exist
    Reader tag(QByteArray::fromHex("51" "00000001"), Oracle);
    check(tag.value() == Value() && !tag.ok(), QStringLiteral("an unknown value tag"));
    check(valueSize('Q', Oracle) == -1 && valueSize('L', Oracle) == 4 && valueSize('J', Oracle) == 8 && valueSize('V', Oracle) == 0, QStringLiteral("sizes of values"));

    // A location cut short gives none
    Reader cut(QByteArray::fromHex("01" "00000021" "00000022" "000000"), Oracle);
    check(cut.location() == Location() && !cut.ok(), QStringLiteral("a location cut short"));

    // Id sizes that cannot be
    check(Oracle.valid() && IdSizes().valid(), QStringLiteral("the database's sizes and the defaults are valid"));
    IdSizes bad = Oracle;
    bad.object = 0;
    check(!bad.valid(), QStringLiteral("an id of no bytes"));
    bad.object = 9;
    check(!bad.valid(), QStringLiteral("an id of nine bytes"));
    bad.object = -4;
    check(!bad.valid(), QStringLiteral("an id of negative size"));
    Reader refusing(QByteArray(16, '\1'), bad);
    check(!refusing.ok() && refusing.objectId() == 0 && refusing.u8() == 0, QStringLiteral("a reader with impossible id sizes reads nothing"));
}

// Random bytes, and real packets damaged at random: no state but the three,
// never more held than a packet, and readers that end failed or at the end.
// Run under the address sanitizer this is what shows a read past a buffer.
void noise()
{
    QRandomGenerator random(20261208);
    bool sane = true;
    for (int round = 0; round < 2000 && sane; ++round)
    {
        Framer framer(4096);
        QByteArray stream = round % 2 ? handshake() : QByteArray();
        const int pieces = 1 + int(random.bounded(6));
        for (int piece = 0; piece < pieces; ++piece)
        {
            if (random.bounded(3) == 0)
            {
                QByteArray junk(int(random.bounded(40)), '\0');
                for (char &byte : junk)
                    byte = char(random.bounded(256));
                stream += junk;
            }
            else
            {
                QByteArray data(int(random.bounded(200)), '\0');
                for (char &byte : data)
                    byte = char(random.bounded(256));
                stream += encode(random.bounded(2) ? command(random.generate(), quint8(random.bounded(256)), quint8(random.bounded(256)), data)
                                                   : reply(random.generate(), quint16(random.bounded(65536)), data));
            }
        }
        qsizetype at = 0;
        while (at < stream.size() && sane)
        {
            const qsizetype size = 1 + qsizetype(random.bounded(64));
            const QList<Packet> got = framer.feed(stream.mid(at, size));
            at += size;
            sane = sane && framer.pending() <= 4096 && (framer.state() != Framer::Failed || framer.pending() == 0);
            for (const Packet &packet : got)
            {
                sane = sane && packet.data.size() <= 4096 - HeaderSize;
                // Read as if it were anything at all
                Reader reader(packet.data, Oracle);
                const quint32 entries = reader.count(1 + int(random.bounded(12)));
                for (quint32 i = 0; i < entries && reader.ok(); ++i)
                {
                    switch (random.bounded(6))
                    {
                    case 0:
                        reader.string();
                        break;
                    case 1:
                        reader.value();
                        break;
                    case 2:
                        reader.location();
                        break;
                    case 3:
                        reader.frameId();
                        break;
                    case 4:
                        reader.objectId();
                        break;
                    default:
                        reader.u16();
                    }
                }
                sane = sane && reader.remaining() >= 0 && reader.remaining() <= packet.data.size();
            }
        }
    }
    check(sane, QStringLiteral("2,000 streams of packets and noise: limits kept"));
}
}

int main()
{
    packets();
    refused();
    reading();
    overruns();
    noise();
    if (failures)
    {
        std::cout << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "jdwp wire: all checks passed\n";
    return 0;
}
