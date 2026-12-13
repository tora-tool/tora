// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "core/tolook.h"

#include <QtCore/QSettings>
#include <QtWidgets/QApplication>
#include <QtWidgets/QStyleFactory>

namespace
{
    const char Theme[] = "Look/Theme";                  // "modern" or "system"
    const char Tools[] = "Look/ToolsToolbar";           // "compact" or "all"
    const char QueryModel[] = "Look/QueryModelOpens";   // true or false
}

void toLook::settle(bool inUse)
{
    QSettings settings;
    if (!settings.contains(Theme))
        settings.setValue(Theme, inUse ? "system" : "modern");
    if (!settings.contains(Tools))
        settings.setValue(Tools, inUse ? "all" : "compact");
    if (!settings.contains(QueryModel))
        settings.setValue(QueryModel, !inUse);
}

bool toLook::modern()
{
    return QSettings().value(Theme, "modern").toString() == QLatin1String("modern");
}

void toLook::setModern(bool on)
{
    QSettings().setValue(Theme, on ? "modern" : "system");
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
    if (!modern() || !modernStyle().isEmpty())
        return QString();
    return modernStyleSheet();
}

void toLook::apply()
{
    if (qApp && qApp->styleSheet() != styleSheet())
        qApp->setStyleSheet(styleSheet());
}
