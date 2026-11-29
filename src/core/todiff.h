// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/tora_export.h"

#include <QtCore/QList>
#include <QtCore/QString>
#include <QtCore/QStringList>

/** One line of a comparison of two texts */
struct toDiffLine
{
    enum Kind { Common, Removed, Added };

    Kind kind;
    QString text;
};

/** Compares two texts line by line and returns the lines of both in order:
 * those they share, those only "before" has and those only "after" has.
 * The result has as few removed and added lines as possible. Where lines
 * were replaced, the removed ones come before the added ones. */
TORA_EXPORT QList<toDiffLine> toDiffLines(const QStringList &before, const QStringList &after);
