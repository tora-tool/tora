// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "core/tolook.h"

#include <QtCore/QSettings>
#include <QtGui/QPalette>
#include <QtWidgets/QApplication>
#include <QtWidgets/QStyleFactory>

namespace
{
    const char ThemeKey[] = "Look/Theme";               // "modern", "system" or "flow"
    const char Tools[] = "Look/ToolsToolbar";           // "compact" or "all"
    const char QueryModel[] = "Look/QueryModelOpens";   // true or false
}

void toLook::settle(bool inUse)
{
    QSettings settings;
    if (!settings.contains(ThemeKey))
        settings.setValue(ThemeKey, inUse ? "system" : "modern");
    if (!settings.contains(Tools))
        settings.setValue(Tools, inUse ? "all" : "compact");
    if (!settings.contains(QueryModel))
        settings.setValue(QueryModel, !inUse);
}

toLook::Theme toLook::theme()
{
    const QString saved = QSettings().value(ThemeKey, "modern").toString();
    if (saved == QLatin1String("flow"))
        return Theme::Flow;
    return saved == QLatin1String("modern") ? Theme::Modern : Theme::System;
}

void toLook::setTheme(Theme choice)
{
    QSettings().setValue(ThemeKey, choice == Theme::Flow ? "flow" : choice == Theme::Modern ? "modern" : "system");
}

bool toLook::modern()
{
    return theme() == Theme::Modern;
}

void toLook::setModern(bool on)
{
    setTheme(on ? Theme::Modern : Theme::System);
}

bool toLook::compactTools()
{
    return QSettings().value(Tools, "compact").toString() == QLatin1String("compact");
}

void toLook::setCompactTools(bool on)
{
    QSettings().setValue(Tools, on ? "compact" : "all");
}

bool toLook::queryModelOpens()
{
    return QSettings().value(QueryModel, true).toBool();
}

void toLook::setQueryModelOpens(bool on)
{
    QSettings().setValue(QueryModel, on);
}

QString toLook::modernStyle()
{
#ifdef Q_OS_WIN
    // Qt's own modern look there (Qt 6.7 and later have it)
    if (QStyleFactory::keys().contains(QLatin1String("windows11"), Qt::CaseInsensitive))
        return QStringLiteral("windows11");
#endif
    return QString();
}

QString toLook::modernStyleSheet()
{
    // Colors are the palette's, so the sheet is light or dark as the system
    // is. Tabs are not in it: TOra's style draws them (core/toiconsizestyle).
    return QStringLiteral(
               // toolbars: flat, with room; a button has a frame under the mouse only
               "QToolBar { border: none; padding: 3px 4px; spacing: 2px; }\n"
               "QToolBar::separator:horizontal { width: 1px; margin: 5px 4px; background: palette(mid); }\n"
               "QToolBar::separator:vertical { height: 1px; margin: 4px 5px; background: palette(mid); }\n"
               "QToolBar QToolButton { border: 1px solid transparent; border-radius: 4px; padding: 3px; }\n"
               "QToolBar QToolButton:hover:enabled { border-color: palette(mid); background: palette(base); }\n"
               "QToolBar QToolButton:pressed, QToolBar QToolButton:checked { border-color: palette(mid); background: palette(midlight); }\n"
               "QToolBar QToolButton[popupMode=\"1\"] { padding-right: 15px; }\n"
               "QToolBar QToolButton::menu-button { border: none; width: 14px; }\n"
               // (the button that shows what did not fit keeps the style's own drawing)
               "QToolBar QToolButton#qt_toolbar_ext_button { border: none; padding: 0px; border-radius: 0px; }\n"
               // the headings of grids and lists: room round the text
               "QHeaderView::section { padding: 4px 8px; }\n"
               // panels at the sides: a title with room and one thin line under it, no box
               "QDockWidget::title { padding: 5px 8px; background: palette(window); border: none; border-bottom: 1px solid palette(mid); }\n"
               // the lines between the panels and the work area: thin, the highlight color when taken
               "QMainWindow::separator { width: 4px; height: 4px; background: palette(window); }\n"
               "QMainWindow::separator:hover { background: palette(highlight); }\n"
               "QSplitter::handle:hover { background: palette(highlight); }\n"
               // the status bar: no boxes round its parts
               "QStatusBar::item { border: none; }\n"
               "QStatusBar { border-top: 1px solid palette(mid); }\n");
}

QString toLook::styleSheet()
{
    const Theme choice = theme();
    if (choice == Theme::Flow)
    {
        // Follow the desktop for contrast. Scope the colors to the shell so
        // syntax colors, cells and the user's connection colors stay intact.
        const bool dark = QApplication::palette().color(QPalette::Window).lightness() < 128;
        const QString surface = dark ? QStringLiteral("#0b1625") : QStringLiteral("#eef4fa");
        const QString divider = dark ? QStringLiteral("#31465d") : QStringLiteral("#becedd");
        const QString hover = dark ? QStringLiteral("#143344") : QStringLiteral("#d5f2ef");
        const QString teal = dark ? QStringLiteral("#58e6cc") : QStringLiteral("#007468");
        const QString text = dark ? QStringLiteral("#edf3fc") : QStringLiteral("#162d45");
        return modernStyleSheet() + QStringLiteral(
            "QMenuBar, QToolBar, QStatusBar, QTabBar { background: %1; color: %5; }\n"
            "QMenuBar, QToolBar { border-bottom: 1px solid %2; }\n"
            "QMenuBar::item { background: transparent; }\n"
            "QMenuBar::item:selected, QToolBar QToolButton:enabled:hover, QToolBar QToolButton:checked { background: %3; }\n"
            "QToolBar QToolButton:enabled { color: %5; }\n"
            "QToolBar QToolButton:enabled:hover, QToolBar QToolButton:checked { border-color: %4; }\n"
            "QToolBar::separator:horizontal, QMainWindow::separator { background: %2; }\n"
            "QMainWindow::separator:hover, QSplitter::handle:hover { background: %4; }\n"
            "QDockWidget::title { background: %1; color: %5; border-bottom: 1px solid %2; }\n"
            "QHeaderView::section { background: %1; color: %5; border: none; border-bottom: 1px solid %2; }\n"
            "QHeaderView::section:horizontal:hover { background: %3; }\n"
            "QStatusBar { border-top: 1px solid %2; }\n"
            "QToolBar#worksheetToolbar { padding: 5px 8px; spacing: 5px; }\n"
            "QToolBar#worksheetToolbar QToolButton#worksheetRun, QToolButton#worksheetRunScript,"
            "QToolButton#worksheetExplain, QToolButton#worksheetCommit, QToolButton#worksheetRollback {"
            " padding: 5px 10px; border: 1px solid %2; border-radius: 5px; }\n"
            "QToolBar#worksheetToolbar QToolButton#worksheetRun:enabled { background: %4; color: %6; border-color: %4; font-weight: 600; }\n"
            "QToolBar#worksheetToolbar QToolButton#worksheetRun:enabled:hover { background: %7; border-color: %7; }\n"
            "QToolBar#worksheetToolbar QToolButton#worksheetRun:enabled:pressed { background: %3; color: %5; }\n"
            "QToolBar#worksheetToolbar QToolButton:enabled:focus { border: 1px solid %5; }\n"
            "QWidget#worksheetFlow, QWidget#worksheetFlow QLabel { background: %1; color: %5; }\n"
            "QWidget#worksheetFlow QComboBox, QWidget#worksheetFlow QToolButton {"
            " background: %1; border: 1px solid %2; border-radius: 4px; padding: 3px 6px; }\n"
            "QWidget#worksheetFlow QComboBox:focus, QWidget#worksheetFlow QToolButton:focus,"
            "QWidget#worksheetFlow QComboBox:hover, QWidget#worksheetFlow QToolButton:enabled:hover {"
            " background: %3; border-color: %4; }\n")
            .arg(surface, divider, hover, teal, text, dark ? QStringLiteral("#04242b") : QStringLiteral("#ffffff"),
                 dark ? QStringLiteral("#82f2da") : QStringLiteral("#005d55"));
    }
    if (choice == Theme::System || !modernStyle().isEmpty())
        return QString();
    return modernStyleSheet();
}

void toLook::apply()
{
    if (qApp)
    {
        const QString sheet = styleSheet();
        if (qApp->styleSheet() != sheet)
            qApp->setStyleSheet(sheet);
    }
}
