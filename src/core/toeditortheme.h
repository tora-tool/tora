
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
#include "core/tostyle.h"

#include <QtGui/QColor>
#include <QtGui/QFont>

/** The look of the SQL editors: colors of the syntax classes and of the
 *  editor's own parts, in a light and a dark scheme.
 *
 *  Which scheme applies is the option Editor::ColorSchemeInt: follow the
 *  desktop (the default), always light, always dark, or the user's own styles
 *  from Editor::EditStyleMap as edited in Preferences.
 */
namespace toEditorTheme
{
    enum Scheme
    {
        FollowDesktop = 0,
        Light = 1,
        Dark = 2,
        Custom = 3
    };

    /** Colors of the parts of an editor that are not text styles */
    struct Colors
    {
        QColor paper;            // background of the text
        QColor text;             // plain text
        QColor marginPaper;      // line number margin
        QColor marginText;
        QColor caretLine;        // tint of the line the cursor is on; its strength is Editor::CaretLineAlphaInt
        QColor matchedBrace;     // background of a pair of matching parentheses
        QColor unmatchedBrace;   // text of a parenthesis without a partner
        QColor bindVariable;
    };

    /** True when the scheme in effect is a dark one */
    TORA_EXPORT bool isDark();

    /** The styles of the syntax classes in effect, by toSyntaxAnalyzer::WordClassEnum */
    TORA_EXPORT toStylesMap styles();

    /** The built in styles of the light or the dark scheme, in the given font */
    TORA_EXPORT toStylesMap builtinStyles(bool dark, const QFont &font);

    /** The colors in effect for the parts of an editor */
    TORA_EXPORT Colors colors();

    /** The font for code: the system's fixed width font at a comfortable size */
    TORA_EXPORT QFont defaultCodeFont();
}
