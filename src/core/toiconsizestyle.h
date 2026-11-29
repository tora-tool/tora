// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams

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
