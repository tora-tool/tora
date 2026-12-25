// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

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
        QColor statementPaper;   // the margin of the lines of each statement, two colors taking turns
        QColor statementPaperAlt;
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
    // A saved code font that is the system's own interface font (its family begins with a dot; no
    // font dialog offers it) was never chosen for code: Preferences once saved it for a field left
    // alone. It gives way to the default. True when a setting was changed.
    TORA_EXPORT bool mendSavedCodeFont();

    /** That font at the size of the program's other text: for panes that show code or output */
    TORA_EXPORT QFont fixedFont();
}
