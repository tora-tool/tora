
/* BEGIN_COMMON_COPYRIGHT_HEADER
 *
 * TOra - An Oracle Toolkit for DBA's and developers
 *
 * Shared/mixed copyright is held throughout files in this product
 *
 * Portions Copyright (C) 2000-2001 Underscore AB
 * Portions Copyright (C) 2003-2005 Quest Software, Inc.
 * Portions Copyright (C) 2004-2013 Numerous Other Contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation;  only version 2 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.txt.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#include "core/todiff.h"

#include <QtCore/QHash>

#include <vector>

// The algorithm is E. W. Myers, "An O(ND) Difference Algorithm and Its
// Variations", Algorithmica 1 (1986): the greedy search for the shortest
// edit script, keeping the furthest point reached on each diagonal for
// every number of edits so that the path can be walked back.

QList<toDiffLine> toDiffLines(const QStringList &before, const QStringList &after)
{
    // Compare numbers, not strings: equal lines get equal numbers
    QHash<QString, int> numbers;
    auto number = [&numbers](const QStringList &lines)
    {
        std::vector<int> result;
        result.reserve(lines.size());
        for (const QString &line : lines)
        {
            auto it = numbers.constFind(line);
            if (it == numbers.constEnd())
                it = numbers.insert(line, int(numbers.size()));
            result.push_back(it.value());
        }
        return result;
    };
    const std::vector<int> a = number(before), b = number(after);
    const int n = int(a.size()), m = int(b.size());

    // Lines that both texts start and end with need no search
    int head = 0;
    while (head < n && head < m && a[head] == b[head])
        ++head;
    int tail = 0;
    while (tail < n - head && tail < m - head && a[n - 1 - tail] == b[m - 1 - tail])
        ++tail;
    const int an = n - head - tail, bm = m - head - tail;

    // furthest[k + offset] is the furthest x reached on diagonal k = x - y.
    // trace[d] is that row as it was before the step with d edits.
    const int max = an + bm;
    const int offset = max + 1;
    std::vector<int> furthest(2 * max + 3, 0);
    std::vector<std::vector<int>> trace;
    int edits = -1;
    for (int d = 0; d <= max && edits < 0; ++d)
    {
        trace.push_back(std::vector<int>(furthest.begin() + (offset - d - 1), furthest.begin() + (offset + d + 2)));
        for (int k = -d; k <= d; k += 2)
        {
            int x;
            if (k == -d || (k != d && furthest[offset + k - 1] < furthest[offset + k + 1]))
                x = furthest[offset + k + 1];           // down: a line of "after" is added
            else
                x = furthest[offset + k - 1] + 1;       // right: a line of "before" is removed
            int y = x - k;
            while (x < an && y < bm && a[head + x] == b[head + y])
            {
                ++x;
                ++y;
            }
            furthest[offset + k] = x;
            if (x >= an && y >= bm)
            {
                edits = d;
                break;
            }
        }
    }

    // Walk back from the end. The lines come out last to first.
    QList<toDiffLine> reversed;
    for (int i = 0; i < tail; ++i)
        reversed.append({ toDiffLine::Common, before.at(n - 1 - i) });
    int x = an, y = bm;
    for (int d = edits; d > 0; --d)
    {
        // trace[d] holds diagonals -d-1 .. d+1 of the row before step d
        const std::vector<int> &row = trace[d];
        auto at = [&row, d](int k) { return row[k + d + 1]; };
        const int k = x - y;
        const bool down = k == -d || (k != d && at(k - 1) < at(k + 1));
        const int previousK = down ? k + 1 : k - 1;
        const int previousX = at(previousK);
        const int previousY = previousX - previousK;
        while (x > previousX && y > previousY)
        {
            --x;
            --y;
            reversed.append({ toDiffLine::Common, before.at(head + x) });
        }
        if (down)
        {
            --y;
            reversed.append({ toDiffLine::Added, after.at(head + y) });
        }
        else
        {
            --x;
            reversed.append({ toDiffLine::Removed, before.at(head + x) });
        }
    }
    while (x > 0 && y > 0)
    {
        --x;
        --y;
        reversed.append({ toDiffLine::Common, before.at(head + x) });
    }
    for (int i = head - 1; i >= 0; --i)
        reversed.append({ toDiffLine::Common, before.at(i) });

    // In order, and within each run of changes the removed lines first
    QList<toDiffLine> result;
    result.reserve(reversed.size());
    QList<toDiffLine> added;
    for (auto it = reversed.crbegin(); it != reversed.crend(); ++it)
    {
        if (it->kind == toDiffLine::Added)
        {
            added.append(*it);
            continue;
        }
        if (it->kind == toDiffLine::Common)
        {
            result += added;
            added.clear();
        }
        result.append(*it);
    }
    result += added;
    return result;
}
