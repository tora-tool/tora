// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QtCore/QList>
#include <QtCore/QString>

#include <algorithm>

/**
 * What the space of a tablespace adds up to: by kind of segment, by data
 * file, and as the free ranges of one file. Nothing here draws or asks a
 * database: the Storage Manager's allocation view shows what this works out.
 *
 * Two rules it keeps: space is called free only where the database lists a
 * free range, and a figure that was not read is unknown, never zero.
 */
namespace toStorageSpace
{
    enum class Kind { Tables, Indexes, Lobs, Other };

    /** The kind a segment type of the dictionary counts as */
    inline Kind kindOf(const QString &segmentType)
    {
        const QString type = segmentType.trimmed().toUpper();
        if (type.startsWith(QLatin1String("LOB")))
            return Kind::Lobs;                  // LOBSEGMENT, LOBINDEX, LOB PARTITION, LOB SUBPARTITION
        if (type.startsWith(QLatin1String("INDEX")))
            return Kind::Indexes;               // INDEX, INDEX PARTITION, INDEX SUBPARTITION
        if (type.startsWith(QLatin1String("TABLE")) || type == QLatin1String("NESTED TABLE") || type == QLatin1String("CLUSTER"))
            return Kind::Tables;
        return Kind::Other;                     // undo, temporary, system statistics and what comes later
    }

    /** One row of "segments summed by type" */
    struct TypeSum
    {
        QString type;
        qint64 bytes = 0;
        qint64 segments = 0;
    };

    struct KindSum
    {
        Kind kind = Kind::Other;
        qint64 bytes = 0;
        qint64 segments = 0;
    };

    /** The four kinds, always all four and in this order, with what the rows add up to */
    inline QList<KindSum> byKind(const QList<TypeSum> &rows)
    {
        QList<KindSum> sums;
        for (Kind kind : { Kind::Tables, Kind::Indexes, Kind::Lobs, Kind::Other })
        {
            KindSum one;
            one.kind = kind;
            sums << one;
        }
        for (const TypeSum &row : rows)
        {
            KindSum &sum = sums[int(kindOf(row.type))];
            sum.bytes += row.bytes;
            sum.segments += row.segments;
        }
        return sums;
    }

    /** bytes * part / whole without leaving 64 bits: a range may hold tens of millions of blocks */
    inline qint64 share(qint64 bytes, qint64 part, qint64 whole)
    {
        if (whole <= 0 || part <= 0)
            return 0;
        if (part >= whole)
            return bytes;
        return bytes / whole * part + qint64(double(bytes % whole) * double(part) / double(whole));
    }

    /** A free range of a file, as the dictionary lists it */
    struct FreeRange
    {
        qint64 block = 0;    // its first block
        qint64 blocks = 0;
        qint64 bytes = 0;
    };

    /** A stretch of a file for the strip: free or in use, in blocks */
    struct Span
    {
        qint64 from = 0, to = 0;    // to is the last block
        bool free = false;
    };

    struct FileFree
    {
        bool known = false;          // the free ranges were read
        bool sized = false;          // the size of the file is known
        qint64 fileBlocks = 0;
        qint64 fileBytes = 0;
        int ranges = 0;              // as listed, before neighbors are joined
        qint64 bytes = 0;
        qint64 largest = 0;          // bytes of the largest range, neighbors joined
        // The free range that reaches the end of the file: what lies beyond the
        // last extent. None when the file is in use up to its end.
        qint64 tailBlocks = 0;
        qint64 tailBytes = 0;
        QList<Span> spans;           // the whole file in order, free and in use by turns
    };

    /**
     * The free space of one file. Ranges that touch are one (the dictionary
     * lists a range per extent given back). Ranges past the end of the file
     * or over one another are cut to what can be: the lists are read at two
     * moments and a file may have been resized between them.
     */
    inline FileFree freeOf(QList<FreeRange> ranges, qint64 fileBlocks, qint64 fileBytes, bool rangesRead)
    {
        FileFree out;
        out.known = rangesRead;
        out.sized = fileBlocks > 0;
        out.fileBlocks = fileBlocks;
        out.fileBytes = fileBytes;
        if (!rangesRead)
            return out;
        // (the file's size counts its first block, number 0: its last one is the size less one)
        const qint64 last = fileBlocks - 1;
        std::sort(ranges.begin(), ranges.end(), [](const FreeRange &a, const FreeRange &b) { return a.block < b.block; });
        out.ranges = int(ranges.size());

        struct Joined
        {
            qint64 from, to, bytes;
        };
        QList<Joined> joined;
        for (const FreeRange &range : ranges)
        {
            if (range.blocks <= 0)
                continue;
            qint64 from = range.block, to = range.block + range.blocks - 1;
            qint64 bytes = range.bytes;
            if (out.sized)
            {
                if (from > last)
                    continue;
                if (to > last)
                {
                    bytes = share(bytes, last - from + 1, range.blocks);
                    to = last;
                }
            }
            if (!joined.isEmpty() && from <= joined.last().to + 1)
            {
                // touching, or (never in a file at rest) overlapping
                if (to > joined.last().to)
                {
                    joined.last().bytes += share(bytes, to - joined.last().to, to - from + 1);
                    joined.last().to = to;
                }
            }
            else
                joined << Joined { from, to, bytes };
        }
        qint64 at = 1;      // (the dictionary counts blocks from 1; the first ones hold the file's header)
        for (const Joined &range : joined)
        {
            out.bytes += range.bytes;
            out.largest = std::max(out.largest, range.bytes);
            if (range.from > at)
                out.spans << Span { at, range.from - 1, false };
            out.spans << Span { range.from, range.to, true };
            at = range.to + 1;
        }
        if (out.sized && at <= last)
            out.spans << Span { at, last, false };
        if (out.sized && !joined.isEmpty() && joined.last().to >= last)
        {
            out.tailBlocks = joined.last().to - joined.last().from + 1;
            out.tailBytes = joined.last().bytes;
        }
        return out;
    }

    /** Used space of a file as a share of it, 0 to 1; negative when it cannot be said */
    inline double usedShare(const FileFree &file)
    {
        if (!file.known || !file.sized || file.fileBytes <= 0)
            return -1;
        return std::clamp(double(file.fileBytes - file.bytes) / double(file.fileBytes), 0.0, 1.0);
    }
}
