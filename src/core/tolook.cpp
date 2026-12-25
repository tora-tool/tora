// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "core/tolook.h"
#include "core/tolooktokens.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QSettings>
#include <QtCore/QProcess>
#include <QtCore/QCoreApplication>
#include <QtCore/QStandardPaths>
#include <QtCore/QTextStream>
#include <QtGui/QPalette>
#include <QtGui/QStyleHints>
#include <QtWidgets/QApplication>
#include <QtWidgets/QLabel>
#include <QtWidgets/QStyleFactory>

namespace
{
    const char ThemeKey[] = "Look/Theme";               // "modern", "system" or "flow"
    const char Tools[] = "Look/ToolsToolbar";           // "compact" or "all"
    const char QueryModel[] = "Look/QueryModelOpens";   // true or false
    const char AppearanceKey[] = "Look/Appearance";     // "system", "light" or "dark"

    QPalette ownPalette(bool dark)
    {
        const toLookTokens &t = toLook::tokens(dark);
        QPalette p;
        p.setColor(QPalette::Window, t.panel);
        p.setColor(QPalette::WindowText, t.ink);
        p.setColor(QPalette::Base, t.paper);
        p.setColor(QPalette::AlternateBase, t.sub);
        p.setColor(QPalette::Text, t.ink);
        p.setColor(QPalette::Button, t.panel);
        p.setColor(QPalette::ButtonText, t.ink);
        p.setColor(QPalette::BrightText, dark ? QColor(Qt::white) : QColor(Qt::black));
        p.setColor(QPalette::ToolTipBase, dark ? QColor("#192f46") : t.paper);
        p.setColor(QPalette::ToolTipText, dark ? QColor(Qt::white) : t.ink);
        p.setColor(QPalette::Light, dark ? t.hover : QColor(Qt::white));
        p.setColor(QPalette::Midlight, t.sub);
        p.setColor(QPalette::Mid, t.line);
        p.setColor(QPalette::Dark, dark ? QColor("#050c15") : t.faint);
        p.setColor(QPalette::Shadow, dark ? QColor("#02060c") : t.soft);
        p.setColor(QPalette::Highlight, dark ? QColor("#1f4f7d") : QColor("#bcd9f5"));
        p.setColor(QPalette::HighlightedText, dark ? QColor(Qt::white) : t.ink);
        p.setColor(QPalette::PlaceholderText, t.soft);
        p.setColor(QPalette::Link, t.mint);
        p.setColor(QPalette::LinkVisited, t.mint);
        for (QPalette::ColorRole role : { QPalette::Text, QPalette::WindowText, QPalette::ButtonText })
            p.setColor(QPalette::Disabled, role, t.faint);
        return p;
    }
}

const toLookTokens &toLook::tokens(bool dark)
{
    // the top row is light with the rest
    static const toLookTokens light = []()
    {
        toLookTokens t {
            "#ffffff", "#f6f9fc", "#eef3f8", "#d5dfe9", "#152a42", "#546b82", "#e6eef7", "#788b9d", "#d8f2ee", "#007569",
            "#ffffff", "#a55900", "#225eac", "#9045ac", "#eef5fc", "#f8a22b", "#049689", "#528ae2", "#f6f9fc" };
        t.topInk = t.ink; t.topLine = t.line; t.topHover = t.hover; t.topSoft = t.soft;
        t.lookFill = t.paper; t.lookLine = t.line; t.lookIcon = t.gold;
        return t;
    }();
    static const toLookTokens night {
        "#091523", "#0e1d2e", "#102337", "#293c51", "#eaf2fc", "#a7bbd2", "#1a3048", "#849cb6", "#113e44", "#56e5c9",
        "#062227", "#ffc067", "#86bfff", "#d6a2f9", "#112841", "#ffb33e", "#51f5d2", "#89baff", "#091421" };
    return dark ? night : light;
}

bool toLook::dark()
{
    return QApplication::palette().color(QPalette::Window).lightness() < 128;
}

namespace
{
    bool FromPalette = false;

    QColor blend(const QColor &from, const QColor &to, double share)
    {
        return QColor::fromRgbF(from.redF() + (to.redF() - from.redF()) * share,
                                from.greenF() + (to.greenF() - from.greenF()) * share,
                                from.blueF() + (to.blueF() - from.blueF()) * share);
    }

    toLookTokens fromPalette(const QPalette &p)
    {
        const QColor window = p.color(QPalette::Window), text = p.color(QPalette::WindowText);
        const QColor base = p.color(QPalette::Base), accent = p.color(QPalette::Highlight);
        toLookTokens t;
        t.paper = base;
        t.panel = window;
        t.sub = blend(window, text, 0.04);
        t.line = blend(window, text, 0.18);
        t.ink = text;
        t.soft = blend(text, window, 0.35);
        t.hover = blend(window, accent, 0.12);
        t.faint = blend(text, window, 0.55);
        t.on = blend(base, accent, 0.22);
        t.mint = text;
        t.solid = base;
        t.gold = p.color(QPalette::Link);
        t.blue = accent;
        t.pink = p.color(QPalette::LinkVisited);
        t.row = p.color(QPalette::AlternateBase);
        t.mark = accent;
        t.glow = accent.lighter(115);
        t.two = p.color(QPalette::AlternateBase);
        t.top = window;
        t.topInk = text; t.topLine = t.line; t.topHover = t.hover; t.topSoft = t.soft;
        t.lookFill = base; t.lookLine = t.line; t.lookIcon = t.gold;
        return t;
    }
}

const toLookTokens &toLook::tokens()
{
    if (!FromPalette)
        return tokens(dark());
    static toLookTokens own;
    static qint64 madeFor = -1;
    const QPalette palette = QApplication::palette();
    if (palette.cacheKey() != madeFor)
    {
        own = fromPalette(palette);
        madeFor = palette.cacheKey();
    }
    return own;
}

void toLook::tokensFromPalette(bool on)
{
    FromPalette = on;
}

bool toLook::paletteTokens()
{
    return FromPalette;
}

namespace
{
    // the theme this run draws with: a choice made in Preferences is for the next start, since the
    // window is built for one theme
    bool Running = false;
    toLook::Theme RunningTheme = toLook::Theme::Modern;
}

void toLook::settle(bool inUse)
{
    QSettings settings;
    if (!settings.contains(ThemeKey))
        settings.setValue(ThemeKey, inUse ? "system" : "flow");   // a new profile: the workspace, dark until chosen otherwise
    if (!settings.contains(Tools))
        settings.setValue(Tools, inUse ? "all" : "compact");
    if (!settings.contains(QueryModel))
        settings.setValue(QueryModel, !inUse);
    Running = false;        // read again: the profile's theme is written down only now
}

namespace
{
    bool RestartWanted = false;
}

void toLook::askRestart(bool wanted)
{
    RestartWanted = wanted;
}

void toLook::restartIfAsked()
{
    if (!RestartWanted)
        return;
    RestartWanted = false;
    QProcess::startDetached(QCoreApplication::applicationFilePath(), QCoreApplication::arguments().mid(1));
}

toLook::Theme toLook::savedTheme()
{
    const QString saved = QSettings().value(ThemeKey, "modern").toString();
    if (saved == QLatin1String("flow"))
        return Theme::Flow;
    return saved == QLatin1String("modern") ? Theme::Modern : Theme::System;
}

toLook::Theme toLook::theme()
{
    if (!Running)
    {
        RunningTheme = savedTheme();
        Running = true;
    }
    return RunningTheme;
}

void toLook::chooseTheme(Theme choice)
{
    QSettings().setValue(ThemeKey, choice == Theme::Flow ? "flow" : choice == Theme::Modern ? "modern" : "system");
}

void toLook::setTheme(Theme choice)
{
    chooseTheme(choice);
    RunningTheme = choice;
    Running = true;
}

bool toLook::modern()
{
    return theme() == Theme::Modern;
}

void toLook::setModern(bool on)
{
    setTheme(on ? Theme::Modern : Theme::System);
}

toLook::Appearance toLook::appearance()
{
    const QString saved = QSettings().value(AppearanceKey).toString();
    if (saved == QLatin1String("light"))
        return Appearance::Light;
    if (saved == QLatin1String("dark"))
        return Appearance::Dark;
    if (saved == QLatin1String("system"))
        return Appearance::System;
    return theme() == Theme::Flow ? Appearance::Dark : Appearance::System;   // not chosen yet
}

void toLook::setAppearance(Appearance choice)
{
    QSettings().setValue(AppearanceKey, choice == Appearance::Light ? "light" : choice == Appearance::Dark ? "dark" : "system");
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

// Flow changes the shared controls. Leave syntax editors, item delegates,
// warning labels, connection colors and native checkbox indicators alone.
static QString flowControls(bool dark)
{
    const QString paper = dark ? QStringLiteral("#091523") : QStringLiteral("#ffffff");
    const QString panel = dark ? QStringLiteral("#0e1d2e") : QStringLiteral("#f2f6fa");
    const QString border = dark ? QStringLiteral("#354a62") : QStringLiteral("#b5c6d7");
    const QString ink = dark ? QStringLiteral("#edf4ff") : QStringLiteral("#132b43");
    const QString soft = dark ? QStringLiteral("#a0b4ca") : QStringLiteral("#516881");
    const QString accent = dark ? QStringLiteral("#58e6cc") : QStringLiteral("#006f65");
    const QString selected = dark ? QStringLiteral("#17414d") : QStringLiteral("#d5f3ef");
    const QString accentText = dark ? QStringLiteral("#072127") : QStringLiteral("#ffffff");
    const QString amber = dark ? QStringLiteral("#ffbd59") : QStringLiteral("#945000");

    return QStringLiteral(R"QSS(
        QMainWindow, QDialog, toToolWidget, QDockWidget, QTabWidget, QStackedWidget {
            background-color: %2; color: %4;
        }
        QDialog, toToolWidget, QDockWidget { selection-background-color: %7; selection-color: %4; }
        QMenu { background: %2; color: %4; border: 1px solid %3; padding: 4px; }
        QMenu::item { padding: 5px 24px 5px 27px; border-radius: 3px; }
        QMenu::item:selected:enabled { background: %7; color: %4; }
        QMenu::item:disabled { color: %5; }
        QMenu::separator { height: 1px; margin: 4px 8px; background: %3; }
        QToolTip { background: %2; color: %4; border: 1px solid %3; padding: 4px; }
        QDialog QGroupBox, toToolWidget QGroupBox {
            background-color: %2; color: %4; margin-top: 0.8em;
            border: 1px solid %3; border-radius: 6px; padding: 6px 3px 3px 3px;
        }
        QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left;
                           left: 7px; padding: 0 5px; color: %4; }
        QGroupBox::title:disabled { color: %5; }
        QDialog QGroupBox[wholePage="bare"] { border: none; margin-top: 0; padding: 0; background: transparent; }
        QDialog QGroupBox[wholePage="named"] { border: none; padding: 6px 0 0 0; background: transparent; }
        QDialog QGroupBox[wholePage="named"]::title { left: 0; padding: 0; }
        QTableView, QTreeView, QListView {
            background-color: %1; alternate-background-color: @stripe@; color: %4;
            border: 1px solid %3; selection-background-color: %7; selection-color: %4;
        }
        QTableView { gridline-color: %3; }
        QTableView[flowGrid="true"] { border: none; }
        QTableView[flowGrid="true"]::item { border: none; border-bottom: 1px solid %3; padding: 7px 6px 0 6px; }
        QTableView[flowGrid="true"] QHeaderView::section:horizontal {
            padding: 7px 10px; border-bottom: 1px solid %3; }
        /* where a column ends and can be dragged wider or narrower */
        QHeaderView::section:horizontal { border-right: 1px solid %10; }
        QHeaderView::section:horizontal:last, QHeaderView::section:horizontal:only-one { border-right: none; }
        QTableCornerButton::section { background: %2; border: none; border-bottom: 1px solid %3; }
        /* the chosen row is marked by its color: no second box around the cell with the keyboard */
        QTreeView, QListView, QTableView { outline: 0; }
        /* the chosen row shows the same with and without the keyboard in the list */
        QTreeView::item:selected, QListView::item:selected { background: %7; color: %4; }
        QTreeView:focus, QListView:focus, QTableView:focus { border-color: %6; }
        QTreeView:disabled, QListView:disabled, QTableView:disabled { color: %5; }
        QTableView QLineEdit, QTreeView QLineEdit { padding: 0; border: 1px solid %6; }
        QDialog QLineEdit, QToolBar QLineEdit, toToolWidget QLineEdit, QDockWidget QLineEdit {
            background-color: %1; color: %4; padding: 3px 6px; border-radius: 4px; border: 1px solid %3;
        }
        QComboBox QLineEdit, QAbstractSpinBox QLineEdit, QAbstractItemView QLineEdit {
            padding: 0; border: none; background: transparent; color: %4;
        }
        QTableView QLineEdit, QTreeView QLineEdit, QListView QLineEdit { background-color: %1; border: 1px solid %6; }
        QLineEdit:enabled:focus { border-color: %6; }
        QLineEdit:disabled, QComboBox:disabled, QAbstractSpinBox:disabled { color: %5; }
        QComboBox, QAbstractSpinBox { color: %4; background-color: %1; selection-background-color: %7; selection-color: %4; }
        QComboBox QAbstractItemView { background-color: %1; color: %4; selection-background-color: %7; selection-color: %4; }
        /* code stands on the page as a grid does, without the style's sunken frame */
        toToolWidget QsciScintilla, toToolWidget QPlainTextEdit, toToolWidget Views--toSqlTextView { border: none; }
        /* one height for what stands in a tool's toolbar, the labeled button's */
        toToolWidget QToolBar QComboBox, toToolWidget QToolBar QAbstractSpinBox { min-height: 26px; }
        toToolWidget QToolBar QLineEdit { min-height: 20px; }
        QToolBar QToolButton#dataSum { font-size: 17px; }
        toResultTableData QToolBar { padding: 1px 4px; }
        toToolWidget QToolBar QComboBox QLineEdit, toToolWidget QToolBar QAbstractSpinBox QLineEdit { min-height: 0; }
        QToolBar#worksheetToolbar QToolButton#worksheetFocus:checked { background: %7; color: %6; border-color: %6; }
        QWidget#worksheetPlanFlow QLabel { color: %4; font-weight: 600; }
        QComboBox#browserObjectType { font-weight: 600; }
        QLineEdit#browserQuickFilter, QLineEdit#sessionFilter { padding: 4px 8px; }
        QDialog QPushButton, toToolWidget QPushButton, QDockWidget QPushButton {
            border: 1px solid %3; background: %2; color: %4; border-radius: 5px; padding: 4px 10px;
        }
        QPushButton:hover:enabled, QPushButton:checked:enabled { background: %7; border-color: %6; }
        QPushButton:focus:enabled { border-color: %6; }
        QPushButton:disabled { color: %5; }
        QDialogButtonBox { dialogbuttonbox-buttons-have-icons: 0; }
        QDialogButtonBox QPushButton, QPushButton#importCheck { padding: 4px 14px; min-width: 56px; }
        QDialogButtonBox QPushButton:default:enabled, QPushButton#importCheck:enabled {
            color: %8; background: %6; border-color: %6;
        }
        QDialogButtonBox QPushButton:default:enabled:focus, QPushButton#importCheck:enabled:focus { border-color: %4; }
        QPushButton:pressed:enabled, QDialogButtonBox QPushButton:default:enabled:pressed,
        QPushButton#importCheck:enabled:pressed { background: %7; color: %4; }
        QToolBar QToolButton[flowLabel="true"] { padding: 2px 8px; border-color: %3; }
        QToolBar#debuggerToolbar QToolButton[flowLabel="true"]:enabled { border-color: %9; }
        QToolBar QToolButton:enabled:focus, QToolBar#debuggerToolbar QToolButton:enabled:focus { border-color: %6; }
        QToolBar QToolButton:disabled { color: %5; }
        QListWidget#TabSelection { background: %1; border: none; padding: 4px; }
        QListWidget#TabSelection::item { padding: 6px 8px; border-left: 3px solid transparent; }
        QListWidget#TabSelection::item:hover { background: %2; }
        QListWidget#TabSelection::item:selected { border-left-color: %6; background: %7; color: %4; }
        QTabBar::tab:disabled { color: %5; }
        QProgressBar { background: %1; color: %4; border: 1px solid %3; border-radius: 4px; text-align: center; }
        QProgressBar::chunk { background-color: %7; border-right: 2px solid %6; }
        QSlider::groove:horizontal { height: 4px; background: %3; border-radius: 2px; }
        QSlider::groove:vertical { width: 4px; background: %3; border-radius: 2px; }
        QSlider::handle:horizontal { width: 12px; margin: -5px 0; background: %6; border-radius: 6px; }
        QSlider::handle:vertical { height: 12px; margin: 0 -5px; background: %6; border-radius: 6px; }
    )QSS").arg(paper, panel, border, ink, soft, accent, selected, accentText, amber)
     .arg(dark ? QStringLiteral("#34506e") : QStringLiteral("#b9c6d4"))
           .replace(QStringLiteral("@stripe@"), dark ? QStringLiteral("#11243a") : panel);
}

QString toLook::styleSheet()
{
    const Theme choice = theme();
    if (choice == Theme::Flow)
    {
        // Follow the desktop for contrast. Scope the colors to the shell so
        // syntax colors, cells and the user's connection colors stay intact.
        const bool dark = QApplication::palette().color(QPalette::Window).lightness() < 128;
        const toLookTokens &t = tokens(dark);
        const QString surface = t.panel.name(), divider = t.line.name(), hover = t.hover.name(), teal = t.mint.name(),
                      text = t.ink.name();
        return modernStyleSheet() + QStringLiteral(
            "QMenuBar, QToolBar, QStatusBar, QTabBar { background: %1; color: %5; }\n"
            "QMenuBar, QToolBar { border-bottom: 1px solid %2; }\n"
            "QMenuBar::item { background: transparent; }\n"
            "QMenuBar::item:selected, QToolBar QToolButton:enabled:hover, QToolBar QToolButton:checked { background: %3; }\n"
            "QToolBar QToolButton:enabled { color: %5; }\n"
            "QToolBar QToolButton:enabled:hover, QToolBar QToolButton:checked { border-color: %4; }\n"
            "QToolBar::separator:horizontal { background: %2; }\n"
            // a hairline to see, three pixels to take hold of
            "QMainWindow::separator:vertical, QSplitter::handle:horizontal { width: 3px; background:"
            " qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 %1, stop:0.33 %1, stop:0.34 %2, stop:0.66 %2, stop:0.67 %1, stop:1 %1); }\n"
            "QMainWindow::separator:horizontal, QSplitter::handle:vertical { height: 3px; background:"
            " qlineargradient(x1:0, y1:0, x2:0, y2:1, stop:0 %1, stop:0.33 %1, stop:0.34 %2, stop:0.66 %2, stop:0.67 %1, stop:1 %1); }\n"
            "QMainWindow::separator:hover, QSplitter::handle:hover { background: %4; }\n"
            // as high as the document tabs beside it, so the lines under them meet
            "QDockWidget::title { background: %1; color: %5; border-bottom: 1px solid %2; padding: 8px 8px; }\n"
            "QHeaderView::section { background: %1; color: %5; border: none; border-bottom: 1px solid %2; }\n"
            "QHeaderView::section:horizontal:hover { background: %3; }\n"
            // a list's heading starts where its cells start
            "QTreeView QHeaderView::section:horizontal { padding-left: 4px; }\n"
            "QStatusBar { border-top: 1px solid %2; }\n"
            "QToolBar#worksheetToolbar { padding: 5px 8px; spacing: 5px; }\n"
            "QToolBar#worksheetToolbar QToolButton#worksheetRun, QToolButton#worksheetRunScript,"
            "QToolButton#worksheetExplain, QToolButton#worksheetFocus, QToolButton#worksheetCommit, QToolButton#worksheetRollback,"
            "QToolButton#worksheetDebugButton {"
            " padding: 5px 10px; border: 1px solid %2; border-radius: 5px; }\n"
            // Debug: a quiet amber outline while it can run; focus still shows
            "QToolBar#worksheetToolbar QToolButton#worksheetDebugButton:enabled { border-color: %8; }\n"
            "QToolBar#worksheetToolbar QToolButton#worksheetDebugButton:enabled:hover { background: %3; }\n"
            "QToolBar#worksheetToolbar QToolButton#worksheetDebugButton:enabled:focus { border: 1px solid %5; }\n"
            // the toolbar overflow, drawn in the text color: the style's own is faint on dark
            "QToolButton#qt_toolbar_ext_button { qproperty-icon: url(%9); }\n"
            "QToolBar#worksheetToolbar QToolButton#worksheetRun:enabled { background: %4; color: %6; border-color: %4; font-weight: 600; }\n"
            "QToolBar#worksheetToolbar QToolButton#worksheetRun:enabled:hover { background: %7; border-color: %7; }\n"
            "QToolBar#worksheetToolbar QToolButton#worksheetRun:enabled:pressed { background: %3; color: %5; }\n"
            "QToolBar#worksheetToolbar QToolButton:enabled:focus { border: 1px solid %5; }\n"
            // the line under a result: one quiet bar, its buttons outlined
            "QWidget#resultFetchLine { background: %1; border-top: 1px solid %2; }\n"
            "QWidget#resultFetchLine QLabel { background: transparent; color: %5; }\n"
            "QWidget#resultFetchLine QPushButton { background: transparent; color: %5; border: 1px solid %2;"
            " border-radius: 4px; padding: 2px 10px; }\n"
            "QWidget#resultFetchLine QPushButton:hover, QWidget#resultFetchLine QPushButton:focus { background: %3; border-color: %4; }\n"
            "QWidget#worksheetFlow, QWidget#worksheetFlow QLabel { background: %1; color: %5; }\n"
            "QWidget#worksheetFlow QComboBox, QWidget#worksheetFlow QToolButton {"
            " background: %1; border: 1px solid %2; border-radius: 4px; padding: 3px 6px; }\n"
            "QWidget#worksheetFlow QComboBox:focus, QWidget#worksheetFlow QToolButton:focus,"
            "QWidget#worksheetFlow QComboBox:hover, QWidget#worksheetFlow QToolButton:enabled:hover {"
            " background: %3; border-color: %4; }\n")
            .arg(surface, divider, hover, teal, text, dark ? QStringLiteral("#04242b") : QStringLiteral("#ffffff"),
                 dark ? QStringLiteral("#82f2da") : QStringLiteral("#005d55"),
                 dark ? QStringLiteral("#ffbd59") : QStringLiteral("#945000"),
                 dark ? QStringLiteral(":/icons-flow/overflow-dark.svg") : QStringLiteral(":/icons-flow/overflow-light.svg"))
               // headings in the text's own size wherever they stand: the platform's smaller heading font
               // came and went with the moment a list was made
               + QStringLiteral("QHeaderView { font-size: %1pt; font-weight: normal; }\n").arg(QApplication::font().pointSizeF())
               // a row of a list is as high as a row of a grid (toFlowGrids gives a cell's text the same room)
               + QStringLiteral("QTreeView::item { height: %1px; padding-right: 12px; }\n").arg(QFontMetrics(QApplication::font()).height() + 14)
               + flowControls(dark);
    }
    // TOra's own Light or Dark: the grid's lines from that palette (macOS drew them white on dark)
    const QString lines = appearance() != Appearance::System ? QStringLiteral("QTableView { gridline-color: palette(mid); }\n")
                                                             : QString();
    if (choice == Theme::System || !modernStyle().isEmpty())
        return lines;
    return modernStyleSheet() + lines;
}

void toLook::apply()
{
    if (!qApp)
        return;
    // TOra's own Light or Dark; the system's choice gives back the palette
    // that was there, taken before the platform is told of a scheme.
    static bool ours = false;
    static QPalette before;
    if (appearance() != Appearance::System && !ours)
        before = QApplication::palette();
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    // first: the platform draws its own controls (macOS above all) in its own scheme:
    // TOra's palette alone left them light with light text
    const Qt::ColorScheme scheme = appearance() == Appearance::Dark ? Qt::ColorScheme::Dark
                                   : appearance() == Appearance::Light ? Qt::ColorScheme::Light
                                   : Qt::ColorScheme::Unknown;
    QGuiApplication::styleHints()->setColorScheme(scheme);
#endif
#if defined(Q_OS_UNIX) && !defined(Q_OS_MACOS)
    // KDE's Breeze paints the menu bar and the toolbars at the top of a
    // window in the header colors of the desktop's scheme, whatever the
    // palette. An application may name a scheme of its own: under TOra's
    // light or dark, one without header colors, so they take the palette.
    if (appearance() != Appearance::System)
    {
        const QPalette colors = ownPalette(appearance() == Appearance::Dark);
        const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        const QString path = folder + (appearance() == Appearance::Dark ? "/tora-dark.colors" : "/tora-light.colors");
        QDir().mkpath(folder);
        QFile file(path);
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        {
            const auto rgb = [](const QColor &c) { return QStringLiteral("%1,%2,%3").arg(c.red()).arg(c.green()).arg(c.blue()); };
            QTextStream out(&file);
            out << "[General]\nName=TOra\n\n[Colors:Window]\n"
                << "BackgroundNormal=" << rgb(colors.color(QPalette::Window)) << "\n"
                << "ForegroundNormal=" << rgb(colors.color(QPalette::WindowText)) << "\n";
        }
        qApp->setProperty("KDE_COLOR_SCHEME_PATH", path);
    }
    else
        qApp->setProperty("KDE_COLOR_SCHEME_PATH", QVariant());
#endif
    // the palette first, so that the sheet is made from the right colors
    bool repainted = false;
    if (appearance() != Appearance::System)
    {
        ours = true;
        const QPalette wanted = ownPalette(appearance() == Appearance::Dark);
        if (QApplication::palette() != wanted)
        {
            QApplication::setPalette(wanted);
            repainted = true;
        }
    }
    else if (ours)
    {
        ours = false;
        QApplication::setPalette(before);
        repainted = true;
    }
    // Under a style sheet Qt passes a new palette on to windows only, not to
    // the widgets in them: setting the sheet again, if only the same text,
    // gives every widget its colors anew
    const QString sheet = styleSheet();
    if (qApp->styleSheet() != sheet || (repainted && !sheet.isEmpty()))
        qApp->setStyleSheet(sheet);
    // a label takes the link color when its text is read: read again
    static bool linksOurs = false;
    if (ours || linksOurs)
        for (QWidget *widget : QApplication::allWidgets())
            if (QLabel *label = qobject_cast<QLabel*>(widget); label && label->text().contains(QLatin1String("<a ")))
            {
                const QString text = label->text();
                label->clear();
                label->setText(text);
            }
    linksOurs = ours;
}
