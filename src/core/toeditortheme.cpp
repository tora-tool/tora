// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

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

    // Leave SQL*Plus keywords plain because QScintilla treats common aliases
    // such as "a" and "ap" as abbreviations. Keep light-theme contrast at least
    // 4.5:1 against white and the default current-line tint.
    const ClassColor CLASS_COLORS[] =
    {
        { toSyntaxAnalyzer::Keyword,            "#0550ae", "#79c0ff" },
        { toSyntaxAnalyzer::KeywordSet5,        "#7c47dd", "#d2a8ff" }, // builtin functions
        { toSyntaxAnalyzer::PlusPrompt,         "#616972", "#8b949e" }, // SQL*Plus command lines
        { toSyntaxAnalyzer::SingleQuotedString, "#0a7d32", "#7ee787" },
        { toSyntaxAnalyzer::DoubleQuotedString, "#953800", "#ffa657" }, // "quoted identifier"
        { toSyntaxAnalyzer::QuotedIdentifier,   "#953800", "#ffa657" },
        { toSyntaxAnalyzer::Number,             "#a45100", "#e3b341" },
        { toSyntaxAnalyzer::Comment,            "#616972", "#8b949e" },
        { toSyntaxAnalyzer::BindVariable,       "#b33581", "#f778ba" },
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

bool toEditorTheme::mendSavedCodeFont()
{
    using namespace ToConfiguration;
    toConfiguration &settings = toConfigurationNewSingle::Instance();
    const QString saved = settings.option(Editor::ConfCodeFont).toString();
    if (!saved.startsWith(QLatin1Char('.')))
        return false;
    settings.setOption(Editor::ConfCodeFont, QVariant(defaultCodeFont().toString()));
    settings.saveAll();
    return true;
}

QFont toEditorTheme::defaultCodeFont()
{
    // The fixed font each system draws well: Windows names Courier New, whose
    // thin strokes come out faded; on macOS Menlo, the Terminal's font
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
#if defined(Q_OS_WIN)
    for (const char *family : {"Cascadia Mono", "Consolas"})
        if (QFontDatabase::hasFamily(QString::fromLatin1(family)))
        {
            font = QFont(QString::fromLatin1(family));
            break;
        }
#elif defined(Q_OS_MACOS)
    if (QFontDatabase::hasFamily(QStringLiteral("Menlo")))
        font = QFont(QStringLiteral("Menlo"));
#endif
    font.setPointSize(11);
    return font;
}

QFont toEditorTheme::fixedFont()
{
    QFont font = defaultCodeFont();
    font.setPointSizeF(QGuiApplication::font().pointSizeF() > 0 ? QGuiApplication::font().pointSizeF() : 10);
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
    // Light cyan and light magenta as TOra always had them, deep tints of the two in the dark
    retval.statementPaper = dark ? QColor("#1c4148") : QColor(Qt::cyan).lighter(180);
    retval.statementPaperAlt = dark ? QColor("#4a2645") : QColor(Qt::magenta).lighter(180);
    return retval;
}
