// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QtGui/QColor>
#include <QtGui/QIcon>
#include <QtGui/QPixmap>

/** The outline icons of the Flow workspace: one drawing each, in whatever
 * color the appearance in effect asks for. */
namespace toFlowIcons
{
    /** @param name   one of the names in the table of toflowicons.cpp
     *  @param extent side in pixels, before the screen's scale */
    QPixmap pixmap(const QString &name, const QColor &color, int extent = 17);
    /** Normal and disabled in one icon */
    QIcon icon(const QString &name, const QColor &color, const QColor &disabled, int extent = 17);
    /** TOra's mark, for the top row */
    QPixmap mark(const QColor &color, int height);
    /** The icon of an object kind or a file in the column at the left: this
     * drawing in Flow, the icon set's own in the other looks */
    QIcon shown(const QString &name, const QColor &color, int extent = 17);
    QPixmap shownPixmap(const QString &name, const QColor &color, int extent = 17);
}
