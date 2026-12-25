// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// What the Extents view says of an object's extents: sizes, files, stretches.

#include "core/toextentsummary.h"

#include <cstdio>

static int failed = 0;

static void check(bool ok, const char *what)
{
    if (!ok)
    {
        ++failed;
        std::printf("FAIL  %s\n", what);
    }
}

static toExtents::Extent extent(int id, int file, qint64 block, qint64 blocks, qint64 blockSize = 8192)
{
    toExtents::Extent one;
    one.id = id;
    one.file = file;
    one.block = block;
    one.blocks = blocks;
    one.bytes = blocks * blockSize;
    return one;
}

static toExtents::File file(int id, const QString &name, qint64 blocks, qint64 blockSize = 8192)
{
    toExtents::File one;
    one.id = id;
    one.name = name;
    one.blocks = blocks;
    one.bytes = blocks * blockSize;
    return one;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    using namespace toExtents;

    check(sizeText(65536) == "64 KB", "64 KB");
    check(sizeText(1048576) == "1 MB", "1 MB");
    check(sizeText(528744448) == "504.25 MB", "504.25 MB");
    check(sizeText(13969129472LL) == "13.01 GB", "13.01 GB");
    check(sizeText(512) == "512 bytes", "512 bytes");

    // nothing
    {
        const Summary none = summarize({}, {});
        check(none.kind == Kind::None && none.extents == 0 && observation(none).isEmpty(), "no extents");
    }

    // one extent
    {
        const Summary one = summarize({ extent(0, 4, 76800, 8) }, { file(4, "users01.dbf", 131072) });
        check(one.kind == Kind::Single && one.extents == 1 && one.bytes == 65536 && one.blockSize == 8192, "single: kind, size, block size");
        check(one.files.size() == 1 && one.files.first().known && one.files.first().file.name == "users01.dbf"
              && one.files.first().ranges.size() == 1 && one.files.first().ranges.first().from == 76800
              && one.files.first().ranges.first().to == 76807, "single: its file and blocks");
        check(observation(one).isEmpty(), "single: nothing more to say");
    }

    // many equal extents in one file, in three stretches (given out of order)
    {
        QList<Extent> extents;
        int id = 0;
        for (qint64 start : { 5000, 128, 9000 })
            for (int at = 0; at < (start == 128 ? 10 : 5); ++at)
                extents << extent(id++, 7, start + at * 128, 128);
        const Summary uniform = summarize(extents, { file(7, "data01.dbf", 25600) });
        check(uniform.kind == Kind::OneFile && uniform.extents == 20 && uniform.classes.size() == 1
              && uniform.classes.first().count == 20 && uniform.classes.first().bytes == 1048576, "uniform: one class of 20");
        check(uniform.ranges == 3 && uniform.files.first().ranges.first().from == 128
              && uniform.files.first().ranges.first().to == 128 + 10 * 128 - 1
              && uniform.files.first().ranges.first().extents == 10, "uniform: three stretches, first of ten extents");
        // 20 MB of a 200 MB file
        check(observation(uniform) == "It occupies 10.0% of this file, in 3 stretches of blocks.", "uniform: share of the file");
        // the size of the file not known: no share
        const Summary blind = summarize(extents, {});
        check(!blind.files.first().known && observation(blind) == "It lies in 3 stretches of blocks.", "uniform: file size unknown");
    }

    // several sizes over two files
    {
        QList<Extent> extents;
        int id = 0;
        qint64 at = 128;
        for (int n = 0; n < 16; ++n, at += 8)
            extents << extent(id++, 1, at, 8);
        for (int n = 0; n < 63; ++n, at += 128)
            extents << extent(id++, n % 2 ? 1 : 2, at, 128);
        for (int n = 0; n < 16; ++n, at += 1024)
            extents << extent(id++, 2, at, 1024);
        const Summary mixed = summarize(extents, { file(1, "a.dbf", 0), file(2, "b.dbf", 400000) });
        check(mixed.kind == Kind::Files && mixed.extents == 95 && mixed.classes.size() == 3
              && mixed.classes.at(0).bytes == 65536 && mixed.classes.at(2).bytes == 8388608 && mixed.classes.at(2).count == 16,
              "mixed: three classes, smallest first");
        check(mixed.bytes == 16 * 65536LL + 63 * 1048576LL + 16 * 8388608LL, "mixed: total");
        check(mixed.files.size() == 2 && !mixed.files.at(0).known && mixed.files.at(1).known, "mixed: a file of unknown size");
        int extentsInFiles = 0;
        qint64 bytesInFiles = 0, inClasses = 0;
        for (const FileShare &share : mixed.files)
        {
            extentsInFiles += share.extents;
            bytesInFiles += share.bytes;
            for (const SizeClass &size : share.classes)
                inClasses += size.total;
        }
        check(extentsInFiles == 95 && bytesInFiles == mixed.bytes && inClasses == mixed.bytes, "mixed: the files and their classes add up");
        check(mixed.files.at(0).classes.size() == 3 && mixed.files.at(0).classes.at(2).count == 0, "mixed: a class a file has none of is there, empty");
        check(observation(mixed) == "The 16 largest extents hold 66.7% of the allocated space.", "mixed: the largest extents");
    }

    // more sizes than classes: the ones holding most, then the rest together
    {
        QList<Extent> extents;
        for (int n = 1; n <= 9; ++n)
            extents << extent(n, 1, n * 10000, n * 8);
        const Summary many = summarize(extents, {});
        check(many.classes.size() == MostClasses && many.classes.last().bytes == 0 && many.classes.last().count == 5, "many sizes: the rest gathered");
        qint64 total = 0;
        int count = 0;
        for (const SizeClass &size : many.classes)
        {
            total += size.total;
            count += size.count;
        }
        check(total == many.bytes && count == 9, "many sizes: nothing lost");
        check(classOf(many.classes, 8 * 8192) == MostClasses - 1 && classOf(many.classes, 9 * 8 * 8192) == MostClasses - 2, "many sizes: where an extent is counted");
    }

    // block sizes that differ: none claimed
    {
        const Summary odd = summarize({ extent(0, 1, 8, 8, 8192), extent(1, 1, 64, 8, 16384) }, {});
        check(odd.blockSize == 0, "block size not agreed");
    }

    std::printf("%s\n", failed ? "extentsummary: FAILED" : "extentsummary: ok");
    return failed ? 1 : 0;
}
