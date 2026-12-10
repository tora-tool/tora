// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

// Makes zip files in memory for the tests of the readers: sound ones, and
// ones that lie about themselves the ways a hostile file would.

#include <QtCore/QByteArray>
#include <QtCore/QList>
#include <QtCore/QtEndian>

#include <zlib.h>

class ZipMaker
{
public:
    struct Options
    {
        bool deflate = true;
        bool zip64 = false;         // sizes and offset in a Zip64 extra field
        qint64 claimedSize = -1;    // the inflated size the directory gives, if not the true one
        qint64 claimedCrc = -1;
        int method = -1;            // the method named, if not the one used
        quint16 flags = 0;
    };

    void add(const QByteArray &name, const QByteArray &data)
    {
        add(name, data, Options());
    }

    void add(const QByteArray &name, const QByteArray &data, const Options &options)
    {
        Item item;
        item.name = name;
        item.options = options;
        item.packed = options.deflate ? deflated(data) : data;
        item.size = options.claimedSize >= 0 ? quint64(options.claimedSize) : quint64(data.size());
        item.crc = options.claimedCrc >= 0 ? quint32(options.claimedCrc) : quint32(crc32(0L, reinterpret_cast<const Bytef *>(data.constData()), uInt(data.size())));
        item.method = options.method >= 0 ? quint16(options.method) : quint16(options.deflate ? 8 : 0);
        item.offset = quint64(m_bytes.size());
        // The local header carries no sizes of use to a reader of the directory
        put32(m_bytes, 0x04034b50);
        put16(m_bytes, 20);
        put16(m_bytes, options.flags);
        put16(m_bytes, item.method);
        put32(m_bytes, 0);
        put32(m_bytes, item.crc);
        put32(m_bytes, quint32(item.packed.size()));
        put32(m_bytes, quint32(item.size));
        put16(m_bytes, quint16(name.size()));
        put16(m_bytes, 4);  // an extra field, so that the data is not right after the name
        m_bytes += name;
        put16(m_bytes, 0x7075);
        put16(m_bytes, 0);
        m_bytes += item.packed;
        m_items.append(item);
    }

    // The whole file. zip64End: the counts in a Zip64 end record.
    QByteArray finish(bool zip64End = false, const QByteArray &comment = QByteArray())
    {
        QByteArray bytes = m_bytes;
        const quint64 directoryAt = quint64(bytes.size());
        for (const Item &item : std::as_const(m_items))
        {
            QByteArray extra;
            if (item.options.zip64)
            {
                put16(extra, 0x0001);
                put16(extra, 24);
                put64(extra, item.size);
                put64(extra, quint64(item.packed.size()));
                put64(extra, item.offset);
            }
            put32(bytes, 0x02014b50);
            put16(bytes, 45);
            put16(bytes, 45);
            put16(bytes, item.options.flags);
            put16(bytes, item.method);
            put32(bytes, 0);
            put32(bytes, item.crc);
            put32(bytes, item.options.zip64 ? 0xffffffffu : quint32(item.packed.size()));
            put32(bytes, item.options.zip64 ? 0xffffffffu : quint32(item.size));
            put16(bytes, quint16(item.name.size()));
            put16(bytes, quint16(extra.size()));
            put16(bytes, 0);
            put16(bytes, 0);
            put16(bytes, 0);
            put32(bytes, 0);
            put32(bytes, item.options.zip64 ? 0xffffffffu : quint32(item.offset));
            bytes += item.name;
            bytes += extra;
        }
        const quint64 directorySize = quint64(bytes.size()) - directoryAt;
        if (zip64End)
        {
            const quint64 end64At = quint64(bytes.size());
            put32(bytes, 0x06064b50);
            put64(bytes, 44);
            put16(bytes, 45);
            put16(bytes, 45);
            put32(bytes, 0);
            put32(bytes, 0);
            put64(bytes, quint64(m_items.size()));
            put64(bytes, quint64(m_items.size()));
            put64(bytes, directorySize);
            put64(bytes, directoryAt);
            put32(bytes, 0x07064b50);
            put32(bytes, 0);
            put64(bytes, end64At);
            put32(bytes, 1);
        }
        put32(bytes, 0x06054b50);
        put16(bytes, 0);
        put16(bytes, 0);
        put16(bytes, zip64End ? 0xffff : quint16(m_items.size()));
        put16(bytes, zip64End ? 0xffff : quint16(m_items.size()));
        put32(bytes, zip64End ? 0xffffffffu : quint32(directorySize));
        put32(bytes, zip64End ? 0xffffffffu : quint32(directoryAt));
        put16(bytes, quint16(comment.size()));
        bytes += comment;
        return bytes;
    }

    static QByteArray deflated(const QByteArray &data)
    {
        z_stream stream = z_stream();
        deflateInit2(&stream, Z_BEST_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
        QByteArray out(qsizetype(deflateBound(&stream, uLong(data.size()))), Qt::Uninitialized);
        stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(data.constData()));
        stream.avail_in = uInt(data.size());
        stream.next_out = reinterpret_cast<Bytef *>(out.data());
        stream.avail_out = uInt(out.size());
        deflate(&stream, Z_FINISH);
        out.truncate(qsizetype(stream.total_out));
        deflateEnd(&stream);
        return out;
    }

private:
    struct Item
    {
        QByteArray name, packed;
        Options options;
        quint64 size = 0, offset = 0;
        quint32 crc = 0;
        quint16 method = 0;
    };

    static void put16(QByteArray &to, quint16 value)
    {
        char raw[2];
        qToLittleEndian(value, raw);
        to.append(raw, 2);
    }
    static void put32(QByteArray &to, quint32 value)
    {
        char raw[4];
        qToLittleEndian(value, raw);
        to.append(raw, 4);
    }
    static void put64(QByteArray &to, quint64 value)
    {
        char raw[8];
        qToLittleEndian(value, raw);
        to.append(raw, 8);
    }

    QByteArray m_bytes;
    QList<Item> m_items;
};
