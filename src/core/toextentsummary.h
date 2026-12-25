// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QtCore/QCoreApplication>
#include <QtCore/QList>
#include <QtCore/QLocale>
#include <QtCore/QMap>
#include <QtCore/QString>

#include <algorithm>

/**
 * What the extents of one object add up to: by size, by data file, and as
 * stretches of blocks in each file. Nothing here draws or asks a database:
 * the Extents view shows what this works out.
 */
namespace toExtents
{
    struct Extent
    {
        int id = 0;
        int file = 0;
        qint64 block = 0;    // its first block
        qint64 blocks = 0;
        qint64 bytes = 0;
        QString partition;
    };

    /** A data file. Its size is known only to a login that may read the list of files. */
    struct File
    {
        int id = 0;
        QString name;
        qint64 blocks = 0;
        qint64 bytes = 0;
    };

    /** The extents of one size */
    struct SizeClass
    {
        qint64 bytes = 0;    // of one extent; 0 for the sizes gathered as the rest
        int count = 0;
        qint64 total = 0;
    };

    /** Extents that follow one another without a gap, as one stretch */
    struct Range
    {
        int file = 0;
        qint64 from = 0, to = 0;    // blocks, to is the last one
        int extents = 0;
    };

    struct FileShare
    {
        File file;
        bool known = false;    // whether the file's size is
        int extents = 0;
        qint64 bytes = 0;
        QList<SizeClass> classes;    // in the order of Summary::classes, each present
        QList<Range> ranges;
    };

    enum class Kind
    {
        None,      // no extent
        Single,    // one extent
        OneFile,   // several, all in one file: where they lie in it
        Files      // in several files: how much in each
    };

    struct Summary
    {
        Kind kind = Kind::None;
        int extents = 0;
        qint64 bytes = 0;
        qint64 blockSize = 0;    // 0 when the extents do not agree on one
        QList<SizeClass> classes;    // smallest first; at most MostClasses, the rest gathered last
        QList<FileShare> files;      // by file id
        int ranges = 0;
    };

    // more sizes than this are shown as the largest ones and "other sizes"
    constexpr int MostClasses = 5;

    /** 65536 -> "64 KB", 528744448 -> "504.25 MB": binary units, as the dictionary counts */
    inline QString sizeText(qint64 bytes)
    {
        static const char *units[] = { "bytes", "KB", "MB", "GB", "TB" };
        double value = double(bytes);
        int unit = 0;
        while (value >= 1024 && unit < 4)
        {
            value /= 1024;
            ++unit;
        }
        QString number = QLocale::c().toString(value, 'f', unit == 0 ? 0 : 2);
        if (number.contains(QLatin1Char('.')))
        {
            while (number.endsWith(QLatin1Char('0')))
                number.chop(1);
            if (number.endsWith(QLatin1Char('.')))
                number.chop(1);
        }
        return number + QLatin1Char(' ') + QLatin1String(units[unit]);
    }

    /** The class an extent of that size is counted in: its own, or the last one (the rest) */
    inline int classOf(const QList<SizeClass> &classes, qint64 bytes)
    {
        for (int at = 0; at < classes.size(); ++at)
            if (classes.at(at).bytes == bytes)
                return at;
        return classes.isEmpty() || classes.last().bytes != 0 ? -1 : int(classes.size()) - 1;
    }

    inline Summary summarize(QList<Extent> extents, const QList<File> &files)
    {
        Summary all;
        all.extents = int(extents.size());
        if (extents.isEmpty())
            return all;

        // the sizes: every one a class while they are few, else the ones
        // holding the most space and the others together
        QMap<qint64, SizeClass> bySize;
        qint64 blockSize = -1;
        for (const Extent &one : std::as_const(extents))
        {
            all.bytes += one.bytes;
            SizeClass &of = bySize[one.bytes];
            of.bytes = one.bytes;
            ++of.count;
            of.total += one.bytes;
            if (one.blocks > 0 && one.bytes % one.blocks == 0)
            {
                const qint64 size = one.bytes / one.blocks;
                blockSize = blockSize == -1 || blockSize == size ? size : 0;
            }
        }
        all.blockSize = qMax<qint64>(blockSize, 0);
        QList<SizeClass> sizes = bySize.values();
        if (sizes.size() > MostClasses)
        {
            std::sort(sizes.begin(), sizes.end(), [](const SizeClass &a, const SizeClass &b) { return a.total > b.total; });
            SizeClass rest;
            while (sizes.size() > MostClasses - 1)
            {
                const SizeClass last = sizes.takeLast();
                rest.count += last.count;
                rest.total += last.total;
            }
            std::sort(sizes.begin(), sizes.end(), [](const SizeClass &a, const SizeClass &b) { return a.bytes < b.bytes; });
            sizes << rest;
        }
        all.classes = sizes;

        // by file, in the order of the blocks
        std::sort(extents.begin(), extents.end(), [](const Extent &a, const Extent &b)
        {
            return a.file != b.file ? a.file < b.file : a.block < b.block;
        });
        QMap<int, FileShare> byFile;
        for (const Extent &one : std::as_const(extents))
        {
            FileShare &share = byFile[one.file];
            if (share.extents == 0)
            {
                share.file.id = one.file;
                for (const File &file : files)
                    if (file.id == one.file)
                    {
                        share.file = file;
                        share.known = file.blocks > 0;
                    }
                for (const SizeClass &size : std::as_const(all.classes))
                {
                    SizeClass none;
                    none.bytes = size.bytes;
                    share.classes << none;
                }
            }
            ++share.extents;
            share.bytes += one.bytes;
            if (const int at = classOf(all.classes, one.bytes); at >= 0)
            {
                ++share.classes[at].count;
                share.classes[at].total += one.bytes;
            }
            if (!share.ranges.isEmpty() && share.ranges.last().to + 1 == one.block)
            {
                share.ranges.last().to = one.block + one.blocks - 1;
                ++share.ranges.last().extents;
            }
            else
            {
                Range range;
                range.file = one.file;
                range.from = one.block;
                range.to = one.block + one.blocks - 1;
                range.extents = 1;
                share.ranges << range;
            }
        }
        all.files = byFile.values();
        for (const FileShare &share : std::as_const(all.files))
            all.ranges += int(share.ranges.size());
        all.kind = all.extents == 1 ? Kind::Single : all.files.size() == 1 ? Kind::OneFile : Kind::Files;
        return all;
    }

    /** One thing worth saying about the allocation, worked out from it; empty when there is none */
    inline QString observation(const Summary &all)
    {
        const auto tr = [](const char *text) { return QCoreApplication::translate("toExtents", text); };
        if (all.extents < 2 || all.bytes <= 0)
            return QString();
        // extents of several sizes: how much the largest ones hold
        if (all.classes.size() > 1)
        {
            const SizeClass *largest = nullptr;
            for (const SizeClass &size : all.classes)
                if (size.bytes > 0 && (!largest || size.bytes > largest->bytes))
                    largest = &size;
            if (largest && largest->count < all.extents)
                return (largest->count == 1 ? tr("The largest extent holds %2% of the allocated space.")
                                            : tr("The %1 largest extents hold %2% of the allocated space."))
                       .arg(largest->count).arg(QLocale::c().toString(100.0 * largest->total / all.bytes, 'f', 1));
        }
        if (all.files.size() == 1)
        {
            const FileShare &share = all.files.first();
            const QString ranges = share.ranges.size() == 1 ? tr("one stretch of blocks without a gap")
                                                            : tr("%1 stretches of blocks").arg(share.ranges.size());
            if (share.known && share.file.bytes > 0)
                return tr("It occupies %1% of this file, in %2.")
                       .arg(QLocale::c().toString(100.0 * share.bytes / share.file.bytes, 'f', 1), ranges);
            return tr("It lies in %1.").arg(ranges);
        }
        return QString();
    }
}
