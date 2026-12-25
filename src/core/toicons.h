// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/tora_export.h"

#include <QtCore/QString>
#include <QtGui/QIcon>
#include <QtGui/QPixmap>

/** TOra's icons.
 *
 *  They are SVG files in src/icons/classic, named after what they stand for
 *  in TOra ("commit", "addtable"): the original icons redrawn as vectors and
 *  drawn at whatever size is asked for. At 16 pixels the original bitmap in
 *  src/icons/classic/16 is drawn instead, where there is one. The README in
 *  that directory says how they are made and how one is added.
 */
namespace toIcons
{
    /** The icon of the given name, a null icon if there is none */
    TORA_EXPORT QIcon icon(const QString &name);
    /** The icon of that name from the classic set, whatever set is in use */
    TORA_EXPORT QIcon classic(const QString &name);

    /** The name an icon was asked for by; empty if it is not one of these */
    TORA_EXPORT QString name(const QIcon &icon);

    /** The icon drawn as a square pixmap of the given extent, for the places that take no QIcon */
    TORA_EXPORT QPixmap pixmap(const QString &name, int extent = 16);

    /** TOra's own icon, the logo (src/icons/tora.svg), for its windows */
    TORA_EXPORT QIcon application();
}
