// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tozipreader.h"

#include <QtCore/QFile>
#include <QtCore/QtEndian>

#include <zlib.h>

// The layout is PKWARE's APPNOTE.TXT: local headers and data, then the
// central directory, then the "end of central directory" record, which is
// where reading starts. All numbers are little endian.
namespace
{
const quint32 LocalSignature = 0x04034b50;
const quint32 CentralSignature = 0x02014b50;
const quint32 EndSignature = 0x06054b50;
const quint32 End64Signature = 0x06064b50;
const quint32 Locator64Signature = 0x07064b50;
const int LocalSize = 30;
const int CentralSize = 46;
const int EndSize = 22;
const int Locator64Size = 20;
const int End64Size = 56;
// The directory is read whole: a workbook's is a few kilobytes
const quint64 MaxDirectory = 64 * 1024 * 1024;
const int Chunk = 64 * 1024;

quint16 u16(const char *at) { return qFromLittleEndian<quint16>(at); }
quint32 u32(const char *at) { return qFromLittleEndian<quint32>(at); }
quint64 u64(const char *at) { return qFromLittleEndian<quint64>(at); }

// size bytes at offset, or nothing when the device does not hold them
QByteArray readAt(QIODevice *device, quint64 offset, quint64 size)
{
    const quint64 whole = quint64(device->size());
    if (offset > whole || size > whole - offset || !device->seek(qint64(offset)))
        return QByteArray();
    QByteArray bytes = device->read(qint64(size));
    return quint64(bytes.size()) == size ? bytes : QByteArray();
}

QString plainName(QString name)
{
    while (name.startsWith(QLatin1Char('/')))
        name.remove(0, 1);
    return name;
}
}

toZipReader::toZipReader() = default;
toZipReader::~toZipReader() = default;

bool toZipReader::fail(const QString &why)
{
    m_error = why;
    m_entries.clear();
    return false;
}

bool toZipReader::open(const QString &file)
{
    m_file = std::make_unique<QFile>(file);
    if (!m_file->open(QIODevice::ReadOnly))
        return fail(tr("The file cannot be opened: %1").arg(m_file->errorString()));
    return open(m_file.get());
}

bool toZipReader::open(QIODevice *device)
{
    m_device = device;
    m_error.clear();
    m_entries.clear();
    if (!m_device || !m_device->isReadable() || m_device->isSequential())
        return fail(tr("The file cannot be read."));
    return readDirectory();
}

bool toZipReader::readDirectory()
{
    const quint64 whole = quint64(m_device->size());
    // What an Excel file with a password is, and an .xls: not a zip at all
    const QByteArray start = readAt(m_device, 0, qMin<quint64>(whole, 8));
    if (start.startsWith(QByteArray::fromHex("d0cf11e0a1b11ae1")))
        return fail(tr("This is not an .xlsx workbook: it is protected with a password, or an .xls file of Excel 2003 and before."));
    if (whole < EndSize)
        return fail(tr("This is not a zip file."));

    // The end record is the last thing in the file but for a comment of up to 65,535 bytes
    const quint64 tailSize = qMin<quint64>(whole, EndSize + 65535);
    const QByteArray tail = readAt(m_device, whole - tailSize, tailSize);
    int end = -1;
    for (int at = tail.size() - EndSize; at >= 0; --at)
        if (u32(tail.constData() + at) == EndSignature && at + EndSize + u16(tail.constData() + at + 20) <= tail.size())
        {
            end = at;
            break;
        }
    if (end < 0)
        return fail(tr("This is not a zip file, or its end is missing."));
    const char *record = tail.constData() + end;
    quint64 disk = u16(record + 4);
    quint64 directoryDisk = u16(record + 6);
    quint64 count = u16(record + 10);
    quint64 directorySize = u32(record + 12);
    quint64 directoryAt = u32(record + 16);
    const bool here = u16(record + 8) == count;

    // Zip64: the real figures are in a record of their own, found through a locator before this one
    const quint64 endAt = whole - tailSize + quint64(end);
    if (endAt >= Locator64Size)
    {
        const QByteArray locator = readAt(m_device, endAt - Locator64Size, Locator64Size);
        if (locator.size() == Locator64Size && u32(locator.constData()) == Locator64Signature)
        {
            const QByteArray end64 = readAt(m_device, u64(locator.constData() + 8), End64Size);
            if (end64.size() != End64Size || u32(end64.constData()) != End64Signature)
                return fail(tr("The zip file is damaged: its Zip64 end record is missing."));
            disk = u32(end64.constData() + 16);
            directoryDisk = u32(end64.constData() + 20);
            if (u64(end64.constData() + 24) != u64(end64.constData() + 32))
                return fail(tr("The zip file is one part of several: not read."));
            count = u64(end64.constData() + 32);
            directorySize = u64(end64.constData() + 40);
            directoryAt = u64(end64.constData() + 48);
        }
        else if (!here)
            return fail(tr("The zip file is one part of several: not read."));
    }
    if (disk != 0 || directoryDisk != 0)
        return fail(tr("The zip file is one part of several: not read."));
    if (count > MaxEntries)
        return fail(tr("The zip file holds %L1 files: too many for a workbook.").arg(count));
    if (directorySize > MaxDirectory || directoryAt > whole || directorySize > whole - directoryAt || directorySize < count * CentralSize)
        return fail(tr("The zip file is damaged: its directory is not where it says."));

    const QByteArray directory = readAt(m_device, directoryAt, directorySize);
    if (quint64(directory.size()) != directorySize)
        return fail(tr("The zip file cannot be read: %1").arg(m_device->errorString()));
    quint64 at = 0;
    m_entries.reserve(qsizetype(count));
    for (quint64 index = 0; index < count; ++index)
    {
        if (directorySize - at < CentralSize || u32(directory.constData() + at) != CentralSignature)
            return fail(tr("The zip file is damaged: entry %L1 of its directory is not one.").arg(index + 1));
        const char *header = directory.constData() + at;
        const quint16 flags = u16(header + 8);
        const quint64 nameSize = u16(header + 28);
        const quint64 extraSize = u16(header + 30);
        const quint64 commentSize = u16(header + 32);
        if (directorySize - at - CentralSize < nameSize + extraSize + commentSize)
            return fail(tr("The zip file is damaged: entry %L1 of its directory is cut short.").arg(index + 1));
        Entry entry;
        entry.encrypted = flags & 0x0001;
        entry.method = u16(header + 10);
        entry.crc = u32(header + 16);
        entry.packed = u32(header + 20);
        entry.size = u32(header + 24);
        entry.header = u32(header + 42);
        const QByteArray name(header + CentralSize, qsizetype(nameSize));
        // Bit 11: the name is UTF-8. Names of a workbook's parts are ASCII either way.
        entry.name = (flags & 0x0800) ? QString::fromUtf8(name) : QString::fromLatin1(name);

        // Zip64: a figure of all ones stands for one in the extra field, in this order
        const char *extra = header + CentralSize + nameSize;
        quint64 left = extraSize;
        while (left >= 4)
        {
            const quint16 id = u16(extra);
            const quint64 size = u16(extra + 2);
            if (size > left - 4)
                return fail(tr("The zip file is damaged: entry %L1 of its directory is cut short.").arg(index + 1));
            if (id == 0x0001)
            {
                const char *field = extra + 4;
                quint64 fieldLeft = size;
                auto take = [&](quint64 &into) {
                    if (fieldLeft < 8)
                        return false;
                    into = u64(field);
                    field += 8;
                    fieldLeft -= 8;
                    return true;
                };
                if ((entry.size == 0xffffffffu && !take(entry.size)) || (entry.packed == 0xffffffffu && !take(entry.packed))
                    || (entry.header == 0xffffffffu && !take(entry.header)))
                    return fail(tr("The zip file is damaged: entry %L1 of its directory is cut short.").arg(index + 1));
            }
            extra += 4 + size;
            left -= 4 + size;
        }
        // The data has to be in the file, after its header
        if (entry.header > whole || whole - entry.header < LocalSize || entry.packed > whole - entry.header - LocalSize)
            return fail(tr("The zip file is damaged: %1 is not where the directory says.").arg(entry.name));
        m_entries.append(entry);
        at += CentralSize + nameSize + extraSize + commentSize;
    }
    return true;
}

const toZipReader::Entry *toZipReader::find(const QString &name) const
{
    const QString wanted = plainName(name);
    const Entry *other = nullptr;
    for (const Entry &entry : m_entries)
    {
        const QString has = plainName(entry.name);
        if (has == wanted)
            return &entry;
        if (!other && has.compare(wanted, Qt::CaseInsensitive) == 0)
            other = &entry;
    }
    return other;
}

struct toZipPart::State
{
    QIODevice *device = nullptr;
    toZipReader::Entry entry;
    quint64 at = 0;        // of the next packed byte in the file
    quint64 packedLeft = 0;
    quint64 given = 0;     // inflated bytes handed out
    quint32 crc = 0;
    bool inflating = false;
    bool done = false;
    bool bad = false;
    z_stream stream;
    QByteArray input;
};

std::unique_ptr<toZipPart> toZipReader::part(const Entry &entry, quint64 limit, QString *problem, bool written) const
{
    auto refuse = [&](const QString &why) {
        if (problem)
            *problem = why;
        return std::unique_ptr<toZipPart>();
    };
    if (!m_device)
        return refuse(tr("No file is open."));
    if (entry.encrypted)
        return refuse(tr("%1 is encrypted: not read.").arg(entry.name));
    if (entry.method != 0 && entry.method != 8)
        return refuse(tr("%1 is packed in a way that is not read (method %2).").arg(entry.name).arg(entry.method));
    if (entry.method == 0 && entry.packed != entry.size)
        return refuse(tr("The zip file is damaged: the sizes of %1 do not agree.").arg(entry.name));
    if (entry.size > limit)
        return refuse(tr("%1 unpacks to %L2 bytes, over the limit of %L3.").arg(entry.name).arg(entry.size).arg(limit));
    if (!written && entry.size > RatioFrom && entry.size / qMax<quint64>(entry.packed, 1) > MaxRatio)
        return refuse(tr("%1 unpacks to %L2 times its size in the file: refused, as no real workbook does.")
                          .arg(entry.name)
                          .arg(entry.size / qMax<quint64>(entry.packed, 1)));

    // The data follows the local header, whose name and extra field have lengths of their own
    const QByteArray local = readAt(m_device, entry.header, LocalSize);
    if (local.size() != LocalSize || u32(local.constData()) != LocalSignature)
        return refuse(tr("The zip file is damaged: %1 is not where the directory says.").arg(entry.name));
    const quint64 start = entry.header + LocalSize + u16(local.constData() + 26) + u16(local.constData() + 28);
    const quint64 whole = quint64(m_device->size());
    if (start > whole || entry.packed > whole - start)
        return refuse(tr("The zip file is damaged: %1 is cut short.").arg(entry.name));

    std::unique_ptr<toZipPart> part(new toZipPart(m_device, entry, start));
    if (part->failed())
        return refuse(part->errorString());
    return part;
}

toZipPart::toZipPart(QIODevice *device, const toZipReader::Entry &entry, quint64 start)
    : m(std::make_unique<State>())
{
    m->device = device;
    m->entry = entry;
    m->at = start;
    m->packedLeft = entry.packed;
    m->crc = quint32(crc32(0L, Z_NULL, 0));
    if (entry.method == 8)
    {
        m->stream = z_stream();
        // Negative window bits: deflate data with no zlib header, as a zip holds it
        if (inflateInit2(&m->stream, -MAX_WBITS) != Z_OK)
        {
            fail(tr("%1 cannot be unpacked: out of memory.").arg(entry.name));
            return;
        }
        m->inflating = true;
    }
    QIODevice::open(QIODevice::ReadOnly);
}

toZipPart::~toZipPart()
{
    if (m->inflating)
        inflateEnd(&m->stream);
}

bool toZipPart::failed() const
{
    return m->bad;
}

qint64 toZipPart::fail(const QString &why)
{
    m->bad = true;
    m->done = true;
    setErrorString(why);
    return -1;
}

qint64 toZipPart::readData(char *data, qint64 size)
{
    if (m->bad)
        return -1;
    if (m->done || size <= 0)
        return m->done ? -1 : 0;  // -1 at the end, as a device says it has no more

    qint64 made = 0;
    if (!m->inflating)
    {
        // Stored: the bytes as they are
        const quint64 take = qMin<quint64>(quint64(size), m->packedLeft);
        if (take > 0)
        {
            if (!m->device->seek(qint64(m->at)) || m->device->read(data, qint64(take)) != qint64(take))
                return fail(tr("%1 is cut short.").arg(m->entry.name));
            m->at += take;
            m->packedLeft -= take;
            made = qint64(take);
        }
        if (m->packedLeft == 0)
            m->done = true;
    }
    else
    {
        m->stream.next_out = reinterpret_cast<Bytef *>(data);
        m->stream.avail_out = uInt(qMin<qint64>(size, 1 << 30));
        const uInt wanted = m->stream.avail_out;
        while (m->stream.avail_out > 0 && !m->done)
        {
            if (m->stream.avail_in == 0 && m->packedLeft > 0)
            {
                // Other parts read the same device: go to this one's place each time
                const quint64 take = qMin<quint64>(Chunk, m->packedLeft);
                m->input.resize(qsizetype(take));
                if (!m->device->seek(qint64(m->at)) || m->device->read(m->input.data(), qint64(take)) != qint64(take))
                    return fail(tr("%1 is cut short.").arg(m->entry.name));
                m->at += take;
                m->packedLeft -= take;
                m->stream.next_in = reinterpret_cast<Bytef *>(m->input.data());
                m->stream.avail_in = uInt(take);
            }
            const uInt before = m->stream.avail_out;
            const int result = inflate(&m->stream, Z_NO_FLUSH);
            if (result == Z_STREAM_END)
                m->done = true;
            else if (result != Z_OK && result != Z_BUF_ERROR)
                return fail(tr("%1 is damaged: it cannot be unpacked.").arg(m->entry.name));
            else if (m->stream.avail_out == before && m->stream.avail_in == 0 && m->packedLeft == 0)
                return fail(tr("%1 is cut short.").arg(m->entry.name));  // wants more input, and there is none
            // More than the directory promised: what the limits were checked against was not true
            if (m->given + (wanted - m->stream.avail_out) > m->entry.size)
                return fail(tr("%1 unpacks to more than the zip file says it holds: refused.").arg(m->entry.name));
        }
        made = qint64(wanted - m->stream.avail_out);
    }

    m->given += quint64(made);
    if (made > 0)
        m->crc = quint32(crc32(m->crc, reinterpret_cast<const Bytef *>(data), uInt(made)));
    if (m->given > m->entry.size)
        return fail(tr("%1 unpacks to more than the zip file says it holds: refused.").arg(m->entry.name));
    if (m->done)
    {
        if (m->given != m->entry.size)
            return fail(tr("%1 is damaged: it unpacks to %L2 bytes where %L3 were expected.").arg(m->entry.name).arg(m->given).arg(m->entry.size));
        if (m->crc != m->entry.crc)
            return fail(tr("%1 is damaged: its checksum does not match.").arg(m->entry.name));
    }
    return made;
}
