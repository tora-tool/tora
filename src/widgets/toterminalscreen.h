// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QHash>
#include <QtCore/QList>
#include <QtCore/QString>
#include <QtCore/QStringList>

#include <deque>

/** What a program writes to a terminal, turned into a grid of cells.
 *
 * Reads the sequences a program behind a Windows pseudo console sends (the
 * list is in docs/WINDOWS-TERMINAL.md). Knows nothing of windows, fonts or
 * processes, so that tests can feed it bytes on any platform.
 */
class toTerminalScreen
{
    public:
        enum Attribute
        {
            Bold = 0x001,
            Faint = 0x002,
            Italic = 0x004,
            Underline = 0x008,
            Inverse = 0x010,
            Hidden = 0x020,
            Strike = 0x040,
            Wide = 0x100,     // the left half of a character two cells wide
            WideTail = 0x200  // its right half: nothing of its own
        };

        /** A color: Default, a place in the palette of 256, or red, green, blue */
        enum ColorKind : quint32 { Default = 0, Indexed = 0x01000000, Direct = 0x02000000, KindMask = 0xff000000 };

        struct Cell
        {
            char32_t code = 0;   // 0: never written or erased, shows as a blank
            quint32 foreground = Default;
            quint32 background = Default;
            quint16 attributes = 0;
            quint16 more = 0;    // 1 + place in Line::more of what follows the code in this cell
            bool operator==(const Cell &) const = default;
        };

        struct Line
        {
            QList<Cell> cells;   // may be shorter than the screen is wide
            QStringList more;    // combining marks and joined characters
            bool wrapped = false; // goes on in the next line
        };

        enum MouseMode { NoMouse, MousePress, MouseDrag, MouseAny };
        enum CursorShape { Block, UnderlineCursor, Bar };

        toTerminalScreen(int columns = 80, int rows = 24);

        /** Bytes from the program, as they come: sequences and characters
         * may be cut anywhere between two calls. */
        void feed(const QByteArray &bytes);
        void resize(int columns, int rows);

        int columns() const { return Columns; }
        int rows() const { return Rows; }
        /** Lines scrolled off the top of the main screen */
        int history() const { return int(History.size()); }
        /** History and screen as one: 0 is the oldest line kept */
        const Line &line(int index) const;
        int lines() const { return history() + Rows; }
        /** How many lines were ever dropped from the history: line(i) keeps
         * the number dropped() + i for as long as it is kept. */
        qint64 dropped() const { return Dropped; }
        void setHistoryLimit(int lines);

        /** The text of one cell (empty for a blank) */
        QString text(const Line &line, int column) const;
        /** Text from one place to another, both in lines of line() and
         * columns, the end included; lines that wrapped are joined. */
        QString text(int fromLine, int fromColumn, int toLine, int toColumn) const;
        /** The screen without the history, a line each, blanks at the ends cut */
        QStringList screenText() const;

        int cursorRow() const { return Now->row; }
        int cursorColumn() const { return Now->column; }
        bool cursorVisible() const { return ShowCursor; }
        CursorShape cursorShape() const { return Shape; }
        bool cursorBlinks() const { return Blinks; }

        bool alternate() const { return Now == &Alternate; }
        bool applicationCursor() const { return CursorKeys; }
        bool bracketedPaste() const { return Paste; }
        bool focusReports() const { return Focus; }
        MouseMode mouseMode() const { return Mouse; }
        bool mouseSgr() const { return MouseSgr; }
        /** The program asked that nothing be drawn until it says so */
        bool synchronized() const { return Synchronized; }
        QString title() const { return Title; }

        /** What the program is to be told in answer to its questions */
        QByteArray takeAnswers();
        bool takeBell();

        /** The colors a question about them is answered with (0xRRGGBB) */
        void setDefaultColors(quint32 foreground, quint32 background);

        /** Sequences that were read and dropped because this class does not
         * know them, each with how often it came. Printable form. */
        const QHash<QByteArray, int> &unknown() const { return Unknown; }

        /** How many cells a character takes: 0 (joins the one before), 1 or 2 */
        static int width(char32_t code);

    private:
        struct Buffer
        {
            QList<Line> lines;
            int row = 0, column = 0;
            bool pendingWrap = false;
            int top = 0, bottom = 0; // scroll region, both included
            // what DECSC keeps
            struct Saved
            {
                int row = 0, column = 0;
                Cell pen;
                bool origin = false, pendingWrap = false;
                int charset = 0;
                bool drawing[2] = { false, false };
            } saved;
        };

        enum State { Ground, Escape, EscapeIntermediate, Csi, Osc, OscEscape, String, StringEscape };

        void put(char32_t code);
        void control(uchar byte);
        void escape(uchar final);
        void csi(uchar final);
        void osc();
        void print(char32_t code);
        void setModes(bool on);
        void graphics();
        void notKnown(const QByteArray &what);

        Line &at(int row);
        Cell &cell(int row, int column);
        Cell blank() const;
        void erase(int row, int from, int to);
        void scrollUp(int top, int bottom, int count, bool keep = true);
        void scrollDown(int top, int bottom, int count);
        void index();
        void reverseIndex();
        void moveTo(int row, int column);
        void useAlternate(bool on, bool clear);
        void saveCursor();
        void restoreCursor();
        void clampCursor();
        void reset();
        void resetTabs();
        int parameter(int index, int fallback) const;
        void answer(const QByteArray &bytes) { Answers += bytes; }
        void breakWide(int row, int column);
        void splitWide(int row, int column);
        static void tidy(Line &line);

        int Columns, Rows;
        Buffer Main, Alternate;
        Buffer *Now;
        std::deque<Line> History;
        int HistoryLimit = 10000;
        qint64 Dropped = 0;
        Line Empty;

        Cell Pen;
        bool Origin = false, AutoWrap = true, Insert = false, NewLine = false;
        bool CursorKeys = false, Keypad = false, Paste = false, Focus = false, MouseSgr = false, Synchronized = false;
        bool ShowCursor = true, Blinks = true;
        CursorShape Shape = Block;
        MouseMode Mouse = NoMouse;
        int Charset = 0;
        bool Drawing[2] = { false, false };
        QList<bool> Tabs;
        char32_t Last = 0;
        QString Title;
        QByteArray Answers;
        bool Bell = false;
        quint32 DefaultForeground = 0xd0d0d0, DefaultBackground = 0x000000;
        QHash<QByteArray, int> Unknown;

        // the reader's state
        State Reading = Ground;
        char32_t Partial = 0;
        int Expected = 0;
        char32_t Least = 0;        // the smallest character the bytes under way may give
        QList<QList<int>> Parameters;
        bool ParameterOpen = false;
        bool ParameterExtra = false; // more parameters than are kept
        bool TooLong = false;        // more intermediate bytes than a sequence has
        uchar Marker = 0;
        QByteArray Intermediates;
        QByteArray Text;
};
