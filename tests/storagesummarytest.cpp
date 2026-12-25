// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// What the Storage Manager says of a tablespace's space: kinds of segment, free ranges of a file.

#include "core/tostoragesummary.h"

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

using namespace toStorageSpace;

static FreeRange range(qint64 block, qint64 blocks)
{
    FreeRange one;
    one.block = block;
    one.blocks = blocks;
    one.bytes = blocks * 8192;
    return one;
}

int main()
{
    // kinds of segment
    check(kindOf("TABLE") == Kind::Tables && kindOf("TABLE PARTITION") == Kind::Tables && kindOf("table subpartition") == Kind::Tables
          && kindOf("NESTED TABLE") == Kind::Tables && kindOf("CLUSTER") == Kind::Tables, "tables of every sort are tables");
    check(kindOf("INDEX") == Kind::Indexes && kindOf("INDEX PARTITION") == Kind::Indexes, "indexes");
    check(kindOf("LOBSEGMENT") == Kind::Lobs && kindOf("LOBINDEX") == Kind::Lobs && kindOf("LOB PARTITION") == Kind::Lobs, "a LOB's index counts with the LOB");
    check(kindOf("TYPE2 UNDO") == Kind::Other && kindOf("ROLLBACK") == Kind::Other && kindOf("") == Kind::Other
          && kindOf("SOMETHING NEW") == Kind::Other, "what is not known is Other, not left out");

    {
        const QList<KindSum> sums = byKind({ { "TABLE", 100, 2 }, { "TABLE PARTITION", 50, 5 }, { "INDEX", 30, 3 }, { "LOBINDEX", 1, 1 },
                                             { "LOBSEGMENT", 9, 1 }, { "TYPE2 UNDO", 7, 4 } });
        check(sums.size() == 4 && sums[0].kind == Kind::Tables && sums[1].kind == Kind::Indexes && sums[2].kind == Kind::Lobs
              && sums[3].kind == Kind::Other, "the four kinds, in their order");
        check(sums[0].bytes == 150 && sums[0].segments == 7 && sums[1].bytes == 30 && sums[2].bytes == 10 && sums[2].segments == 2
              && sums[3].bytes == 7, "summed by kind");
        const QList<KindSum> none = byKind({});
        check(none.size() == 4 && none[0].bytes == 0 && none[3].segments == 0, "no segments: four kinds of nothing");
    }

    // a file of 1,001 blocks (numbered 0 to 1,000): free at 101-200, 201-250 (touching), 600-700, and from 901 to the end
    {
        const FileFree file = freeOf({ range(600, 101), range(101, 100), range(901, 100), range(201, 50) }, 1001, 1001 * 8192, true);
        check(file.known && file.sized && file.ranges == 4, "the ranges as listed are counted");
        check(file.bytes == (150 + 101 + 100) * 8192, "free bytes");
        check(file.largest == 150 * 8192, "ranges that touch are one when the largest is looked for");
        check(file.tailBlocks == 100 && file.tailBytes == 100 * 8192, "the range that reaches the end of the file is what lies beyond the last extent");
        check(file.spans.size() == 6 && !file.spans[0].free && file.spans[0].from == 1 && file.spans[0].to == 100
              && file.spans[1].free && file.spans[1].from == 101 && file.spans[1].to == 250
              && !file.spans[2].free && file.spans[2].to == 599 && file.spans[3].free && file.spans[3].to == 700
              && !file.spans[4].free && file.spans[4].from == 701 && file.spans[4].to == 900
              && file.spans[5].free && file.spans[5].to == 1000, "the file as stretches, in use and free by turns");
        const double used = usedShare(file);
        check(used > 0.648 && used < 0.650, "the used share");
    }
    // in use up to its end: nothing beyond the last extent
    {
        const FileFree file = freeOf({ range(10, 10) }, 1001, 1001 * 8192, true);
        check(file.tailBlocks == 0 && file.tailBytes == 0 && file.spans.size() == 3 && !file.spans.last().free && file.spans.last().to == 1000,
              "a file in use up to its end has nothing beyond the last extent");
    }
    // no free range at all
    {
        const FileFree file = freeOf({}, 500, 500 * 8192, true);
        check(file.known && file.ranges == 0 && file.bytes == 0 && file.spans.size() == 1 && !file.spans[0].free && usedShare(file) == 1.0,
              "a full file is one stretch in use");
    }
    // the ranges could not be read: nothing is called free or full
    {
        const FileFree file = freeOf({}, 500, 500 * 8192, false);
        check(!file.known && file.spans.isEmpty() && usedShare(file) < 0, "free space not read: unknown, not zero");
    }
    // the size of the file is not known: ranges and bytes, no strip to the end, no tail
    {
        const FileFree file = freeOf({ range(101, 100) }, 0, 0, true);
        check(file.known && !file.sized && file.bytes == 100 * 8192 && file.tailBlocks == 0 && usedShare(file) < 0
              && file.spans.size() == 2 && file.spans.last().free, "file size not known: no share, no end of file");
    }
    // a range past the end (the file was made smaller between the two reads) is cut, one wholly past it left out
    {
        const FileFree file = freeOf({ range(951, 100), range(2000, 10) }, 1001, 1001 * 8192, true);
        check(file.bytes == 50 * 8192 && file.tailBlocks == 50 && file.spans.last().to == 1000, "ranges past the end of the file are cut to it");
    }
    // overlapping ranges are not counted twice
    {
        const FileFree file = freeOf({ range(101, 100), range(151, 100) }, 1001, 1001 * 8192, true);
        check(file.bytes == 150 * 8192 && file.largest == 150 * 8192, "ranges over one another are not counted twice");
    }
    // ranges of no blocks are passed over
    {
        const FileFree file = freeOf({ range(101, 0), range(300, 10) }, 1001, 1001 * 8192, true);
        check(file.bytes == 10 * 8192 && file.spans.size() == 3, "a range of no blocks is nothing");
    }

    // as the dictionary has it: a file of 1,056 blocks whose free range runs from block 808 to 1,055, its last
    {
        const FileFree file = freeOf({ range(808, 248) }, 1056, 1056 * 8192, true);
        check(file.tailBlocks == 248 && file.tailBytes == 248 * 8192 && file.spans.last().free && file.spans.last().to == 1055,
              "a free range up to the last block of the file (its size less one) is the free space at its end");
    }

    // a large file: 40,000,000 blocks of 8 KB in one range, then cut by the end of the file and joined to a neighbor
    {
        const qint64 block = 8192, many = 40000000;
        FreeRange big;
        big.block = 101;
        big.blocks = many;
        big.bytes = many * block;
        const FileFree whole = freeOf({ big }, many + 101, (many + 101) * block, true);
        check(whole.bytes == many * block && whole.largest == many * block && whole.tailBytes == many * block,
              "a range of 40,000,000 blocks keeps its size");
        const FileFree cut = freeOf({ big }, many / 2 + 101, (many / 2 + 101) * block, true);
        check(cut.bytes == many / 2 * block && cut.tailBlocks == many / 2, "cut at the end of a smaller file: half of it");
        FreeRange over = big;
        over.block = 101 + many / 2;        // lies over the second half of the first and goes on as far again
        const FileFree joined = freeOf({ big, over }, 2 * many, 2 * many * block, true);
        check(joined.bytes == (many + many / 2) * block && joined.bytes > 0, "two large ranges over one another: counted once, and not negative");
        check(share(big.bytes, 1, 3) == big.bytes / 3 && share(big.bytes, 5, 5) == big.bytes && share(big.bytes, 0, 5) == 0, "a share of a range");
    }

    if (failed)
        std::printf("%d checks failed\n", failed);
    else
        std::printf("storagesummary: ok\n");
    return failed ? 1 : 0;
}
