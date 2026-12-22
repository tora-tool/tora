// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "widgets/toterminalscreen.h"

#include <QtCore/QChar>
#include <QtCore/QLoggingCategory>

#include <algorithm>
#include <iterator>

Q_LOGGING_CATEGORY(toTerminalLog, "tora.terminal")

namespace
{
    // Characters two cells wide: East Asian Width W and F of Unicode 16,
    // which is what the console host of Windows counts by. Each pair is a
    // first and a last code.
    const char32_t WideRanges[][2] =
    {
        { 0x1100, 0x115f }, { 0x231a, 0x231b }, { 0x2329, 0x232a }, { 0x23e9, 0x23ec }, { 0x23f0, 0x23f0 }, { 0x23f3, 0x23f3 },
        { 0x25fd, 0x25fe }, { 0x2614, 0x2615 }, { 0x2648, 0x2653 }, { 0x267f, 0x267f }, { 0x2693, 0x2693 }, { 0x26a1, 0x26a1 },
        { 0x26aa, 0x26ab }, { 0x26bd, 0x26be }, { 0x26c4, 0x26c5 }, { 0x26ce, 0x26ce }, { 0x26d4, 0x26d4 }, { 0x26ea, 0x26ea },
        { 0x26f2, 0x26f3 }, { 0x26f5, 0x26f5 }, { 0x26fa, 0x26fa }, { 0x26fd, 0x26fd }, { 0x2705, 0x2705 }, { 0x270a, 0x270b },
        { 0x2728, 0x2728 }, { 0x274c, 0x274c }, { 0x274e, 0x274e }, { 0x2753, 0x2755 }, { 0x2757, 0x2757 }, { 0x2795, 0x2797 },
        { 0x27b0, 0x27b0 }, { 0x27bf, 0x27bf }, { 0x2b1b, 0x2b1c }, { 0x2b50, 0x2b50 }, { 0x2b55, 0x2b55 }, { 0x2e80, 0x303e },
        { 0x3041, 0x33ff }, { 0x3400, 0x4dbf }, { 0x4e00, 0x9fff }, { 0xa000, 0xa4cf }, { 0xa960, 0xa97f }, { 0xac00, 0xd7a3 },
        { 0xf900, 0xfaff }, { 0xfe10, 0xfe19 }, { 0xfe30, 0xfe6f }, { 0xff00, 0xff60 }, { 0xffe0, 0xffe6 }, { 0x16fe0, 0x16fe4 },
        { 0x17000, 0x18aff }, { 0x1b000, 0x1b2ff }, { 0x1f004, 0x1f004 }, { 0x1f0cf, 0x1f0cf }, { 0x1f18e, 0x1f18e },
        { 0x1f191, 0x1f19a }, { 0x1f200, 0x1f202 }, { 0x1f210, 0x1f23b }, { 0x1f240, 0x1f248 }, { 0x1f250, 0x1f251 },
        { 0x1f260, 0x1f265 }, { 0x1f300, 0x1f320 }, { 0x1f32d, 0x1f335 }, { 0x1f337, 0x1f37c }, { 0x1f37e, 0x1f393 },
        { 0x1f3a0, 0x1f3ca }, { 0x1f3cf, 0x1f3d3 }, { 0x1f3e0, 0x1f3f0 }, { 0x1f3f4, 0x1f3f4 }, { 0x1f3f8, 0x1f43e },
        { 0x1f440, 0x1f440 }, { 0x1f442, 0x1f4fc }, { 0x1f4ff, 0x1f53d }, { 0x1f54b, 0x1f54e }, { 0x1f550, 0x1f567 },
        { 0x1f57a, 0x1f57a }, { 0x1f595, 0x1f596 }, { 0x1f5a4, 0x1f5a4 }, { 0x1f5fb, 0x1f64f }, { 0x1f680, 0x1f6c5 },
        { 0x1f6cc, 0x1f6cc }, { 0x1f6d0, 0x1f6d2 }, { 0x1f6d5, 0x1f6d7 }, { 0x1f6dc, 0x1f6df }, { 0x1f6eb, 0x1f6ec },
        { 0x1f6f4, 0x1f6fc }, { 0x1f7e0, 0x1f7eb }, { 0x1f7f0, 0x1f7f0 }, { 0x1f90c, 0x1f93a }, { 0x1f93c, 0x1f945 },
        { 0x1f947, 0x1f9ff }, { 0x1fa70, 0x1fa7c }, { 0x1fa80, 0x1fa89 }, { 0x1fa8f, 0x1fac6 }, { 0x1face, 0x1fadc },
        { 0x1fadf, 0x1fae9 }, { 0x1faf0, 0x1faf8 }, { 0x20000, 0x2fffd }, { 0x30000, 0x3fffd }
    };

    // The line drawing set of the VT100, for the codes from 0x60
    const char16_t DrawingSet[] = u"\u25c6\u2592\u2409\u240c\u240d\u240a\u00b0\u00b1\u2424\u240b\u2518\u2510\u250c\u2514\u253c\u23ba\u23bb\u2500\u23bc\u23bd"
                                  u"\u251c\u2524\u2534\u252c\u2502\u2264\u2265\u03c0\u2260\u00a3\u00b7";

    const int MostParameters = 32;
    const int MostIntermediates = 4;
    const int MostText = 4096;
}

int toTerminalScreen::width(char32_t code)
{
    if (code < 0x300)
        return code == 0 ? 0 : 1;
    if ((code >= 0x1160 && code <= 0x11ff) || (code >= 0x200b && code <= 0x200f) || (code >= 0xfe00 && code <= 0xfe0f))
        return 0;
    switch (QChar::category(code))
    {
        case QChar::Mark_NonSpacing:
        case QChar::Mark_Enclosing:
        case QChar::Other_Format:
            return 0;
        default:
            break;
    }
    const auto range = std::upper_bound(std::begin(WideRanges), std::end(WideRanges), code, [](char32_t value, const char32_t (&entry)[2])
    {
        return value < entry[0];
    });
    if (range != std::begin(WideRanges) && code <= (*(range - 1))[1])
        return 2;
    return 1;
}

toTerminalScreen::toTerminalScreen(int columns, int rows)
    : Columns(qMax(columns, 2))
    , Rows(qMax(rows, 1))
    , Now(&Main)
{
    Main.lines.resize(Rows);
    Alternate.lines.resize(Rows);
    Main.bottom = Alternate.bottom = Rows - 1;
    resetTabs();
}

void toTerminalScreen::resetTabs()
{
    Tabs.fill(false, Columns);
    for (int column = 8; column < Columns; column += 8)
        Tabs[column] = true;
}

void toTerminalScreen::setHistoryLimit(int lines)
{
    HistoryLimit = qMax(lines, 0);
    while (int(History.size()) > HistoryLimit)
    {
        History.pop_front();
        Dropped++;
    }
}

void toTerminalScreen::setDefaultColors(quint32 foreground, quint32 background)
{
    DefaultForeground = foreground & 0xffffff;
    DefaultBackground = background & 0xffffff;
}

const toTerminalScreen::Line &toTerminalScreen::line(int index) const
{
    if (index < 0 || index >= lines())
        return Empty;
    if (index < history())
        return History[size_t(index)];
    return Now->lines.at(index - history());
}

QString toTerminalScreen::text(const Line &line, int column) const
{
    if (column < 0 || column >= line.cells.size())
        return QString();
    const Cell &here = line.cells.at(column);
    if (here.code == 0)
        return QString();
    QString result = QString::fromUcs4(&here.code, 1);
    if (here.more && here.more <= line.more.size())
        result += line.more.at(here.more - 1);
    return result;
}

QString toTerminalScreen::text(int fromLine, int fromColumn, int toLine, int toColumn) const
{
    QString result;
    for (int index = qMax(fromLine, 0); index <= toLine && index < lines(); index++)
    {
        const Line &here = line(index);
        const int first = index == fromLine ? qMax(fromColumn, 0) : 0;
        const int last = qMin(index == toLine ? toColumn : INT_MAX, int(here.cells.size()) - 1);
        QString part;
        for (int column = first; column <= last; column++)
        {
            const Cell &cell = here.cells.at(column);
            if (cell.attributes & WideTail)
                continue;
            part += cell.code ? text(here, column) : QString(QChar(' '));
        }
        // a wrapped line is cut where the selection ends, not where its blanks do
        const bool goesOn = here.wrapped && index < toLine;
        if (!goesOn)
            while (part.endsWith(QChar(' ')))
                part.chop(1);
        result += part;
        if (!goesOn && index < toLine)
            result += QChar('\n');
    }
    return result;
}

QStringList toTerminalScreen::screenText() const
{
    QStringList result;
    for (int row = 0; row < Rows; row++)
        result << text(history() + row, 0, history() + row, Columns - 1);
    return result;
}

QByteArray toTerminalScreen::takeAnswers()
{
    QByteArray result;
    result.swap(Answers);
    return result;
}

bool toTerminalScreen::takeBell()
{
    const bool rang = Bell;
    Bell = false;
    return rang;
}

void toTerminalScreen::notKnown(const QByteArray &what)
{
    // a program can send any number of kinds: the table stays small
    QByteArray key = what.left(40);
    if (!Unknown.contains(key) && Unknown.size() >= 200)
        key = "(more kinds)";
    if (++Unknown[key] == 1)
        qCDebug(toTerminalLog) << "not read:" << key;
}

toTerminalScreen::Line &toTerminalScreen::at(int row)
{
    Line &here = Now->lines[row];
    if (here.cells.size() < Columns)
        here.cells.resize(Columns);
    return here;
}

toTerminalScreen::Cell &toTerminalScreen::cell(int row, int column)
{
    return at(row).cells[column];
}

// Erased cells take the background that is set, as on a VT terminal
toTerminalScreen::Cell toTerminalScreen::blank() const
{
    Cell result;
    result.background = Pen.background;
    return result;
}

// A character two cells wide of which one half is about to be written over
// loses the other half too.
void toTerminalScreen::breakWide(int row, int column)
{
    if (column < 0 || column >= Columns)
        return;
    QList<Cell> &cells = at(row).cells;
    if ((cells[column].attributes & WideTail) && column > 0)
    {
        cells[column - 1].code = 0;
        cells[column - 1].more = 0;
        cells[column - 1].attributes &= ~Wide;
        cells[column].attributes &= ~WideTail;
    }
    else if ((cells[column].attributes & Wide) && column + 1 < Columns)
    {
        cells[column].code = 0;
        cells[column].more = 0;
        cells[column].attributes &= ~Wide;
        cells[column + 1].code = 0;
        cells[column + 1].attributes &= ~WideTail;
    }
}

// Cells from a column on are about to move: only a character that the
// move would cut in two is lost, one that moves whole stays.
void toTerminalScreen::splitWide(int row, int column)
{
    if (column > 0 && column < Columns && (at(row).cells[column].attributes & WideTail))
        breakWide(row, column);
}

// The joined characters of cells that were written over are still in the
// line's list: dropped when the list has outgrown the line.
void toTerminalScreen::tidy(Line &line)
{
    if (line.more.size() < line.cells.size())
        return;
    QStringList kept;
    for (Cell &cell : line.cells)
        if (cell.more)
        {
            kept.append(line.more.value(cell.more - 1));
            cell.more = quint16(kept.size());
        }
    line.more = kept;
}

void toTerminalScreen::erase(int row, int from, int to)
{
    from = qMax(from, 0);
    to = qMin(to, Columns - 1);
    if (from > to)
        return;
    Line &here = at(row);
    breakWide(row, from);
    breakWide(row, to);
    const Cell empty = blank();
    for (int column = from; column <= to; column++)
        here.cells[column] = empty;
    // erased to its end, the line no longer runs on into the next
    if (to == Columns - 1)
        here.wrapped = false;
    if (from == 0 && to == Columns - 1)
        here.more.clear();
}

void toTerminalScreen::scrollUp(int top, int bottom, int count, bool keep)
{
    count = qMin(count, bottom - top + 1);
    for (int done = 0; done < count; done++)
    {
        // what leaves the top of the main screen is kept
        if (keep && top == 0 && Now == &Main && HistoryLimit > 0)
        {
            History.push_back(std::move(Main.lines[0]));
            if (int(History.size()) > HistoryLimit)
            {
                History.pop_front();
                Dropped++;
            }
        }
        Now->lines.removeAt(top);
        Now->lines.insert(bottom, Line());
        if (Pen.background != Default)
            erase(bottom, 0, Columns - 1);
    }
}

void toTerminalScreen::scrollDown(int top, int bottom, int count)
{
    count = qMin(count, bottom - top + 1);
    for (int done = 0; done < count; done++)
    {
        Now->lines.removeAt(bottom);
        Now->lines.insert(top, Line());
        if (Pen.background != Default)
            erase(top, 0, Columns - 1);
    }
}

void toTerminalScreen::index()
{
    Now->pendingWrap = false;
    if (Now->row == Now->bottom)
        scrollUp(Now->top, Now->bottom, 1);
    else if (Now->row < Rows - 1)
        Now->row++;
}

void toTerminalScreen::reverseIndex()
{
    Now->pendingWrap = false;
    if (Now->row == Now->top)
        scrollDown(Now->top, Now->bottom, 1);
    else if (Now->row > 0)
        Now->row--;
}

void toTerminalScreen::moveTo(int row, int column)
{
    if (Origin)
        Now->row = qBound(Now->top, row + Now->top, Now->bottom);
    else
        Now->row = qBound(0, row, Rows - 1);
    Now->column = qBound(0, column, Columns - 1);
    Now->pendingWrap = false;
}

void toTerminalScreen::clampCursor()
{
    Now->row = Origin ? qBound(Now->top, Now->row, Now->bottom) : qBound(0, Now->row, Rows - 1);
    Now->column = qBound(0, Now->column, Columns - 1);
}

void toTerminalScreen::saveCursor()
{
    Buffer::Saved &saved = Now->saved;
    saved.row = Now->row;
    saved.column = Now->column;
    saved.pen = Pen;
    saved.origin = Origin;
    saved.pendingWrap = Now->pendingWrap;
    saved.charset = Charset;
    saved.drawing[0] = Drawing[0];
    saved.drawing[1] = Drawing[1];
}

void toTerminalScreen::restoreCursor()
{
    const Buffer::Saved &saved = Now->saved;
    Now->row = saved.row;
    Now->column = saved.column;
    Pen = saved.pen;
    Origin = saved.origin;
    Now->pendingWrap = saved.pendingWrap;
    Charset = saved.charset;
    Drawing[0] = saved.drawing[0];
    Drawing[1] = saved.drawing[1];
    clampCursor();
}

void toTerminalScreen::useAlternate(bool on, bool clear)
{
    if (on == (Now == &Alternate))
        return;
    if (on)
    {
        Alternate.row = Main.row;
        Alternate.column = Main.column;
        Alternate.pendingWrap = false;
        Alternate.top = 0;
        Alternate.bottom = Rows - 1;
        Now = &Alternate;
        if (clear)
            for (int row = 0; row < Rows; row++)
                erase(row, 0, Columns - 1);
    }
    else
        Now = &Main;
    clampCursor();
}

void toTerminalScreen::reset()
{
    Now = &Main;
    for (Buffer *buffer : { &Main, &Alternate })
    {
        buffer->lines.clear();
        buffer->lines.resize(Rows);
        buffer->row = buffer->column = 0;
        buffer->pendingWrap = false;
        buffer->top = 0;
        buffer->bottom = Rows - 1;
        buffer->saved = Buffer::Saved();
    }
    Dropped += qint64(History.size());
    History.clear();
    Pen = Cell();
    Origin = Insert = NewLine = CursorKeys = Keypad = Paste = Focus = MouseSgr = Synchronized = false;
    AutoWrap = ShowCursor = Blinks = true;
    Shape = Block;
    Mouse = NoMouse;
    Charset = 0;
    Drawing[0] = Drawing[1] = false;
    Last = 0;
    resetTabs();
}

void toTerminalScreen::resize(int columns, int rows)
{
    columns = qMax(columns, 2);
    rows = qMax(rows, 1);
    if (columns == Columns && rows == Rows)
        return;
    for (Buffer *buffer : { &Main, &Alternate })
    {
        while (buffer->lines.size() > rows)
        {
            // blank lines under the cursor go first, then lines off the top
            const Line &last = buffer->lines.constLast();
            const bool empty = std::all_of(last.cells.cbegin(), last.cells.cend(), [](const Cell &cell)
            {
                return cell.code == 0;
            });
            if (buffer->row < buffer->lines.size() - 1 && empty)
                buffer->lines.removeLast();
            else
            {
                if (buffer == &Main && HistoryLimit > 0)
                {
                    History.push_back(std::move(buffer->lines[0]));
                    if (int(History.size()) > HistoryLimit)
                    {
                        History.pop_front();
                        Dropped++;
                    }
                }
                buffer->lines.removeFirst();
                buffer->row = qMax(buffer->row - 1, 0);
                buffer->saved.row = qMax(buffer->saved.row - 1, 0);
            }
        }
        while (buffer->lines.size() < rows)
            buffer->lines.append(Line());
        if (columns < Columns)
            for (Line &line : buffer->lines)
                if (line.cells.size() > columns)
                {
                    line.cells.resize(columns);
                    Cell &edge = line.cells.last();
                    if (edge.attributes & Wide)
                        edge = Cell();
                }
        buffer->top = 0;
        buffer->bottom = rows - 1;
        buffer->pendingWrap = false;
        buffer->row = qBound(0, buffer->row, rows - 1);
        buffer->column = qBound(0, buffer->column, columns - 1);
        buffer->saved.row = qBound(0, buffer->saved.row, rows - 1);
        buffer->saved.column = qBound(0, buffer->saved.column, columns - 1);
    }
    Columns = columns;
    Rows = rows;
    resetTabs();
}

void toTerminalScreen::feed(const QByteArray &bytes)
{
    for (const char one : bytes)
    {
        const uchar byte = uchar(one);
        // a character of several bytes that is under way
        if (Expected > 0)
        {
            if ((byte & 0xc0) == 0x80)
            {
                Partial = (Partial << 6) | (byte & 0x3f);
                if (--Expected == 0)
                    // also a character written in more bytes than it needs: it could hide a control
                    put((Partial > 0x10ffff || Partial < Least || (Partial >= 0xd800 && Partial <= 0xdfff)) ? char32_t(0xfffd) : Partial);
                continue;
            }
            Expected = 0;
            put(0xfffd);
        }
        if (byte < 0x80 || Reading == Osc || Reading == String)
            put(byte);
        else if (byte >= 0xc2 && byte <= 0xdf)
        {
            Partial = byte & 0x1f;
            Expected = 1;
            Least = 0x80;
        }
        else if (byte >= 0xe0 && byte <= 0xef)
        {
            Partial = byte & 0x0f;
            Expected = 2;
            Least = 0x800;
        }
        else if (byte >= 0xf0 && byte <= 0xf4)
        {
            Partial = byte & 0x07;
            Expected = 3;
            Least = 0x10000;
        }
        else
            put(0xfffd);
    }
}

// One character, or inside a string of the program's one byte
void toTerminalScreen::put(char32_t code)
{
    switch (Reading)
    {
        case Osc:
            if (code == 0x07)
            {
                osc();
                Reading = Ground;
            }
            else if (code == 0x1b)
                Reading = OscEscape;
            else if (code == 0x18 || code == 0x1a)
                Reading = Ground;
            else if (code >= 0x20 && Text.size() < MostText)
                Text += char(code);
            return;
        case OscEscape:
            if (code == '\\')
                osc();
            Reading = Ground;
            if (code != '\\')
            {
                // not the end of the string but a new sequence
                Reading = Escape;
                Intermediates.clear();
                TooLong = false;
                put(code);
            }
            return;
        case String:
            if (code == 0x1b)
                Reading = StringEscape;
            else if (code == 0x18 || code == 0x1a)
                Reading = Ground;
            return;
        case StringEscape:
            Reading = code == '\\' ? Ground : String;
            return;
        default:
            break;
    }

    if (code == 0x1b)
    {
        Reading = Escape;
        Intermediates.clear();
        TooLong = false;
        return;
    }
    if (code == 0x18 || code == 0x1a)
    {
        Reading = Ground;
        return;
    }
    if (code < 0x20 || code == 0x7f)
    {
        // controls act in the middle of a sequence too
        if (code != 0x7f)
            control(uchar(code));
        return;
    }

    switch (Reading)
    {
        case Ground:
            print(code);
            break;
        case Escape:
        case EscapeIntermediate:
            if (code >= 0x20 && code <= 0x2f)
            {
                if (Intermediates.size() < MostIntermediates)
                    Intermediates += char(code);
                else
                    TooLong = true;
                Reading = EscapeIntermediate;
            }
            else if (Reading == Escape && code == '[')
            {
                Reading = Csi;
                Parameters.clear();
                ParameterOpen = false;
                ParameterExtra = false;
                TooLong = false;
                Marker = 0;
                Intermediates.clear();
            }
            else if (Reading == Escape && code == ']')
            {
                Reading = Osc;
                Text.clear();
            }
            else if (Reading == Escape && (code == 'P' || code == 'X' || code == '^' || code == '_'))
            {
                Reading = String;
                notKnown(code == 'P' ? "DCS" : code == 'X' ? "SOS" : code == '^' ? "PM" : "APC");
            }
            else
            {
                Reading = Ground;
                if (TooLong)
                    notKnown("ESC, too long");
                else if (code <= 0x7e)
                    escape(uchar(code));
            }
            break;
        case Csi:
            if (code >= '0' && code <= '9')
            {
                if (!ParameterOpen)
                {
                    if (Parameters.size() < MostParameters)
                        Parameters.append(QList<int> { -1 });
                    else
                        ParameterExtra = true; // more than are kept: left out, not added to the last
                    ParameterOpen = true;
                }
                if (!ParameterExtra && !Parameters.isEmpty())
                {
                    int &value = Parameters.last().last();
                    value = qMin((value < 0 ? 0 : value) * 10 + int(code - '0'), 99999);
                }
            }
            else if (code == ';' || code == ':')
            {
                if (!ParameterOpen)
                {
                    if (Parameters.size() < MostParameters)
                        Parameters.append(QList<int> { -1 });
                    else
                        ParameterExtra = true;
                }
                if (code == ';')
                {
                    ParameterOpen = false;
                    if (Parameters.size() >= MostParameters)
                        ParameterExtra = true;
                }
                else if (!ParameterExtra && !Parameters.isEmpty())
                {
                    if (Parameters.last().size() < 8)
                        Parameters.last().append(-1);
                    ParameterOpen = true;
                }
            }
            else if (code >= 0x3c && code <= 0x3f)
                Marker = uchar(code);
            else if (code >= 0x20 && code <= 0x2f)
            {
                if (Intermediates.size() < MostIntermediates)
                    Intermediates += char(code);
                else
                    TooLong = true;
            }
            else if (code >= 0x40 && code <= 0x7e)
            {
                Reading = Ground;
                if (TooLong)
                    notKnown("CSI, too long");
                else
                    csi(uchar(code));
            }
            else
                Reading = Ground;
            break;
        default:
            break;
    }
}

void toTerminalScreen::control(uchar byte)
{
    switch (byte)
    {
        case 0x07:
            Bell = true;
            break;
        case 0x08:
            if (Now->column > 0)
                Now->column--;
            Now->pendingWrap = false;
            break;
        case 0x09:
        {
            int column = Now->column + 1;
            while (column < Columns - 1 && !Tabs.at(column))
                column++;
            Now->column = qMin(column, Columns - 1);
            Now->pendingWrap = false;
            break;
        }
        case 0x0a:
        case 0x0b:
        case 0x0c:
            index();
            if (NewLine)
                Now->column = 0;
            break;
        case 0x0d:
            Now->column = 0;
            Now->pendingWrap = false;
            break;
        case 0x0e:
            Charset = 1;
            break;
        case 0x0f:
            Charset = 0;
            break;
        default:
            break;
    }
}

void toTerminalScreen::escape(uchar final)
{
    if (Intermediates.isEmpty())
    {
        switch (final)
        {
            case '7':
                saveCursor();
                return;
            case '8':
                restoreCursor();
                return;
            case 'D':
                index();
                return;
            case 'E':
                Now->column = 0;
                index();
                return;
            case 'H':
                Tabs[Now->column] = true;
                return;
            case 'M':
                reverseIndex();
                return;
            case 'c':
                reset();
                return;
            case '=':
                Keypad = true;
                return;
            case '>':
                Keypad = false;
                return;
            case '\\': // the end of a string that was over already
                return;
            default:
                break;
        }
    }
    else if (Intermediates == "(" || Intermediates == ")")
    {
        Drawing[Intermediates == "(" ? 0 : 1] = final == '0';
        return;
    }
    notKnown("ESC " + Intermediates + char(final));
}

int toTerminalScreen::parameter(int index, int fallback) const
{
    if (index >= Parameters.size() || Parameters.at(index).first() < 0)
        return fallback;
    return Parameters.at(index).first();
}

void toTerminalScreen::csi(uchar final)
{
    const auto count = [this](int index = 0)
    {
        return qMax(parameter(index, 1), 1);
    };
    Buffer &now = *Now;
    const auto unknown = [&]()
    {
        QByteArray what = "CSI ";
        if (Marker)
            what += char(Marker);
        what += Intermediates + char(final);
        notKnown(what);
    };

    if (Marker == '?' && Intermediates.isEmpty())
    {
        switch (final)
        {
            case 'h':
                setModes(true);
                return;
            case 'l':
                setModes(false);
                return;
            case 'n':
                if (parameter(0, 0) == 6)
                    answer("\x1b[?" + QByteArray::number(now.row - (Origin ? now.top : 0) + 1) + ";" + QByteArray::number(now.column + 1) + "R");
                else
                    unknown();
                return;
            case 'J':
            case 'K':
                break; // selective erase: erases as the plain one does
            default:
                unknown();
                return;
        }
    }
    else if (Marker == '?' && Intermediates == "$" && final == 'p')
    {
        // a question about one mode: 1 set, 2 not set, 0 not known here
        const int mode = parameter(0, 0);
        int state = 0;
        const auto told = [&state](bool on)
        {
            state = on ? 1 : 2;
        };
        switch (mode)
        {
            case 1: told(CursorKeys); break;
            case 6: told(Origin); break;
            case 7: told(AutoWrap); break;
            case 12: told(Blinks); break;
            case 25: told(ShowCursor); break;
            case 47: case 1047: case 1049: told(alternate()); break;
            case 1000: told(Mouse == MousePress); break;
            case 1002: told(Mouse == MouseDrag); break;
            case 1003: told(Mouse == MouseAny); break;
            case 1004: told(Focus); break;
            case 1006: told(MouseSgr); break;
            case 2004: told(Paste); break;
            case 2026: told(Synchronized); break;
            default: break;
        }
        answer("\x1b[?" + QByteArray::number(mode) + ";" + QByteArray::number(state) + "$y");
        return;
    }
    else if (Marker == '>' && Intermediates.isEmpty() && final == 'c')
    {
        answer("\x1b[>0;10;1c");
        return;
    }
    else if (Marker)
    {
        unknown();
        return;
    }
    else if (Intermediates == " " && final == 'q')
    {
        const int shape = parameter(0, 0);
        Shape = shape <= 2 ? Block : shape <= 4 ? UnderlineCursor : Bar;
        Blinks = shape == 0 || (shape & 1);
        return;
    }
    else if (Intermediates == "!" && final == 'p')
    {
        // soft reset: the modes, not what is on the screen
        Pen = Cell();
        Origin = Insert = CursorKeys = Keypad = false;
        AutoWrap = ShowCursor = true;
        now.top = 0;
        now.bottom = Rows - 1;
        now.saved = Buffer::Saved();
        Charset = 0;
        Drawing[0] = Drawing[1] = false;
        return;
    }
    else if (!Intermediates.isEmpty())
    {
        unknown();
        return;
    }

    switch (final)
    {
        case '@':
        {
            const int cells = qMin(count(), Columns - now.column);
            splitWide(now.row, now.column);
            QList<Cell> &line = at(now.row).cells;
            line.insert(now.column, cells, blank());
            line.resize(Columns);
            if (line.last().attributes & Wide)
                line.last() = blank();
            now.pendingWrap = false;
            break;
        }
        case 'A':
            now.row = qMax(now.row - count(), now.row >= now.top ? now.top : 0);
            now.pendingWrap = false;
            break;
        case 'B':
        case 'e':
            now.row = qMin(now.row + count(), now.row <= now.bottom ? now.bottom : Rows - 1);
            now.pendingWrap = false;
            break;
        case 'C':
        case 'a':
            now.column = qMin(now.column + count(), Columns - 1);
            now.pendingWrap = false;
            break;
        case 'D':
            now.column = qMax(now.column - count(), 0);
            now.pendingWrap = false;
            break;
        case 'E':
            now.row = qMin(now.row + count(), now.row <= now.bottom ? now.bottom : Rows - 1);
            now.column = 0;
            now.pendingWrap = false;
            break;
        case 'F':
            now.row = qMax(now.row - count(), now.row >= now.top ? now.top : 0);
            now.column = 0;
            now.pendingWrap = false;
            break;
        case 'G':
        case '`':
            now.column = qMin(count() - 1, Columns - 1);
            now.pendingWrap = false;
            break;
        case 'H':
        case 'f':
            moveTo(count(0) - 1, count(1) - 1);
            break;
        case 'I':
            for (int done = qMin(count(), Columns); done > 0; done--)
                control(0x09);
            break;
        case 'Z':
            for (int done = qMin(count(), Columns); done > 0; done--)
            {
                int column = now.column - 1;
                while (column > 0 && !Tabs.at(column))
                    column--;
                now.column = qMax(column, 0);
            }
            now.pendingWrap = false;
            break;
        case 'J':
            switch (parameter(0, 0))
            {
                case 0:
                    erase(now.row, now.column, Columns - 1);
                    for (int row = now.row + 1; row < Rows; row++)
                        erase(row, 0, Columns - 1);
                    break;
                case 1:
                    for (int row = 0; row < now.row; row++)
                        erase(row, 0, Columns - 1);
                    erase(now.row, 0, now.column);
                    break;
                case 2:
                    for (int row = 0; row < Rows; row++)
                        erase(row, 0, Columns - 1);
                    break;
                case 3:
                    Dropped += qint64(History.size());
                    History.clear();
                    break;
                default:
                    unknown();
                    break;
            }
            now.pendingWrap = false;
            break;
        case 'K':
            switch (parameter(0, 0))
            {
                case 0:
                    erase(now.row, now.column, Columns - 1);
                    break;
                case 1:
                    erase(now.row, 0, now.column);
                    break;
                case 2:
                    erase(now.row, 0, Columns - 1);
                    break;
                default:
                    unknown();
                    break;
            }
            now.pendingWrap = false;
            break;
        case 'L':
            if (now.row >= now.top && now.row <= now.bottom)
            {
                scrollDown(now.row, now.bottom, count());
                now.column = 0;
                now.pendingWrap = false;
            }
            break;
        case 'M':
            if (now.row >= now.top && now.row <= now.bottom)
            {
                // lines deleted are gone, not scrolled into the history
                scrollUp(now.row, now.bottom, count(), false);
                now.column = 0;
                now.pendingWrap = false;
            }
            break;
        case 'P':
        {
            const int cells = qMin(count(), Columns - now.column);
            breakWide(now.row, now.column);
            breakWide(now.row, now.column + cells - 1);
            QList<Cell> &line = at(now.row).cells;
            line.remove(now.column, cells);
            const Cell empty = blank();
            while (line.size() < Columns)
                line.append(empty);
            now.pendingWrap = false;
            break;
        }
        case 'S':
            scrollUp(now.top, now.bottom, count());
            break;
        case 'T':
            if (Parameters.size() <= 1)
                scrollDown(now.top, now.bottom, count());
            else
                unknown();
            break;
        case 'X':
            erase(now.row, now.column, now.column + count() - 1);
            now.pendingWrap = false;
            break;
        case 'b':
            if (Last)
                // no more than fills the screen from here: past that it would only scroll
                for (int done = qMin(count(), (Rows - 1 - now.row) * Columns + Columns - now.column); done > 0; done--)
                    print(Last);
            break;
        case 'c':
            if (parameter(0, 0) == 0)
                answer("\x1b[?62;22c");
            break;
        case 'd':
            moveTo(count() - 1, now.column);
            break;
        case 'g':
            if (parameter(0, 0) == 0)
                Tabs[now.column] = false;
            else if (parameter(0, 0) == 3)
                Tabs.fill(false);
            break;
        case 'h':
        case 'l':
            for (int index = 0; index < Parameters.size(); index++)
                switch (parameter(index, 0))
                {
                    case 4:
                        Insert = final == 'h';
                        break;
                    case 20:
                        NewLine = final == 'h';
                        break;
                    default:
                        notKnown("CSI " + QByteArray::number(parameter(index, 0)) + " " + char(final));
                        break;
                }
            break;
        case 'm':
            graphics();
            break;
        case 'n':
            if (parameter(0, 0) == 5)
                answer("\x1b[0n");
            else if (parameter(0, 0) == 6)
                answer("\x1b[" + QByteArray::number(now.row - (Origin ? now.top : 0) + 1) + ";" + QByteArray::number(now.column + 1) + "R");
            else
                unknown();
            break;
        case 'r':
        {
            const int top = count(0) - 1;
            const int bottom = qMin(parameter(1, Rows) <= 0 ? Rows : parameter(1, Rows), Rows) - 1;
            if (top < bottom)
            {
                now.top = top;
                now.bottom = bottom;
                moveTo(0, 0);
            }
            break;
        }
        case 's':
            saveCursor();
            break;
        case 'u':
            restoreCursor();
            break;
        case 't':
            if (parameter(0, 0) == 18)
                answer("\x1b[8;" + QByteArray::number(Rows) + ";" + QByteArray::number(Columns) + "t");
            else if (parameter(0, 0) == 8)
                ; // the pseudo console repeats the size it was given: the widget decides its size
            else
                notKnown("CSI " + QByteArray::number(parameter(0, 0)) + " t");
            break;
        default:
            unknown();
            break;
    }
}

void toTerminalScreen::setModes(bool on)
{
    for (int index = 0; index < Parameters.size(); index++)
    {
        const int mode = parameter(index, 0);
        switch (mode)
        {
            case 1:
                CursorKeys = on;
                break;
            case 6:
                Origin = on;
                moveTo(0, 0);
                break;
            case 7:
                AutoWrap = on;
                break;
            case 12:
                Blinks = on;
                break;
            case 25:
                ShowCursor = on;
                break;
            case 47:
            case 1047:
                useAlternate(on, on);
                break;
            case 1048:
                if (on)
                    saveCursor();
                else
                    restoreCursor();
                break;
            case 1049:
                if (on)
                {
                    saveCursor();
                    useAlternate(true, true);
                }
                else
                {
                    useAlternate(false, false);
                    restoreCursor();
                }
                break;
            case 1000:
                Mouse = on ? MousePress : NoMouse;
                break;
            case 1002:
                Mouse = on ? MouseDrag : NoMouse;
                break;
            case 1003:
                Mouse = on ? MouseAny : NoMouse;
                break;
            case 1004:
                Focus = on;
                break;
            case 1006:
                MouseSgr = on;
                break;
            case 2004:
                Paste = on;
                break;
            case 2026:
                Synchronized = on;
                break;
            default:
                notKnown("CSI ? " + QByteArray::number(mode) + (on ? " h" : " l"));
                break;
        }
    }
}

// SGR: how what is written from now on looks
void toTerminalScreen::graphics()
{
    if (Parameters.isEmpty())
    {
        Pen = Cell();
        return;
    }
    for (int index = 0; index < Parameters.size(); index++)
    {
        const QList<int> &given = Parameters.at(index);
        const int what = qMax(given.first(), 0);
        if (what == 38 || what == 48 || what == 58)
        {
            // a color of the 256 or by red, green, blue; with colons in one
            // parameter, with semicolons in the ones that follow
            quint32 color = Default;
            bool valid = false;
            if (given.size() > 1)
            {
                if (given.at(1) == 5 && given.size() > 2)
                {
                    color = Indexed | quint32(qBound(0, given.at(2), 255));
                    valid = true;
                }
                else if (given.at(1) == 2 && given.size() > 4)
                {
                    const int first = given.size() > 5 ? 3 : 2;
                    color = Direct | (quint32(qBound(0, given.at(first), 255)) << 16) | (quint32(qBound(0, given.at(first + 1), 255)) << 8)
                            | quint32(qBound(0, given.at(first + 2), 255));
                    valid = true;
                }
            }
            else if (parameter(index + 1, 0) == 5)
            {
                color = Indexed | quint32(qBound(0, parameter(index + 2, 0), 255));
                valid = index + 2 < Parameters.size();
                index += 2;
            }
            else if (parameter(index + 1, 0) == 2)
            {
                color = Direct | (quint32(qBound(0, parameter(index + 2, 0), 255)) << 16) | (quint32(qBound(0, parameter(index + 3, 0), 255)) << 8)
                        | quint32(qBound(0, parameter(index + 4, 0), 255));
                valid = index + 4 < Parameters.size();
                index += 4;
            }
            if (valid && what == 38)
                Pen.foreground = color;
            else if (valid && what == 48)
                Pen.background = color;
            // 58, the color of the underline: read, not shown
            continue;
        }
        switch (what)
        {
            case 0:
                Pen = Cell();
                break;
            case 1:
                Pen.attributes |= Bold;
                break;
            case 2:
                Pen.attributes |= Faint;
                break;
            case 3:
                Pen.attributes |= Italic;
                break;
            case 4:
                if (given.size() > 1 && given.at(1) == 0)
                    Pen.attributes &= ~Underline;
                else
                    Pen.attributes |= Underline;
                break;
            case 5:
            case 6:
            case 25:
                break; // blinking: shown steady
            case 7:
                Pen.attributes |= Inverse;
                break;
            case 8:
                Pen.attributes |= Hidden;
                break;
            case 9:
                Pen.attributes |= Strike;
                break;
            case 21:
                Pen.attributes |= Underline;
                break;
            case 22:
                Pen.attributes &= ~(Bold | Faint);
                break;
            case 23:
                Pen.attributes &= ~Italic;
                break;
            case 24:
                Pen.attributes &= ~Underline;
                break;
            case 27:
                Pen.attributes &= ~Inverse;
                break;
            case 28:
                Pen.attributes &= ~Hidden;
                break;
            case 29:
                Pen.attributes &= ~Strike;
                break;
            case 39:
                Pen.foreground = Default;
                break;
            case 49:
                Pen.background = Default;
                break;
            case 59:
                break;
            default:
                if (what >= 30 && what <= 37)
                    Pen.foreground = Indexed | quint32(what - 30);
                else if (what >= 40 && what <= 47)
                    Pen.background = Indexed | quint32(what - 40);
                else if (what >= 90 && what <= 97)
                    Pen.foreground = Indexed | quint32(what - 90 + 8);
                else if (what >= 100 && what <= 107)
                    Pen.background = Indexed | quint32(what - 100 + 8);
                else
                    notKnown("SGR " + QByteArray::number(what));
                break;
        }
    }
}

void toTerminalScreen::osc()
{
    const int cut = Text.indexOf(';');
    bool isNumber = false;
    const int number = (cut < 0 ? Text : Text.left(cut)).toInt(&isNumber);
    const QByteArray rest = cut < 0 ? QByteArray() : Text.mid(cut + 1);
    if (!isNumber)
    {
        notKnown("OSC");
        return;
    }
    const auto color = [](quint32 rgb)
    {
        const auto part = [](quint32 value)
        {
            return QByteArray::number(value * 0x101, 16).rightJustified(4, '0');
        };
        return "rgb:" + part((rgb >> 16) & 0xff) + "/" + part((rgb >> 8) & 0xff) + "/" + part(rgb & 0xff);
    };
    switch (number)
    {
        case 0:
        case 2:
            Title = QString::fromUtf8(rest);
            break;
        case 1: // the name of an icon
        case 8: // a link: its text is shown as any other
            break;
        case 10:
        case 11:
            if (rest == "?")
                answer("\x1b]" + QByteArray::number(number) + ";" + color(number == 10 ? DefaultForeground : DefaultBackground) + "\x1b\\");
            else
                notKnown("OSC " + QByteArray::number(number));
            break;
        default:
            notKnown("OSC " + QByteArray::number(number));
            break;
    }
}

void toTerminalScreen::print(char32_t code)
{
    Buffer &now = *Now;
    if (Drawing[Charset] && code >= 0x60 && code <= 0x7e)
        code = DrawingSet[code - 0x60];
    const int wide = width(code);
    if (wide == 0)
    {
        // joins the character before it
        int column = now.pendingWrap ? now.column : now.column - 1;
        if (column < 0)
            return;
        Line &line = at(now.row);
        if ((line.cells[column].attributes & WideTail) && column > 0)
            column--;
        Cell &target = line.cells[column];
        if (target.code == 0)
            return;
        if (!target.more)
        {
            tidy(line);
            if (line.more.size() >= 0xffff)
                return;
            line.more.append(QString());
            target.more = quint16(line.more.size());
        }
        QString &more = line.more[target.more - 1];
        if (more.size() < 16)
            more += QString::fromUcs4(&code, 1);
        return;
    }
    Last = code;

    if (now.pendingWrap)
    {
        now.pendingWrap = false;
        if (AutoWrap)
        {
            at(now.row).wrapped = true;
            now.column = 0;
            index();
        }
    }
    if (wide == 2 && now.column == Columns - 1)
    {
        if (AutoWrap)
        {
            erase(now.row, now.column, now.column);
            at(now.row).wrapped = true;
            now.column = 0;
            index();
        }
        else
            now.column = Columns - 2;
    }

    Line &line = at(now.row);
    if (Insert)
    {
        splitWide(now.row, now.column);
        line.cells.insert(now.column, wide, blank());
        line.cells.resize(Columns);
        if (line.cells.last().attributes & Wide)
            line.cells.last() = blank();
    }
    breakWide(now.row, now.column);
    if (wide == 2)
        breakWide(now.row, now.column + 1);

    Cell written = Pen;
    written.code = code;
    written.more = 0;
    if (wide == 2)
    {
        written.attributes |= Wide;
        line.cells[now.column] = written;
        written.code = 0;
        written.attributes = quint16((written.attributes & ~Wide) | WideTail);
        line.cells[now.column + 1] = written;
    }
    else
        line.cells[now.column] = written;

    if (now.column + wide >= Columns)
    {
        // written anew to its end: whether it runs on is decided by what comes
        line.wrapped = false;
        now.column = Columns - 1;
        now.pendingWrap = AutoWrap;
    }
    else
        now.column += wide;
}
