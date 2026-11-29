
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

    /** The name an icon was asked for by; empty if it is not one of these */
    TORA_EXPORT QString name(const QIcon &icon);

    /** The icon drawn as a square pixmap of the given extent, for the places that take no QIcon */
    TORA_EXPORT QPixmap pixmap(const QString &name, int extent = 16);
}
