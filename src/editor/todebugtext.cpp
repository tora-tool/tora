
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
 * as published by the Free Software Foundation;  only version 3 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * https://www.gnu.org/licenses/.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#include "editor/todebugtext.h"
#include "core/tolook.h"

#include <QContextMenuEvent>
#include <QMenu>
#include "core/tologger.h"

toDebugText::toDebugText(QWidget *parent, const char *name)
    : toSqlText(parent)
    , m_debugHandle(QsciScintilla::markerDefine(QsciScintilla::Background))
    , m_debugMarginHandle(QsciScintilla::markerDefine(QsciScintilla::Rectangle))
    , m_errorHandle(QsciScintilla::markerDefine(QsciScintilla::Background))
    , m_errorMarginHandle(QsciScintilla::markerDefine(QsciScintilla::Circle))
    , m_staticHandle(QsciScintilla::markerDefine(QsciScintilla::Background))
    , m_staticMarginHandle(QsciScintilla::markerDefine(QsciScintilla::Circle))
    , m_breakpointHandle(QsciScintilla::markerDefine(QsciScintilla::Circle))
    , m_breakpointOffHandle(QsciScintilla::markerDefine(QsciScintilla::Circle))
    , m_currentArrowHandle(QsciScintilla::markerDefine(QsciScintilla::RightArrow))
{
    connect(this, &QsciScintilla::cursorPositionChanged, this, &toDebugText::setStatusMessage);
    setMarkerBackgroundColor(QColor(0xd0, 0x20, 0x20), m_breakpointHandle);
    setMarkerForegroundColor(QColor(0x80, 0x10, 0x10), m_breakpointHandle);
    setMarkerBackgroundColor(QColor(0xd8, 0xd8, 0xd8), m_breakpointOffHandle);
    setMarkerForegroundColor(QColor(0x80, 0x80, 0x80), m_breakpointOffHandle);
    applyMarkerLook();
    // Any margin: the line numbers are where a click is expected (Toad)
    connect(this, &QsciScintilla::marginClicked, this, [this](int, int line, Qt::KeyboardModifiers) {
        if (m_breakpoints)
            emit breakpointClicked(line + 1);
    });
}

void toDebugText::contextMenuEvent(QContextMenuEvent *event)
{
    // The line under the mouse, the margins' too
    const long position = SendScintilla(SCI_POSITIONFROMPOINT, event->pos().x(), event->pos().y());
    m_menuLine = position >= 0 ? int(SendScintilla(SCI_LINEFROMPOSITION, position)) : -1;
    if (m_menuLine < 0)
    {
        int column = 0;
        getCursorPosition(&m_menuLine, &column);
    }
    super::contextMenuEvent(event);
}

void toDebugText::populateContextMenu(QMenu *popup)
{
    if (m_breakpoints && m_menuLine >= 0)
    {
        const int line = m_menuLine + 1;
        QAction *toggle = popup->addAction(tr("Toggle &Breakpoint"), this, [this, line] { emit breakpointClicked(line); });
        toggle->setObjectName(QStringLiteral("debuggerMenuBreakpoint"));
        popup->addSeparator();
    }
    super::populateContextMenu(popup);
}

void toDebugText::setBreakpointLines(const QList<int> &enabled, const QList<int> &disabled)
{
    m_breakpoints = true;
    for (int margin = 0; margin < 3; ++margin)
        setMarginSensitivity(margin, true);
    markerDeleteAll(m_breakpointHandle);
    markerDeleteAll(m_breakpointOffHandle);
    for (int line : enabled)
        if (line > 0)
            markerAdd(line - 1, m_breakpointHandle);
    for (int line : disabled)
        if (line > 0)
            markerAdd(line - 1, m_breakpointOffHandle);
}

toDebugText::~toDebugText()
{
}

bool toDebugText::hasErrors()
{
    if ( Errors.empty() )
        return (false);
    else
        return (true);
}

// The errors are kept by Oracle's line, counted from 1 (the marker goes on
// line - 1); the cursor counts from 0. A line 0 error belongs to no line.
void toDebugText::nextError(void)
{
    int curline, curcol;
    getCursorPosition(&curline, &curcol);
    for (QMultiMap<int, QString>::const_iterator i = Errors.cbegin(); i != Errors.cend(); i++)
        if (i.key() > 0 && i.key() - 1 > curline)
        {
            setCursorPosition(i.key() - 1, 0);
            ensureLineVisible(i.key() - 1);
            return;
        }
}

void toDebugText::previousError(void)
{
    int curline, curcol;
    getCursorPosition(&curline, &curcol);
    int found = -1;
    for (QMultiMap<int, QString>::const_iterator i = Errors.cbegin(); i != Errors.cend(); i++)
        if (i.key() > 0 && i.key() - 1 < curline)
            found = i.key() - 1;
    if (found >= 0)
    {
        setCursorPosition(found, 0);
        ensureLineVisible(found);
    }
}

/* Sets errors/static observations markers in margins and on text
*/
void toDebugText::setErrors(const QMultiMap<int, QString> &errors, bool errorsGiven)
{
    int handle, marginHandle;

    if (errorsGiven)
    {
        handle = m_errorHandle;
        marginHandle = m_errorMarginHandle;
    }
    else
    {
        handle = m_staticHandle;
        marginHandle = m_staticMarginHandle;
    }

    if (m_flowMarkers)
        colorMarkers();
    Errors = errors;
    setStatusMessage();
    markerDeleteAll(handle);
    markerDeleteAll(marginHandle);
    for (QMultiMap<int, QString>::const_iterator i = Errors.begin(); i != Errors.end(); i++)
    {
        if (i.key() < 0)
        {
            TLOG(2, toDecorator, __HERE__)
                    << "toHighlightedTextEditor::setErrors errLine:" << i.key() << " value:" << i.value() << std::endl;
            continue;
        }

        // Some general errors are not attached to any line. Oracle returns lineno 0 for those.
        // TOra will be showing such errors in error list but no line will be highlighted.
        if (i.key() > 0)
        {
            markerAdd(i.key() - 1, handle);
            markerAdd(i.key() - 1, marginHandle);
        }
    }
} // setErrors

void toDebugText::setStatusMessage(void)
{
    int curline, curcol;
    getCursorPosition (&curline, &curcol);
    QMultiMap<int, QString>::iterator err = Errors.find(curline);
    if (err == Errors.end())
        m_message.text = QString();
    else
        m_message.text = err.value();

    // Call Utils::statusMessage asynchronously (see QSciMessage)
    QTimer::singleShot(0, &m_message, &QSciMessage::notify);
}

void toDebugText::changeEvent(QEvent *event)
{
    super::changeEvent(event);
    if (event->type() == QEvent::StyleChange || event->type() == QEvent::PaletteChange)
        QMetaObject::invokeMethod(this, &toDebugText::applyMarkerLook, Qt::QueuedConnection);
}

void toDebugText::applyMarkerLook()
{
    const bool flow = toLook::theme() == toLook::Theme::Flow;
    if (flow || m_flowMarkers)
    {
        m_flowMarkers = flow;
        colorMarkers(!flow);
    }
}

void toDebugText::colorMarkers(bool resetDiagnostics)
{
    // The source can have a different color scheme from the desktop.
    // Tint its paper, leaving all the lexer colors and glyphs untouched.
    const QColor sheet = paper();
    const bool dark = sheet.lightness() < 128;
    const auto tint = [sheet](const QColor &accent)
    {
        return QColor((9 * sheet.red() + accent.red()) / 10,
                      (9 * sheet.green() + accent.green()) / 10,
                      (9 * sheet.blue() + accent.blue()) / 10);
    };
    const QColor amber(dark ? 0xffbd59 : 0xcc7b00);
    const QColor error(dark ? 0xff8068 : 0xbc351c);
    // QScintilla's defaults for the PL/SQL error and static check
    // markers are black on white, even in a dark editor.
    const auto diagnostic = [&](int line, int margin, const QColor &accent)
    {
        setMarkerBackgroundColor(m_flowMarkers ? tint(accent) : QColor(Qt::white), line);
        setMarkerBackgroundColor(m_flowMarkers ? accent : QColor(Qt::white), margin);
        setMarkerForegroundColor(m_flowMarkers ? accent : QColor(Qt::black), margin);
    };
    if (m_flowMarkers || resetDiagnostics)
    {
        diagnostic(m_errorHandle, m_errorMarginHandle, error);
        diagnostic(m_staticHandle, m_staticMarginHandle, amber);
    }
    setMarkerBackgroundColor(m_flowMarkers ? tint(amber) :
                             dark ? QColor(0x6a, 0x5a, 0x10) : QColor(0xff, 0xe8, 0x80), m_debugHandle);
    setMarkerBackgroundColor(QColor(0xf0, 0xb0, 0x00), m_currentArrowHandle);
    setMarkerForegroundColor(QColor(0x80, 0x50, 0x00), m_currentArrowHandle);
}

void toDebugText::setCurrentDebugLine(int current)
{
    setCursorPosition (current, 0);
    // The scheme may have changed since the editor was made.
    colorMarkers();
    markerDeleteAll(m_debugHandle);
    markerDeleteAll(m_debugMarginHandle);
    markerDeleteAll(m_currentArrowHandle);
    if (current >= 0)
    {
        markerAdd(current, m_debugHandle);
        markerAdd(current, m_currentArrowHandle);
    }
}
