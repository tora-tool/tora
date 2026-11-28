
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

#include <QtCore/QString>

/** The size of the icons on toolbars and on the tabs of docked windows.
 *
 *  TOra draws them at the size chosen in Preferences, Global (Small 16,
 *  Medium 24 or Large 32 pixels) rather than at the desktop's default. The
 *  size is in Qt's logical pixels, so the display's scale factor applies on
 *  top of it.
 *
 *  The size is set through the application style: the chosen style is
 *  wrapped in a proxy style that answers the icon size metrics, so it holds
 *  for every toolbar, however it was made.
 */
namespace toIconSizeStyle
{
    /** The extent in pixels of toolbar icons, from the preference */
    int toolbarIconExtent();

    /** Makes the style of the given name, or the current style if the name is
     *  empty, the application style, with TOra's icon sizes. Applies a changed
     *  icon size preference too.
     *  @return false if there is no style of that name
     */
    bool setStyle(const QString &name = QString());
}
