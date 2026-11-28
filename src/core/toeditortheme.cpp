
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


#include "core/toeditortheme.h"
#include "core/toconfiguration.h"
#include "core/toeditorconfiguration.h"
#include "core/tosyntaxanalyzer.h"
#include "core/utils.h"

#include <QtCore/QMetaEnum>
#include <QtGui/QFontDatabase>
#include <QtGui/QGuiApplication>
#include <QtGui/QPalette>

namespace
{
    struct ClassColor
    {
        int wordClass;
        const char *light;
        const char *dark;
    };

    // The syntax classes that stand out from plain text. The colors are picked
    // to read well on the paper of each scheme and to go with the icons: blue
    // for the language, green for text, amber for numbers and quoted names.
    // SQL*Plus keywords are left plain: the SQL lexer of QScintilla takes
    // abbreviations such as "ap" and "a" for them, which are common aliases.
    const ClassColor CLASS_COLORS[] =
    {
        { toSyntaxAnalyzer::Keyword,            "#0550ae", "#79c0ff" },
        { toSyntaxAnalyzer::KeywordSet5,        "#8250df", "#d2a8ff" }, // builtin functions
        { toSyntaxAnalyzer::PlusPrompt,         "#6e7781", "#8b949e" }, // SQL*Plus command lines
        { toSyntaxAnalyzer::SingleQuotedString, "#0a7d32", "#7ee787" },
        { toSyntaxAnalyzer::DoubleQuotedString, "#953800", "#ffa657" }, // "quoted identifier"
        { toSyntaxAnalyzer::QuotedIdentifier,   "#953800", "#ffa657" },
        { toSyntaxAnalyzer::Number,             "#b35900", "#e3b341" },
        { toSyntaxAnalyzer::Comment,            "#6e7781", "#8b949e" },
        { toSyntaxAnalyzer::BindVariable,       "#bf3989", "#f778ba" },
    };

    int schemeOption()
    {
        return toConfigurationNewSingle::Instance().option(ToConfiguration::Editor::ColorSchemeInt).toInt();
    }

    bool desktopIsDark()
    {
        const QPalette palette = QGuiApplication::palette();
        return palette.color(QPalette::Base).lightness() < 128;
    }

    QFont codeFont()
    {
        return Utils::toStringToFont(toConfigurationNewSingle::Instance().option(ToConfiguration::Editor::ConfCodeFont).toString());
    }
}

bool toEditorTheme::isDark()
{
    switch (schemeOption())
    {
        case Light:
            return false;
        case Dark:
            return true;
        case Custom:
        {
            // The user's styles say what the paper is
            const toStylesMap own = toConfigurationNewSingle::Instance().option(ToConfiguration::Editor::EditStyleMap).value<toStylesMap>();
            return own.value(toSyntaxAnalyzer::Default).BGColor.lightness() < 128;
        }
        default:
            return desktopIsDark();
    }
}

QFont toEditorTheme::defaultCodeFont()
{
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPointSize(11);
    return font;
}

toStylesMap toEditorTheme::builtinStyles(bool dark, const QFont &font)
{
    // Follow the desktop's own colors for paper and text when it is of the
    // wanted kind, so the editor matches the rest of the window
    const QPalette palette = QGuiApplication::palette();
    const bool desktopMatches = desktopIsDark() == dark;
    const QColor paper = desktopMatches ? palette.color(QPalette::Base) : QColor(dark ? "#1e2227" : "#ffffff");
    const QColor text = desktopMatches ? palette.color(QPalette::Text) : QColor(dark ? "#e6edf3" : "#24292f");

    toStylesMap retval;
    const QMetaEnum classes(ENUM_REF(toSyntaxAnalyzer, WordClassEnum));
    for (int idx = 0; idx < classes.keyCount(); idx++)
        retval.insert(classes.value(idx), toStyle(classes.key(idx), text, paper, font));
    for (const ClassColor &c : CLASS_COLORS)
        retval[c.wordClass].FGColor = QColor(dark ? c.dark : c.light);
    return retval;
}

toStylesMap toEditorTheme::styles()
{
    if (schemeOption() == Custom)
        return toConfigurationNewSingle::Instance().option(ToConfiguration::Editor::EditStyleMap).value<toStylesMap>();
    return builtinStyles(isDark(), codeFont());
}

toEditorTheme::Colors toEditorTheme::colors()
{
    const bool dark = isDark();
    const toStylesMap current = styles();
    const toStyle plain = current.value(toSyntaxAnalyzer::Default);

    Colors retval;
    retval.paper = plain.BGColor;
    retval.text = plain.FGColor;
    // The margin is the paper moved a little towards the text
    retval.marginPaper = dark ? retval.paper.lighter(125) : retval.paper.darker(104);
    retval.marginText = current.value(toSyntaxAnalyzer::Comment).FGColor;
    retval.caretLine = QColor(dark ? "#79c0ff" : "#3daee9");
    retval.matchedBrace = QColor(dark ? "#3b5f8a" : "#b6e3ff");
    retval.unmatchedBrace = QColor(dark ? "#ff7b72" : "#cf222e");
    retval.bindVariable = current.value(toSyntaxAnalyzer::BindVariable).FGColor;
    return retval;
}
