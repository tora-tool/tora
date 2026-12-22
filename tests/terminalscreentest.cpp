// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
// Tests of the terminal's screen (widgets/toterminalscreen) and of what it
// sends for keys (widgets/toterminalkeys). With a folder as the argument,
// the recordings in it are played too: see tests/terminal/README.md.

#include "widgets/toterminalkeys.h"
#include "widgets/toterminalscreen.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <cstdio>

static int failed = 0, checks = 0;

static void check(bool good, const char *what, const QString &detail = QString())
{
    ++checks;
    if (!good)
    {
        ++failed;
        printf("FAIL %s %s\n", what, qPrintable(detail));
    }
}

typedef toTerminalScreen Screen;

static QString shown(const Screen &screen)
{
    QStringList lines = screen.screenText();
    while (!lines.isEmpty() && lines.last().isEmpty())
        lines.removeLast();
    return lines.join('\n');
}

static QString after(const QByteArray &bytes, int columns = 20, int rows = 5)
{
    Screen screen(columns, rows);
    screen.feed(bytes);
    return shown(screen);
}

static QString place(const Screen &screen)
{
    return QString("%1,%2").arg(screen.cursorRow()).arg(screen.cursorColumn());
}

static const Screen::Cell &cellAt(const Screen &screen, int row, int column)
{
    static const Screen::Cell none;
    const Screen::Line &line = screen.line(screen.history() + row);
    return column < line.cells.size() ? line.cells.at(column) : none;
}

// A recording: "S <columns> <rows>\n" sets the size, "D <count>\n" is
// followed by that many bytes from the program and a line end.
static bool play(const QString &file, Screen &screen)
{
    QFile in(file);
    if (!in.open(QIODevice::ReadOnly))
        return false;
    while (!in.atEnd())
    {
        const QList<QByteArray> head = in.readLine().trimmed().split(' ');
        if (head.size() == 3 && head.at(0) == "S")
            screen.resize(head.at(1).toInt(), head.at(2).toInt());
        else if (head.size() == 2 && head.at(0) == "D")
        {
            const QByteArray bytes = in.read(head.at(1).toInt());
            if (bytes.size() != head.at(1).toInt())
                return false;
            // cut in odd places, as a pipe cuts
            for (int from = 0; from < bytes.size(); from += 7)
                screen.feed(bytes.mid(from, 7));
            in.readLine();
            screen.takeAnswers();
        }
        else if (!(head.size() == 1 && head.at(0).isEmpty()))
            return false;
    }
    return true;
}

// What is expected of a recording: "line <row> <text>" (the row's text),
// "has <text>" (somewhere on the screen), "cell <row> <column> <foreground>
// <background> <attributes>" (numbers in hex), "cursor <row> <column>",
// "history <least>", "alternate <0|1>", "unknown <most kinds>".
static void expect(const QString &name, const QString &file, const Screen &screen)
{
    QFile in(file);
    if (!in.open(QIODevice::ReadOnly))
    {
        check(false, "a recording has its expectations", file);
        return;
    }
    const QStringList text = screen.screenText();
    while (!in.atEnd())
    {
        const QString line = QString::fromUtf8(in.readLine()).remove('\r').remove('\n');
        const QString what = line.section(' ', 0, 0);
        const QByteArray label = (name + ": " + line).toUtf8();
        if (what.isEmpty() || what.startsWith('#'))
            continue;
        if (what == "line")
            check(text.value(line.section(' ', 1, 1).toInt()) == line.section(' ', 2), label.constData(), text.value(line.section(' ', 1, 1).toInt()));
        else if (what == "has")
            check(text.join('\n').contains(line.section(' ', 1)), label.constData(), text.join('\n'));
        else if (what == "cell")
        {
            const Screen::Cell &cell = cellAt(screen, line.section(' ', 1, 1).toInt(), line.section(' ', 2, 2).toInt());
            const QString is = QString("%1 %2 %3").arg(cell.foreground, 0, 16).arg(cell.background, 0, 16).arg(cell.attributes, 0, 16);
            check(is == line.section(' ', 3), label.constData(), is);
        }
        else if (what == "cursor")
            check(place(screen) == line.section(' ', 1, 1) + "," + line.section(' ', 2, 2), label.constData(), place(screen));
        else if (what == "history")
            check(screen.history() >= line.section(' ', 1, 1).toInt(), label.constData(), QString::number(screen.history()));
        else if (what == "alternate")
            check(screen.alternate() == (line.section(' ', 1, 1) == "1"), label.constData());
        else if (what == "unknown")
            check(screen.unknown().size() <= line.section(' ', 1, 1).toInt(), label.constData(), QString::fromLatin1(screen.unknown().keys().join(", ")));
        else
            check(false, "an expectation is understood", line);
    }
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);

    // --- plain text, line ends, wrapping
    check(after("hello\r\nworld") == "hello\nworld", "text and a new line", after("hello\r\nworld"));
    check(after("abc\rX") == "Xbc", "carriage return", after("abc\rX"));
    check(after("abc\b\bX") == "aXc", "backspace");
    check(after("a\tb") == "a       b", "a tab stop every eight", after("a\tb"));
    check(after("0123456789", 5, 3) == "01234\n56789", "a long line wraps", after("0123456789", 5, 3));
    {
        Screen screen(5, 3);
        screen.feed("01234");
        check(place(screen) == "0,4", "the cursor waits in the last column", place(screen));
        screen.feed("\r\nab");
        check(shown(screen) == "01234\nab", "a line end after a full line gives no empty line", shown(screen));
        check(!screen.line(0).wrapped, "a full line that was ended did not wrap");
        screen.feed("\x1b[2J\x1b[H0123456789");
        check(screen.line(screen.history()).wrapped, "a line that ran on is marked");
        check(screen.text(screen.history(), 0, screen.history() + 1, 4) == "0123456789", "wrapped lines are joined when copied");
    }
    check(after("\x1b[?7l0123456789", 5, 3) == "01239", "without wrapping the last column is written over", after("\x1b[?7l0123456789", 5, 3));

    // --- scrolling and the history
    {
        Screen screen(10, 3);
        screen.feed("1\r\n2\r\n3\r\n4\r\n5");
        check(shown(screen) == "3\n4\n5", "the screen scrolls", shown(screen));
        check(screen.history() == 2 && screen.text(0, 0, 1, 9) == "1\n2", "what scrolls off is kept", screen.text(0, 0, 1, 9));
        screen.setHistoryLimit(1);
        check(screen.history() == 1 && screen.dropped() == 1, "the history has a limit");
        screen.feed("\x1b[3J");
        check(screen.history() == 0, "ED 3 clears the history");
        screen.feed("\x1b[?1049h" "alt\r\n\r\n\r\n\r\nx");
        check(screen.alternate() && screen.history() == 0, "the alternate screen keeps no history");
        screen.feed("\x1b[?1049l");
        check(!screen.alternate() && shown(screen) == "3\n4\n5" && place(screen) == "2,1", "back from the alternate screen", shown(screen) + " " + place(screen));
    }
    check(after("1\r\n2\r\n3\r\n4\x1b[2;3r\x1b[3;1H\n", 10, 4) == "1\n3\n\n4", "a scroll region", after("1\r\n2\r\n3\r\n4\x1b[2;3r\x1b[3;1H\n", 10, 4));
    check(after("1\r\n2\r\n3\x1b[1;1H\x1bM", 10, 3) == "\n1\n2", "reverse index at the top scrolls down", after("1\r\n2\r\n3\x1b[1;1H\x1bM", 10, 3));
    check(after("1\r\n2\r\n3\x1b[2;1H\x1b[L", 10, 3) == "1\n\n2", "insert a line");
    check(after("1\r\n2\r\n3\x1b[1;1H\x1b[M", 10, 3) == "2\n3", "delete a line");
    {
        Screen screen(10, 3);
        screen.feed("1\r\n2\r\n3\x1b[1;1H\x1b[M");
        check(screen.history() == 0, "a deleted line is not history");
        screen.feed("\x1b[S");
        check(screen.history() == 1, "a scrolled line is");
    }

    // --- cursor and erasing
    check(after("\x1b[2;3Hx") == "\n  x", "cursor position", after("\x1b[2;3Hx"));
    check(after("abc\x1b[2Dx\x1b[Cy\x1b[Bz\x1b[Aw") == "axcy w\n    z", "relative moves", after("abc\x1b[2Dx\x1b[Cy\x1b[Bz\x1b[Aw"));
    check(after("abcdef\x1b[1;3H\x1b[K") == "ab", "erase to the end of the line");
    check(after("abcdef\x1b[1;3H\x1b[1K") == "   def", "erase to the start of the line");
    check(after("abcdef\x1b[1;3H\x1b[2X") == "ab  ef", "erase characters");
    check(after("abcdef\x1b[1;3H\x1b[2P") == "abef", "delete characters");
    check(after("abcdef\x1b[1;3H\x1b[2@") == "ab  cdef", "insert characters");
    check(after("abcdef\x1b[1;3H\x1b[4hXY") == "abXYcdef", "insert mode");
    check(after("ab\r\ncd\r\nef\x1b[2;2H\x1b[J") == "ab\nc", "erase below");
    check(after("ab\r\ncd\r\nef\x1b[2;2H\x1b[1J") == "\n\nef", "erase above", after("ab\r\ncd\r\nef\x1b[2;2H\x1b[1J"));
    check(after("ab\x1b" "7\r\ncd\x1b" "8X") == "abX\ncd", "save and restore the cursor");
    check(after("x\x1b[5b") == "xxxxxx", "repeat");
    check(after("\x1b[3;3H\x1b[?6h\x1b[2;4r\x1b[1;1Hx", 10, 5) == "\nx", "origin mode counts from the region", after("\x1b[3;3H\x1b[?6h\x1b[2;4r\x1b[1;1Hx", 10, 5));
    check(after("\x1b(0lqk\x1b(Bq") == QString::fromUtf8("┌─┐q"), "the line drawing set", after("\x1b(0lqk\x1b(Bq"));

    // --- colors and attributes
    {
        Screen screen(20, 3);
        screen.feed("\x1b[1;31;44mA\x1b[0mB\x1b[38;5;200mC\x1b[48;2;1;2;3mD\x1b[38:2::10:20:30mE\x1b[38:5:17mF\x1b[m\x1b[4:3mG\x1b[4:0mH\x1b[7;9mI\x1b[27;29mJ\x1b[91;102mK");
        check(cellAt(screen, 0, 0).foreground == (Screen::Indexed | 1) && cellAt(screen, 0, 0).background == (Screen::Indexed | 4)
              && cellAt(screen, 0, 0).attributes == Screen::Bold, "bold, red on blue");
        check(cellAt(screen, 0, 1) == Screen::Cell { U'B', 0, 0, 0, 0 }, "reset");
        check(cellAt(screen, 0, 2).foreground == (Screen::Indexed | 200), "a color of the 256");
        check(cellAt(screen, 0, 3).background == (Screen::Direct | 0x010203), "a color by red, green, blue");
        check(cellAt(screen, 0, 4).foreground == (Screen::Direct | 0x0a141e), "the same with colons", QString::number(cellAt(screen, 0, 4).foreground, 16));
        check(cellAt(screen, 0, 5).foreground == (Screen::Indexed | 17), "a color of the 256 with colons");
        check(cellAt(screen, 0, 6).attributes == Screen::Underline && cellAt(screen, 0, 7).attributes == 0, "underline kinds");
        check(cellAt(screen, 0, 8).attributes == (Screen::Inverse | Screen::Strike) && cellAt(screen, 0, 9).attributes == 0, "inverse and strike");
        check(cellAt(screen, 0, 10).foreground == (Screen::Indexed | 9) && cellAt(screen, 0, 10).background == (Screen::Indexed | 10), "bright colors");
        screen.feed("\x1b[0;41m\x1b[2;1H\x1b[K");
        check(cellAt(screen, 1, 7).background == (Screen::Indexed | 1), "erased cells take the background");
        check(screen.unknown().isEmpty(), "nothing of this was unknown", QString::fromLatin1(screen.unknown().keys().join(", ")));
    }

    // --- widths: what the console host counts
    {
        // CJK, an emoji, a combining mark: 2 + 2 + 1 cells, then x
        Screen screen(20, 3);
        screen.feed(QString::fromUtf8("漢😀e\u0301x").toUtf8());
        check(place(screen) == "0,6", "wide, wide, combined, narrow: six cells", place(screen));
        check((cellAt(screen, 0, 0).attributes & Screen::Wide) && (cellAt(screen, 0, 1).attributes & Screen::WideTail), "a CJK character has two halves");
        check(cellAt(screen, 0, 2).code == 0x1f600 && (cellAt(screen, 0, 3).attributes & Screen::WideTail), "an emoji has two halves");
        check(screen.text(screen.line(0), 4) == QString::fromUtf8("e\u0301"), "the mark is in the cell of its letter");
        check(shown(screen) == QString::fromUtf8("漢😀e\u0301x"), "and the text is whole", shown(screen));
        screen.feed("\x1b[1;2HZ");
        check(shown(screen) == QString::fromUtf8(" Z😀e\u0301x"), "writing over one half blanks the other", shown(screen));
        check(Screen::width(0x26a0) == 1 && Screen::width(0xfe0f) == 0 && Screen::width(0x200d) == 0 && Screen::width(0x2500) == 1
              && Screen::width(0xff21) == 2 && Screen::width(0xac00) == 2 && Screen::width(0x1f680) == 2 && Screen::width('a') == 1,
              "widths of single characters");
    }
    check(after(QString::fromUtf8("abc漢").toUtf8(), 4, 3) == QString::fromUtf8("abc\n漢"), "a wide character that does not fit goes to the next line");
    {
        // cut in the middle of a character and of a sequence
        Screen screen(20, 3);
        const QByteArray bytes = QString::fromUtf8("é\x1b[31m漢").toUtf8();
        for (const char one : bytes)
            screen.feed(QByteArray(1, one));
        check(shown(screen) == QString::fromUtf8("é漢") && cellAt(screen, 0, 1).foreground == (Screen::Indexed | 1), "bytes one at a time", shown(screen));
        screen.feed("\xff\xc3(");
        check(shown(screen).endsWith(QString::fromUtf8("\ufffd\ufffd(")), "bytes that are no UTF-8", shown(screen));
    }

    // --- modes, questions, strings
    {
        Screen screen(20, 5);
        screen.feed("\x1b[?1h\x1b[?2004h\x1b[?1004h\x1b[?1002;1006h\x1b[?25l\x1b[?2026h\x1b[5 q");
        check(screen.applicationCursor() && screen.bracketedPaste() && screen.focusReports() && screen.mouseMode() == Screen::MouseDrag
              && screen.mouseSgr() && !screen.cursorVisible() && screen.synchronized() && screen.cursorShape() == Screen::Bar, "modes are set");
        screen.feed("\x1b[?1l\x1b[?2004l\x1b[?1004l\x1b[?1002l\x1b[?25h\x1b[?2026l\x1b[2 q");
        check(!screen.applicationCursor() && !screen.bracketedPaste() && !screen.focusReports() && screen.mouseMode() == Screen::NoMouse
              && screen.cursorVisible() && !screen.synchronized() && screen.cursorShape() == Screen::Block && !screen.cursorBlinks(), "and cleared");
        screen.feed("\x1b[3;4H\x1b[6n\x1b[c\x1b[5n\x1b[?2026$p\x1b[?777$p\x1b[18t");
        check(screen.takeAnswers() == "\x1b[3;4R\x1b[?62;22c\x1b[0n\x1b[?2026;2$y\x1b[?777;0$y\x1b[8;5;20t", "questions are answered");
        screen.setDefaultColors(0x102030, 0xffffff);
        screen.feed("\x1b]11;?\x07\x1b]10;?\x1b\\");
        check(screen.takeAnswers() == "\x1b]11;rgb:ffff/ffff/ffff\x1b\\\x1b]10;rgb:1010/2020/3030\x1b\\", "and the one about colors");
        screen.feed(QString::fromUtf8("\x1b]0;título\x07").toUtf8());
        check(screen.title() == QString::fromUtf8("título"), "the title", screen.title());
        screen.feed("\x1b[1;1H\x1b]8;;https://example.org\x1b\\link\x1b]8;;\x1b\\");
        check(shown(screen) == "link", "the text of a link is shown", shown(screen));
        check(screen.unknown().isEmpty(), "all of that was known", QString::fromLatin1(screen.unknown().keys().join(", ")));
        // what is not known is dropped whole and counted, never drawn
        screen.feed("\x1b[2J\x1b[H\x1b[?9001h\x1b[>4;2m\x1bPq#0;2;0;0;0#0~~\x1b\\\x1b]52;c;Zm9v\x07\x1b[?9001h" "ok");
        check(shown(screen) == "ok", "unknown sequences leave no trace", shown(screen));
        check(screen.unknown().value("CSI ? 9001 h") == 2 && screen.unknown().contains("DCS") && screen.unknown().contains("OSC 52")
              && screen.unknown().contains("CSI >m"), "and are counted", QString::fromLatin1(screen.unknown().keys().join(", ")));
        screen.feed("\x07");
        check(screen.takeBell() && !screen.takeBell(), "the bell");
        screen.feed("ab\x1b[31\x18" "cd\x1b" "c");
        check(shown(screen).isEmpty() && place(screen) == "0,0", "a full reset");
    }

    // --- resizing
    {
        Screen screen(10, 4);
        screen.feed("1\r\n2\r\n3\r\n4");
        screen.resize(10, 2);
        check(shown(screen) == "3\n4" && screen.history() == 2 && place(screen) == "1,1", "fewer rows: the top goes to the history", shown(screen) + " " + place(screen));
        screen.resize(10, 4);
        check(shown(screen) == "3\n4" && place(screen) == "1,1", "more rows: room below");
        screen.feed("\x1b[2J\x1b[Habcdefghij");
        screen.resize(5, 4);
        check(shown(screen) == "abcde" && place(screen) == "0,4", "fewer columns cut", shown(screen) + " " + place(screen));
        screen.resize(12, 4);
        screen.feed("\x1b[1;12HX");
        check(shown(screen) == "abcde      X", "more columns can be written to", shown(screen));
        Screen low(10, 4);
        low.feed("1\r\n2");
        low.resize(10, 2);
        check(shown(low) == "1\n2" && low.history() == 0, "blank rows under the cursor go first");
    }

    // --- keys
    {
        using namespace toTerminalKeys;
        const Qt::KeyboardModifiers none;
        check(key(Qt::Key_A, none, "a", false) == "a" && key(Qt::Key_A, Qt::ShiftModifier, "A", false) == "A", "letters");
        check(key(Qt::Key_C, Qt::ControlModifier, "\x03", false) == "\x03" && key(Qt::Key_C, Qt::ControlModifier, "", false) == "\x03", "Ctrl+C");
        check(key(Qt::Key_Space, Qt::ControlModifier, " ", false) == QByteArray(1, '\0'), "Ctrl+Space");
        check(key(Qt::Key_B, Qt::AltModifier, "b", false) == "\x1b" "b", "Alt+letter");
        check(key(Qt::Key_At, Qt::ControlModifier | Qt::AltModifier, "@", false) == "@", "AltGr types its character");
        check(key(Qt::Key_Up, none, "", false) == "\x1b[A" && key(Qt::Key_Up, none, "", true) == "\x1bOA"
              && key(Qt::Key_Up, Qt::ControlModifier, "", true) == "\x1b[1;5A", "arrows");
        check(key(Qt::Key_Home, none, "", false) == "\x1b[H" && key(Qt::Key_End, Qt::ShiftModifier, "", false) == "\x1b[1;2F", "Home and End");
        check(key(Qt::Key_Delete, none, "", false) == "\x1b[3~" && key(Qt::Key_PageUp, Qt::ControlModifier, "", false) == "\x1b[5;5~", "the keys with numbers");
        check(key(Qt::Key_F1, none, "", false) == "\x1bOP" && key(Qt::Key_F5, none, "", false) == "\x1b[15~" && key(Qt::Key_F12, none, "", false) == "\x1b[24~"
              && key(Qt::Key_F4, Qt::ShiftModifier, "", false) == "\x1b[1;2S", "function keys");
        check(key(Qt::Key_Return, none, "\r", false) == "\r" && key(Qt::Key_Return, Qt::ShiftModifier, "\r", false) == "\x1b\r", "Return and Shift+Return");
        check(key(Qt::Key_Backspace, none, "\b", false) == "\x7f" && key(Qt::Key_Backspace, Qt::ControlModifier, "", false) == "\x08", "Backspace");
        check(key(Qt::Key_Tab, none, "\t", false) == "\t" && key(Qt::Key_Backtab, Qt::ShiftModifier, "", false) == "\x1b[Z", "Tab");
        check(key(Qt::Key_Escape, none, "\x1b", false) == "\x1b", "Escape");
        check(key(Qt::Key_Shift, Qt::ShiftModifier, "", false).isEmpty(), "a modifier alone sends nothing");
        check(key(Qt::Key_Udiaeresis, none, QString::fromUtf8("ü"), false) == QByteArray("\xc3\xbc"), "a letter outside ASCII");
        check(pasted("a\r\nb\nc", false) == "a\rb\rc", "pasted line ends");
        check(pasted("a\x1b[201~b", true) == "\x1b[200~a[201~b\x1b[201~", "a paste cannot end itself");
        check(mouse(0, true, false, none, 4, 2, true) == "\x1b[<0;5;3M" && mouse(0, false, false, none, 4, 2, true) == "\x1b[<0;5;3m", "mouse press and release");
        check(mouse(64, true, false, Qt::ControlModifier, 0, 0, true) == "\x1b[<80;1;1M", "the wheel with Ctrl");
        check(mouse(0, true, true, none, 0, 0, true) == "\x1b[<32;1;1M", "a drag");
        check(mouse(2, true, false, none, 1, 1, false) == "\x1b[M\"\"\"" && mouse(2, false, false, none, 1, 1, false) == "\x1b[M#\"\"", "the old form");
    }

    // --- what a program must not be able to do, and what real redraws need
    {
        check(toTerminalKeys::pasted(QString::fromUtf8("a\xc2\x9b" "31mX\x07" "b\tc\rd\x7f"), true) == "\x1b[200~a31mXb\tc\rd\x1b[201~", "a paste holds no control but tab and line end");

        // any number of kinds of unknown sequences, and one of any length
        Screen many(20, 3);
        many.feed("\x1b[" + QByteArray(100000, ' ') + "m\x1b" + QByteArray(100000, '#') + "8ok");
        for (int number = 1000; number < 3000; number++)
            many.feed("\x1b]" + QByteArray::number(number) + ";x\x07");
        int longest = 0;
        for (auto kind = many.unknown().cbegin(); kind != many.unknown().cend(); ++kind)
            longest = qMax(longest, int(kind.key().size()));
        check(many.unknown().size() <= 201 && longest <= 40 && many.unknown().value("CSI, too long") == 1 && many.unknown().value("ESC, too long") == 1
              && shown(many) == "ok", "what is not read is counted in a table that stays small",
              QString("%1 kinds, longest %2: %3").arg(many.unknown().size()).arg(longest).arg(shown(many)));

        // a cell with a joined character, written again and again
        Screen joined(10, 3);
        for (int round = 0; round < 70000; round++)
            joined.feed("\x1b[1;1He\xcc\x81\x1b[2;3Hx\xef\xb8\x8f");
        check(joined.line(joined.history()).more.size() <= 10 && joined.line(joined.history() + 1).more.size() <= 10
              && shown(joined) == QString::fromUtf8("e\xcc\x81\n  x\xef\xb8\x8f"), "joined characters of cells written over are let go",
              QString("%1 and %2 kept: %3").arg(joined.line(joined.history()).more.size()).arg(joined.line(joined.history() + 1).more.size()).arg(shown(joined)));

        // insertion beside and inside a wide character
        Screen whole(10, 2);
        whole.feed("a\xe4\xb8\xad" "b\x1b[2G\x1b[@");
        check(shown(whole) == QString::fromUtf8("a \xe4\xb8\xad" "b") && (cellAt(whole, 0, 2).attributes & Screen::Wide) && (cellAt(whole, 0, 3).attributes & Screen::WideTail),
              "a wide character moved whole by an insertion stays whole", shown(whole));
        Screen cut(10, 2);
        cut.feed("a\xe4\xb8\xad" "b\x1b[3G\x1b[@");
        bool halves = false;
        for (int column = 0; column < 10; column++)
            halves = halves || (cellAt(cut, 0, column).attributes & (Screen::Wide | Screen::WideTail));
        check(shown(cut) == "a   b" && !halves, "one cut in two by an insertion leaves no half", shown(cut));
        Screen typedIn(10, 2);
        typedIn.feed("a\xe4\xb8\xad" "b\x1b[2G\x1b[4hx");
        check(shown(typedIn) == QString::fromUtf8("ax\xe4\xb8\xad" "b"), "insert mode moves a wide character whole", shown(typedIn));

        // a line that ran on, redrawn shorter
        Screen redrawn(10, 3);
        redrawn.feed("1234567890x\x1b[Hshort\x1b[K");
        check(redrawn.text(redrawn.history(), 0, redrawn.history() + 1, 10) == "short\nx", "a line erased to its end no longer runs on into the next",
              redrawn.text(redrawn.history(), 0, redrawn.history() + 1, 10));
        Screen rewritten(10, 3);
        rewritten.feed("1234567890x\x1b[H\x1b[?7lABCDEFGHIJ\x1b[?7h");
        check(rewritten.text(rewritten.history(), 0, rewritten.history() + 1, 10) == "ABCDEFGHIJ\nx", "nor one written anew to its last column",
              rewritten.text(rewritten.history(), 0, rewritten.history() + 1, 10));

        // repeats and tab moves of any count do not hold the caller
        Screen busy(80, 24);
        QByteArray much;
        for (int round = 0; round < 20000; round++)
            much += "a\x1b[99999b\x1b[99999I\x1b[99999Z";
        QElapsedTimer took;
        took.start();
        busy.feed(much);
        check(took.elapsed() < 1500, "repeats of any count are bounded by the screen", QString::number(took.elapsed()));

        // more parameters than are kept
        Screen styled(10, 2);
        QByteArray zeros;
        for (int count = 0; count < 31; count++)
            zeros += "0;";
        styled.feed("\x1b[" + zeros + "1;4mX");
        check((cellAt(styled, 0, 0).attributes & Screen::Bold) && !(cellAt(styled, 0, 0).attributes & Screen::Underline), "parameters past the last kept are left out",
              QString::number(cellAt(styled, 0, 0).attributes, 16));

        // a control written in more bytes than it needs is no control
        check(after("\xe0\x80\x9b[31mX\xf0\x80\x80\x9bY") == QString::fromUtf8("\xef\xbf\xbd[31mX\xef\xbf\xbdY"), "an overlong character is not read", after("\xe0\x80\x9b[31mX\xf0\x80\x80\x9bY"));

        // the cursor restored into a region that has changed
        Screen region(20, 12);
        region.feed("\x1b[5;8r\x1b[?6h\x1b" "7\x1b[9;10r\x1b" "8\x1b[6n");
        const QByteArray told = region.takeAnswers();
        check(told == "\x1b[1;1R", "a restored cursor is inside the scroll region it reports against", QString::fromLatin1(told.toPercentEncoding()));
    }

    // --- recordings of real programs
    if (argc > 1)
    {
        const QDir folder(QString::fromLocal8Bit(argv[1]));
        const QStringList recordings = folder.entryList({ "*.rec" }, QDir::Files, QDir::Name);
        check(!recordings.isEmpty(), "there are recordings", folder.path());
        for (const QString &recording : recordings)
        {
            Screen screen(80, 24);
            check(play(folder.filePath(recording), screen), "a recording is read", recording);
            expect(recording, folder.filePath(QString(recording).replace(".rec", ".expect")), screen);
        }
    }

    if (failed)
        printf("%d of %d checks failed\n", failed, checks);
    else
        printf("all %d checks passed\n", checks);
    return failed ? 1 : 0;
}
