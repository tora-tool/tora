// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QtCore/QList>

#include <algorithm>

/**
 * The width a grid's widest columns are cut to when they are fitted to what
 * is in them: the largest that lets every column fit the room, at most
 * ceiling, never under floor. Narrower columns keep their whole width.
 */
inline int toColumnCut(const QList<int> &wanted, int room, int floor, int ceiling)
{
    const auto sum = [&wanted](int cut)
    {
        int total = 0;
        for (int width : wanted)
            total += std::min(width, cut);
        return total;
    };
    if (sum(ceiling) <= room)
        return ceiling;
    for (int cut = ceiling - 10; cut > floor; cut -= 10)
        if (sum(cut) <= room)
            return cut;
    return floor;
}
