// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QtGui/QColor>

/** The colors of TOra's own appearances, Light and Dark: one table that the
 * palette, the style sheet, the painted parts and the icons read. */
struct toLookTokens
{
    QColor paper, panel, sub, line, ink, soft, hover, faint, on, mint, solid, gold, blue, pink, row, mark, glow, two, top;
    // the top row's own text and lines: these are the dark ones
    QColor topInk { "#edf4ff" }, topLine { "#263b50" }, topHover { "#22394e" }, topSoft { "#90a8c1" };
    QColor lookFill { "#1e354d" }, lookLine { "#425870" }, lookIcon { "#ffbf60" }, brand { "#ffb448" }, live { "#18c495" };
};

namespace toLook
{
    const toLookTokens &tokens(bool dark);
    /** Those of the appearance in effect (a dark window: the dark ones); in
     * the other looks' column at the left, made from the window's palette */
    const toLookTokens &tokens();
    /** The other looks' column is in effect: tokens() follows the palette */
    void tokensFromPalette(bool on);
    bool paletteTokens();
    /** The window is dark, whoever made it so */
    bool dark();
}
