// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "widgets/toterminalview.h"

#include "widgets/toterminalkeys.h"

#include <QtGui/QClipboard>
#include <QtGui/QFontDatabase>
#include <QtGui/QFontMetricsF>
#include <QtGui/QGuiApplication>
#include <QtGui/QKeyEvent>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtWidgets/QApplication>
#include <QtWidgets/QScrollBar>

#include <climits>
#include <cmath>

namespace
{
    // The sixteen colors a program names by number, for a dark and for a
    // light ground: the values the terminal on Linux shows.
    const QRgb DarkColors[16] =
    {
        0x232627, 0xed1515, 0x11d116, 0xf67400, 0x1d99f3, 0x9b59b6, 0x1abc9c, 0xfcfcfc,
        0x7f8c8d, 0xc0392b, 0x1cdc9a, 0xfdbc4b, 0x3daee9, 0x8e44ad, 0x16a085, 0xffffff
    };
    const QRgb LightColors[16] =
    {
        0x000000, 0xb21818, 0x18b218, 0xb26818, 0x1818b2, 0xb218b2, 0x18b2b2, 0xb2b2b2,
        0x686868, 0xff5454, 0x54ff54, 0xffff54, 0x5454ff, 0xff54ff, 0x54ffff, 0xffffff
    };

    const int Margin = toTerminalView::margin();

    // Lines of U+2500 to U+254B and U+2574 to U+257F: for up, down, left,
    // right a 0 (none), 1 (light) or 2 (heavy). "0000": left to the font.
    const char *const Arms1[] =
    {
        "0011", "0022", "1100", "2200", "0000", "0000", "0000", "0000", "0000", "0000", "0000", "0000", "0101", "0102", "0201", "0202",
        "0110", "0120", "0210", "0220", "1001", "1002", "2001", "2002", "1010", "1020", "2010", "2020", "1101", "1102", "2101", "1201",
        "2201", "2102", "1202", "2202", "1110", "1120", "2110", "1210", "2210", "2120", "1220", "2220", "0111", "0121", "0112", "0122",
        "0211", "0221", "0212", "0222", "1011", "1021", "1012", "1022", "2011", "2021", "2012", "2022", "1111", "1121", "1112", "1122",
        "2111", "1211", "2211", "2121", "2112", "1221", "1212", "2122", "1222", "2221", "2212", "2222"
    };
    const char *const Arms2[] =
    {
        "0010", "1000", "0001", "0100", "0020", "2000", "0002", "0200", "0012", "1200", "0021", "2100"
    };
}

toTerminalView::toTerminalView(QWidget *parent)
    : QAbstractScrollArea(parent)
{
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_InputMethodEnabled);
    viewport()->setCursor(Qt::IBeamCursor);
    viewport()->setAttribute(Qt::WA_OpaquePaintEvent);
    viewport()->setMouseTracking(true);
    connect(verticalScrollBar(), &QScrollBar::valueChanged, viewport(), qOverload<>(&QWidget::update));
    setUpFonts();
    setDark(true);
}

void toTerminalView::setUpFonts()
{
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
#ifdef Q_OS_WIN
    // the fonts Windows' own terminals use, where they are installed
    font.setFamilies({ "Cascadia Mono", "Consolas", font.family() });
#endif
    if (font.pointSizeF() < 10)
        font.setPointSizeF(10);
    font.setStyleHint(QFont::Monospace);
    font.setKerning(false);
    font.setHintingPreference(QFont::PreferFullHinting);

    const QFontMetricsF metrics(font);
    const qreal advance = metrics.horizontalAdvance(QChar('M'));
    CellWidth = qMax(int(std::ceil(advance - 0.05)), 2);
    CellHeight = qMax(int(std::ceil(metrics.lineSpacing() - 0.05)), 2);
    Ascent = int(std::ceil(metrics.ascent() + metrics.leading() / 2));
    for (int kind = 0; kind < 4; kind++)
    {
        QFont one = font;
        one.setBold(kind & 1);
        one.setItalic(kind & 2);
        // every letter exactly one cell wide, so that a run of them can be
        // drawn at once and stays on the grid
        one.setLetterSpacing(QFont::AbsoluteSpacing, CellWidth - QFontMetricsF(one).horizontalAdvance(QChar('M')));
        Fonts[kind] = one;
    }
}

void toTerminalView::setDark(bool dark)
{
    Dark = dark;
    Palette = dark ? DarkColors : LightColors;
    Foreground = dark ? 0xfcfcfc : 0x000000;
    Background = dark ? 0x232627 : 0xffffff;
    Screen.setDefaultColors(Foreground, Background);
    viewport()->update();
}

QRgb toTerminalView::color(quint32 color, bool foreground) const
{
    const quint32 value = color & ~toTerminalScreen::KindMask;
    switch (color & toTerminalScreen::KindMask)
    {
        case toTerminalScreen::Direct:
            return value;
        case toTerminalScreen::Indexed:
            if (value < 16)
                return Palette[value];
            if (value < 232)
            {
                // six steps of red, green and blue each
                static const int Steps[6] = { 0, 95, 135, 175, 215, 255 };
                const quint32 cube = value - 16;
                return qRgb(Steps[cube / 36], Steps[cube / 6 % 6], Steps[cube % 6]) & 0xffffff;
            }
            return qRgb(8 + 10 * int(value - 232), 8 + 10 * int(value - 232), 8 + 10 * int(value - 232)) & 0xffffff;
        default:
            return foreground ? Foreground : Background;
    }
}

// The first line shown, among the lines of the screen and its history
int toTerminalView::top() const
{
    if (Screen.alternate())
        return Screen.history();
    return qMin(verticalScrollBar()->value(), Screen.history());
}

void toTerminalView::fit()
{
    const int columns = qMax((viewport()->width() - 2 * Margin) / CellWidth, 2);
    const int rows = qMax((viewport()->height() - 2 * Margin) / CellHeight, 1);
    if (columns == Screen.columns() && rows == Screen.rows())
        return;
    const bool atBottom = verticalScrollBar()->value() == verticalScrollBar()->maximum();
    Screen.resize(columns, rows);
    Selecting = None;
    followBottom(atBottom);
    emit sized(columns, rows);
}

void toTerminalView::followBottom(bool wasAtBottom)
{
    QScrollBar *bar = verticalScrollBar();
    const int most = Screen.alternate() ? 0 : Screen.history();
    if (bar->maximum() != most || bar->pageStep() != Screen.rows())
    {
        bar->setRange(0, most);
        bar->setPageStep(Screen.rows());
    }
    if (wasAtBottom)
        bar->setValue(most);
}

void toTerminalView::feed(const QByteArray &bytes)
{
    const bool atBottom = verticalScrollBar()->value() == verticalScrollBar()->maximum();
    Screen.feed(bytes);
    const QByteArray answers = Screen.takeAnswers();
    if (!answers.isEmpty())
        emit typed(answers);
    if (Screen.takeBell())
        QApplication::alert(window());
    followBottom(atBottom);
    changed();
}

void toTerminalView::changed()
{
    // a program that draws in several steps says when the picture is whole;
    // one that never says so is drawn after a moment all the same
    if (Screen.synchronized())
    {
        if (!Held.isActive())
            Held.start(300, this);
        return;
    }
    Held.stop();
    viewport()->update();
}

void toTerminalView::send(const QByteArray &bytes)
{
    if (bytes.isEmpty())
        return;
    emit typed(bytes);
    verticalScrollBar()->setValue(verticalScrollBar()->maximum());
    BlinkOn = true;
    viewport()->update();
}

void toTerminalView::timerEvent(QTimerEvent *event)
{
    if (event->timerId() == Blink.timerId())
    {
        BlinkOn = !BlinkOn;
        viewport()->update();
    }
    else if (event->timerId() == Held.timerId())
    {
        Held.stop();
        viewport()->update();
    }
    else
        QAbstractScrollArea::timerEvent(event);
}

void toTerminalView::resizeEvent(QResizeEvent *event)
{
    QAbstractScrollArea::resizeEvent(event);
    fit();
}

void toTerminalView::selectionEnds(Place &first, Place &last) const
{
    // the selection runs from where it began to where the mouse is; with
    // words and lines the piece it began with stays in
    first = qMin(Anchor, Head);
    last = qMax(AnchorEnd, Head);
    if (Selecting == Lines)
    {
        first.column = 0;
        last.column = INT_MAX;
    }
}

QString toTerminalView::selectedText() const
{
    if (Selecting == None)
        return QString();
    Place first, last;
    selectionEnds(first, last);
    const qint64 dropped = Screen.dropped();
    if (last.line < dropped)
        return QString();
    if (first.line < dropped)
        first = Place { dropped, 0 };
    return Screen.text(int(first.line - dropped), first.column, int(last.line - dropped), last.column);
}

void toTerminalView::copy()
{
    const QString text = selectedText();
    if (!text.isEmpty())
        QGuiApplication::clipboard()->setText(text);
}

void toTerminalView::copyAll()
{
    QString text = Screen.text(0, 0, Screen.lines() - 1, INT_MAX);
    // without the empty lines under what was written
    while (text.endsWith(QChar('\n')))
        text.chop(1);
    QGuiApplication::clipboard()->setText(text);
}

void toTerminalView::paste()
{
    const QString text = QGuiApplication::clipboard()->text();
    if (!text.isEmpty())
        send(toTerminalKeys::pasted(text, Screen.bracketedPaste()));
}

bool toTerminalView::event(QEvent *event)
{
    // every key is the program's: no shortcut of the window takes one away
    if (event->type() == QEvent::ShortcutOverride)
    {
        event->accept();
        return true;
    }
    return QAbstractScrollArea::event(event);
}

void toTerminalView::keyPressEvent(QKeyEvent *event)
{
    const Qt::KeyboardModifiers modifiers = event->modifiers() & ~(Qt::KeypadModifier | Qt::GroupSwitchModifier);
    const int key = event->key();
    if (modifiers == (Qt::ControlModifier | Qt::ShiftModifier) && key == Qt::Key_C)
        copy();
    else if ((modifiers == (Qt::ControlModifier | Qt::ShiftModifier) && key == Qt::Key_V) || (modifiers == Qt::ShiftModifier && key == Qt::Key_Insert))
        paste();
    else if (modifiers == Qt::ShiftModifier && (key == Qt::Key_PageUp || key == Qt::Key_PageDown) && !Screen.alternate())
        verticalScrollBar()->triggerAction(key == Qt::Key_PageUp ? QAbstractSlider::SliderPageStepSub : QAbstractSlider::SliderPageStepAdd);
    else
        send(toTerminalKeys::key(key, modifiers, event->text(), Screen.applicationCursor()));
    event->accept();
}

void toTerminalView::inputMethodEvent(QInputMethodEvent *event)
{
    if (!event->commitString().isEmpty())
        send(event->commitString().toUtf8());
    event->accept();
}

QVariant toTerminalView::inputMethodQuery(Qt::InputMethodQuery query) const
{
    if (query == Qt::ImEnabled)
        return true;
    if (query == Qt::ImCursorRectangle)
        return QRect(Margin + Screen.cursorColumn() * CellWidth, Margin + (Screen.history() - top() + Screen.cursorRow()) * CellHeight, CellWidth, CellHeight);
    return QAbstractScrollArea::inputMethodQuery(query);
}

void toTerminalView::focusInEvent(QFocusEvent *event)
{
    QAbstractScrollArea::focusInEvent(event);
    if (Screen.focusReports())
        emit typed("\x1b[I");
    BlinkOn = true;
    Blink.start(600, this);
    viewport()->update();
}

void toTerminalView::focusOutEvent(QFocusEvent *event)
{
    QAbstractScrollArea::focusOutEvent(event);
    if (Screen.focusReports())
        emit typed("\x1b[O");
    Blink.stop();
    viewport()->update();
}

toTerminalView::Place toTerminalView::placeAt(const QPoint &position) const
{
    Place result;
    const int row = qBound(0, (position.y() - Margin) / CellHeight, Screen.rows() - 1);
    result.line = Screen.dropped() + top() + row;
    result.column = qBound(0, (position.x() - Margin) / CellWidth, Screen.columns() - 1);
    return result;
}

// The program gets the mouse where it asked for it, unless Shift is held:
// then, and otherwise, the mouse selects text.
bool toTerminalView::reportsMouse(Qt::KeyboardModifiers modifiers) const
{
    return Screen.mouseMode() != toTerminalScreen::NoMouse && !(modifiers & Qt::ShiftModifier) && top() == Screen.history();
}

void toTerminalView::extendSelection(const Place &to)
{
    Head = to;
    if (Selecting == Words)
    {
        // to the ends of the word the mouse is in
        const toTerminalScreen::Line &line = Screen.line(int(to.line - Screen.dropped()));
        const auto inWord = [&](int column)
        {
            return column >= 0 && column < line.cells.size() && line.cells.at(column).code > 0x20;
        };
        if (inWord(Head.column))
        {
            if (Head < Anchor)
                while (inWord(Head.column - 1))
                    Head.column--;
            else
                while (inWord(Head.column + 1))
                    Head.column++;
        }
    }
    viewport()->update();
}

void toTerminalView::mousePressEvent(QMouseEvent *event)
{
    const Place place = placeAt(event->position().toPoint());
    if (event->button() == Qt::RightButton)
        return; // the menu
    if (reportsMouse(event->modifiers()))
    {
        Pressed = event->button() == Qt::MiddleButton ? 1 : 0;
        LastCell = QPoint(place.column, int(place.line - Screen.dropped()) - Screen.history());
        emit typed(toTerminalKeys::mouse(Pressed, true, false, event->modifiers() & ~Qt::ShiftModifier, LastCell.x(), LastCell.y(), Screen.mouseSgr()));
        return;
    }
    if (event->button() == Qt::MiddleButton)
    {
        paste();
        return;
    }
    if (event->button() != Qt::LeftButton)
        return;
    Dragging = true;
    // Shift+click extends what is selected; where the program takes the
    // mouse, Shift is what gives it to the selection in the first place
    if ((event->modifiers() & Qt::ShiftModifier) && Selecting != None && Screen.mouseMode() == toTerminalScreen::NoMouse)
        extendSelection(place);
    else
    {
        // nothing is selected until the mouse moves
        Selecting = None;
        Anchor = AnchorEnd = Head = place;
        viewport()->update();
    }
}

void toTerminalView::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton || reportsMouse(event->modifiers()))
    {
        mousePressEvent(event);
        return;
    }
    // a word; a third click takes the line
    const Place place = placeAt(event->position().toPoint());
    if (Selecting == Words && place.line == Anchor.line)
    {
        Selecting = Lines;
        Anchor = AnchorEnd = Head = place;
    }
    else
    {
        Selecting = Words;
        Anchor = AnchorEnd = place;
        const toTerminalScreen::Line &line = Screen.line(int(place.line - Screen.dropped()));
        const auto inWord = [&](int column)
        {
            return column >= 0 && column < line.cells.size() && line.cells.at(column).code > 0x20;
        };
        if (inWord(place.column))
        {
            while (inWord(Anchor.column - 1))
                Anchor.column--;
            while (inWord(AnchorEnd.column + 1))
                AnchorEnd.column++;
        }
        Head = Anchor;
    }
    Dragging = true;
    viewport()->update();
}

void toTerminalView::mouseMoveEvent(QMouseEvent *event)
{
    const Place place = placeAt(event->position().toPoint());
    if (Pressed >= 0 || (!Dragging && reportsMouse(event->modifiers())))
    {
        const toTerminalScreen::MouseMode mode = Screen.mouseMode();
        const QPoint cell(place.column, int(place.line - Screen.dropped()) - Screen.history());
        if (cell != LastCell && (mode == toTerminalScreen::MouseAny || (mode == toTerminalScreen::MouseDrag && Pressed >= 0)))
        {
            LastCell = cell;
            emit typed(toTerminalKeys::mouse(Pressed >= 0 ? Pressed : 3, true, true, event->modifiers() & ~Qt::ShiftModifier, cell.x(), cell.y(), Screen.mouseSgr()));
        }
        return;
    }
    if (!Dragging)
        return;
    if (Selecting == None)
    {
        if (place.line == Anchor.line && place.column == Anchor.column)
            return;
        Selecting = Characters;
    }
    // past the edge: the text moves under the mouse
    if (event->position().y() < 0)
        verticalScrollBar()->triggerAction(QAbstractSlider::SliderSingleStepSub);
    else if (event->position().y() > viewport()->height())
        verticalScrollBar()->triggerAction(QAbstractSlider::SliderSingleStepAdd);
    extendSelection(placeAt(event->position().toPoint()));
}

void toTerminalView::mouseReleaseEvent(QMouseEvent *event)
{
    if (Pressed >= 0 && event->button() != Qt::RightButton)
    {
        const Place place = placeAt(event->position().toPoint());
        if (Screen.mouseMode() != toTerminalScreen::NoMouse)
            emit typed(toTerminalKeys::mouse(Pressed, false, false, event->modifiers() & ~Qt::ShiftModifier, place.column,
                                             int(place.line - Screen.dropped()) - Screen.history(), Screen.mouseSgr()));
        Pressed = -1;
        return;
    }
    if (event->button() == Qt::LeftButton)
        Dragging = false;
}

void toTerminalView::wheelEvent(QWheelEvent *event)
{
    WheelRest += event->angleDelta().y();
    const int notches = WheelRest / 120;
    WheelRest -= notches * 120;
    if (reportsMouse(event->modifiers()))
    {
        const Place place = placeAt(event->position().toPoint());
        for (int done = 0; done < qAbs(notches); done++)
            emit typed(toTerminalKeys::mouse(notches > 0 ? 64 : 65, true, false, event->modifiers(), place.column,
                                             int(place.line - Screen.dropped()) - Screen.history(), Screen.mouseSgr()));
    }
    else if (Screen.alternate())
    {
        // a full-screen program has no history to scroll: it gets arrow keys
        for (int done = 0; done < qAbs(notches) * 3; done++)
            emit typed(toTerminalKeys::key(notches > 0 ? Qt::Key_Up : Qt::Key_Down, {}, QString(), Screen.applicationCursor()));
    }
    else
        verticalScrollBar()->setValue(verticalScrollBar()->value() - notches * 3);
    event->accept();
}

// Lines and blocks are drawn, not taken from the font: they have to meet
// those of the next cell exactly, whatever the font's own are like.
bool toTerminalView::drawSpecial(QPainter &painter, const QRect &cell, char32_t code, const QColor &ink) const
{
    const int width = cell.width(), height = cell.height();
    const int light = qMax(1, qRound(CellWidth / 8.0)), heavy = light * 2;
    if ((code >= 0x2500 && code <= 0x254b) || (code >= 0x2574 && code <= 0x257f))
    {
        const char *arms = code <= 0x254b ? Arms1[code - 0x2500] : Arms2[code - 0x2574];
        int thick[4];
        for (int arm = 0; arm < 4; arm++)
            thick[arm] = arms[arm] == '2' ? heavy : arms[arm] == '1' ? light : 0;
        if (!thick[0] && !thick[1] && !thick[2] && !thick[3])
            return false;
        // the arms meet in a block as thick as the thickest that cross there
        const int across = qMax(qMax(thick[2], thick[3]), (thick[0] && thick[1]) ? 0 : light);
        const int along = qMax(qMax(thick[0], thick[1]), (thick[2] && thick[3]) ? 0 : light);
        const int middleY = cell.top() + (height - across) / 2;
        const int middleX = cell.left() + (width - along) / 2;
        if (thick[0])
            painter.fillRect(cell.left() + (width - thick[0]) / 2, cell.top(), thick[0], middleY - cell.top() + across, ink);
        if (thick[1])
            painter.fillRect(cell.left() + (width - thick[1]) / 2, middleY, thick[1], cell.bottom() + 1 - middleY, ink);
        if (thick[2])
            painter.fillRect(cell.left(), cell.top() + (height - thick[2]) / 2, middleX - cell.left() + along, thick[2], ink);
        if (thick[3])
            painter.fillRect(middleX, cell.top() + (height - thick[3]) / 2, cell.right() + 1 - middleX, thick[3], ink);
        return true;
    }
    if (code >= 0x256d && code <= 0x2570)
    {
        // a rounded corner: from one edge's middle round to the other's
        const qreal x = cell.left() + (width - light) / 2 + light / 2.0, y = cell.top() + (height - light) / 2 + light / 2.0;
        const qreal radius = qMin(width, height) / 2.0;
        const bool down = code == 0x256d || code == 0x256e, right = code == 0x256d || code == 0x2570;
        const qreal edgeY = down ? cell.bottom() + 1 : cell.top(), edgeX = right ? cell.right() + 1 : cell.left();
        QPainterPath path;
        path.moveTo(x, edgeY);
        path.lineTo(x, y + (down ? radius : -radius));
        path.quadTo(x, y, x + (right ? radius : -radius), y);
        path.lineTo(edgeX, y);
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(ink, light, Qt::SolidLine, Qt::FlatCap));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(path);
        painter.restore();
        return true;
    }
    if (code >= 0x2580 && code <= 0x259f)
    {
        const auto part = [&](qreal left, qreal top, qreal right, qreal bottom, const QColor &with)
        {
            const int x1 = cell.left() + qRound(width * left), x2 = cell.left() + qRound(width * right);
            const int y1 = cell.top() + qRound(height * top), y2 = cell.top() + qRound(height * bottom);
            painter.fillRect(x1, y1, x2 - x1, y2 - y1, with);
        };
        if (code == 0x2580)
            part(0, 0, 1, 0.5, ink);
        else if (code <= 0x2588)
            part(0, 1 - (code - 0x2580) / 8.0, 1, 1, ink);
        else if (code <= 0x258f)
            part(0, 0, (0x2590 - code) / 8.0, 1, ink);
        else if (code == 0x2590)
            part(0.5, 0, 1, 1, ink);
        else if (code <= 0x2593)
        {
            QColor shade = ink;
            shade.setAlphaF(0.25f * float(code - 0x2590));
            part(0, 0, 1, 1, shade);
        }
        else if (code == 0x2594)
            part(0, 0, 1, 0.125, ink);
        else if (code == 0x2595)
            part(0.875, 0, 1, 1, ink);
        else
        {
            // quarters: upper left 1, upper right 2, lower left 4, lower right 8
            static const int Quarters[] = { 4, 8, 1, 13, 9, 7, 11, 2, 6, 14 };
            const int which = Quarters[code - 0x2596];
            if (which & 1)
                part(0, 0, 0.5, 0.5, ink);
            if (which & 2)
                part(0.5, 0, 1, 0.5, ink);
            if (which & 4)
                part(0, 0.5, 0.5, 1, ink);
            if (which & 8)
                part(0.5, 0.5, 1, 1, ink);
        }
        return true;
    }
    return false;
}

void toTerminalView::paintEvent(QPaintEvent *event)
{
    QPainter painter(viewport());
    painter.fillRect(event->rect(), QColor::fromRgb(Background));

    const int first = top();
    const int columns = Screen.columns();
    const bool atBottom = first == Screen.history();
    Place selectedFrom, selectedTo;
    if (Selecting != None)
        selectionEnds(selectedFrom, selectedTo);

    struct Look
    {
        QRgb ink, ground;
        int font;
        bool operator==(const Look &) const = default;
    };
    const int firstRow = qMax((event->rect().top() - Margin) / CellHeight, 0);
    const int lastRow = qMin((event->rect().bottom() - Margin) / CellHeight, Screen.rows() - 1);
    for (int row = firstRow; row <= lastRow; row++)
    {
        const toTerminalScreen::Line &line = Screen.line(first + row);
        const qint64 number = Screen.dropped() + first + row;
        const int y = Margin + row * CellHeight;
        const int cells = qMin(int(line.cells.size()), columns);
        const bool cursorRow = atBottom && Screen.cursorVisible() && row == Screen.cursorRow();

        const auto lookOf = [&](int column, const toTerminalScreen::Cell &cell)
        {
            Look look;
            look.ink = color(cell.foreground, true);
            look.ground = color(cell.background, false);
            if (cell.attributes & toTerminalScreen::Inverse)
                std::swap(look.ink, look.ground);
            if (cell.attributes & toTerminalScreen::Faint)
                look.ink = qRgb((qRed(look.ink) + qRed(look.ground)) / 2, (qGreen(look.ink) + qGreen(look.ground)) / 2, (qBlue(look.ink) + qBlue(look.ground)) / 2);
            if (cell.attributes & toTerminalScreen::Hidden)
                look.ink = look.ground;
            if (Selecting != None && !(Place { number, column } < selectedFrom) && !(selectedTo < Place { number, column }))
            {
                look.ink = Background;
                look.ground = Foreground;
            }
            look.ink &= 0xffffff;
            look.ground &= 0xffffff;
            look.font = ((cell.attributes & toTerminalScreen::Bold) ? 1 : 0) | ((cell.attributes & toTerminalScreen::Italic) ? 2 : 0);
            return look;
        };
        static const toTerminalScreen::Cell NoCell;
        const auto cellOf = [&](int column) -> const toTerminalScreen::Cell &
        {
            return column < cells ? line.cells.at(column) : NoCell;
        };

        // the grounds, a stretch of one color at a time
        for (int column = 0; column < columns;)
        {
            const Look look = lookOf(column, cellOf(column));
            int end = column + 1;
            while (end < columns && lookOf(end, cellOf(end)).ground == look.ground)
                end++;
            if (look.ground != (Background & 0xffffff))
                painter.fillRect(Margin + column * CellWidth, y, (end - column) * CellWidth, CellHeight, QColor::fromRgb(look.ground));
            column = end;
        }

        // the text: plain letters a run at a time, everything else by the cell
        for (int column = 0; column < cells;)
        {
            const toTerminalScreen::Cell &cell = line.cells.at(column);
            if (cell.code == 0 || cell.code == 0x20 || (cell.attributes & toTerminalScreen::WideTail))
            {
                column++;
                continue;
            }
            const Look look = lookOf(column, cell);
            const QColor ink = QColor::fromRgb(look.ink);
            const int x = Margin + column * CellWidth;
            const bool plain = cell.code < 0x250 && !cell.more && !(cell.attributes & toTerminalScreen::Wide);
            if (!plain)
            {
                const int wide = (cell.attributes & toTerminalScreen::Wide) ? 2 : 1;
                const QRect area(x, y, wide * CellWidth, CellHeight);
                if (!drawSpecial(painter, area, cell.code, ink))
                {
                    painter.setFont(Fonts[look.font]);
                    painter.setPen(ink);
                    painter.drawText(x, y + Ascent, Screen.text(line, column));
                }
                column += wide;
                continue;
            }
            QString run;
            int end = column;
            while (end < cells)
            {
                const toTerminalScreen::Cell &next = line.cells.at(end);
                const bool blank = next.code == 0 || next.code == 0x20;
                if (!blank && (next.code >= 0x250 || next.more || (next.attributes & (toTerminalScreen::Wide | toTerminalScreen::WideTail)) || !(lookOf(end, next) == look)))
                    break;
                if (blank && end + 1 < cells && line.cells.at(end + 1).attributes & toTerminalScreen::WideTail)
                    break;
                run += blank ? QChar(' ') : QChar(char16_t(next.code));
                end++;
            }
            painter.setFont(Fonts[look.font]);
            painter.setPen(ink);
            painter.drawText(x, y + Ascent, run);
            column = end;
        }

        // lines under and through the text
        for (int column = 0; column < cells; column++)
        {
            const toTerminalScreen::Cell &cell = line.cells.at(column);
            if (!(cell.attributes & (toTerminalScreen::Underline | toTerminalScreen::Strike)))
                continue;
            const QColor ink = QColor::fromRgb(lookOf(column, cell).ink);
            const int thickness = qMax(1, CellHeight / 16);
            if (cell.attributes & toTerminalScreen::Underline)
                painter.fillRect(Margin + column * CellWidth, y + qMin(Ascent + 1, CellHeight - thickness), CellWidth, thickness, ink);
            if (cell.attributes & toTerminalScreen::Strike)
                painter.fillRect(Margin + column * CellWidth, y + CellHeight / 2, CellWidth, thickness, ink);
        }

        if (cursorRow)
        {
            const int column = Screen.cursorColumn();
            const toTerminalScreen::Cell &cell = cellOf(column);
            const int wide = (cell.attributes & toTerminalScreen::Wide) ? 2 : 1;
            const QRect area(Margin + column * CellWidth, y, wide * CellWidth, CellHeight);
            const QColor ink = QColor::fromRgb(Foreground);
            if (!hasFocus())
            {
                painter.setPen(ink);
                painter.setBrush(Qt::NoBrush);
                painter.drawRect(area.adjusted(0, 0, -1, -1));
            }
            else if (BlinkOn || !Screen.cursorBlinks())
            {
                if (Screen.cursorShape() == toTerminalScreen::Bar)
                    painter.fillRect(area.left(), area.top(), qMax(1, CellWidth / 6), CellHeight, ink);
                else if (Screen.cursorShape() == toTerminalScreen::UnderlineCursor)
                    painter.fillRect(area.left(), area.bottom() - qMax(1, CellHeight / 8) + 1, area.width(), qMax(1, CellHeight / 8), ink);
                else
                {
                    // the character under a block shows in the ground's color
                    painter.fillRect(area, ink);
                    if (cell.code > 0x20 && !drawSpecial(painter, area, cell.code, QColor::fromRgb(Background)))
                    {
                        painter.setFont(Fonts[((cell.attributes & toTerminalScreen::Bold) ? 1 : 0) | ((cell.attributes & toTerminalScreen::Italic) ? 2 : 0)]);
                        painter.setPen(QColor::fromRgb(Background));
                        painter.drawText(area.left(), y + Ascent, Screen.text(line, column));
                    }
                }
            }
        }
    }
}
