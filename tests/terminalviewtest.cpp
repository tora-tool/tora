// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
// Tests of the terminal's view (widgets/toterminalview) without a program:
// what it sends for keys, the mouse and pasted text, what it selects and
// copies, and that it paints. Runs off screen.

#include "widgets/toterminalview.h"

#include <QtGui/QClipboard>
#include <QtGui/QImage>
#include <QtGui/QKeyEvent>
#include <QtGui/QMouseEvent>
#include <QtGui/QWheelEvent>
#include <QtWidgets/QApplication>
#include <QtWidgets/QScrollBar>
#include <cstdio>
#include <random>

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

static QString readable(const QByteArray &bytes)
{
    QString result;
    for (const char one : bytes)
        result += uchar(one) < 0x20 || uchar(one) > 0x7e ? QString("\\x%1").arg(uchar(one), 2, 16, QChar('0')) : QString(QChar(one));
    return result;
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    toTerminalView view;
    QByteArray sent;
    QList<QSize> sizes;
    QObject::connect(&view, &toTerminalView::typed, &view, [&](const QByteArray &bytes)
    {
        sent += bytes;
    });
    QObject::connect(&view, &toTerminalView::sized, &view, [&](int columns, int rows)
    {
        sizes << QSize(columns, rows);
    });
    view.resize(640, 320);
    view.show();
    app.processEvents();
    view.setFocus();
    app.processEvents();
    const auto taken = [&]()
    {
        const QByteArray result = sent;
        sent.clear();
        return result;
    };

    check(!sizes.isEmpty() && view.columns() > 20 && view.rows() > 5 && sizes.last() == QSize(view.columns(), view.rows()), "laid out, it tells its size");
    // the cursor, a block while the view has the keyboard, in the eleventh
    // cell (no letters: an off-screen run may have no font to draw them)
    view.feed("\x1b[1;11H");
    QImage picture = view.viewport()->grab().toImage();
    int right = 0, bottom = 0;
    const QRgb ground = picture.pixel(picture.width() - 3, picture.height() - 3);
    for (int y = 0; y < picture.height(); y++)
        for (int x = 0; x < picture.width(); x++)
            if (picture.pixel(x, y) != ground)
            {
                right = qMax(right, x);
                bottom = qMax(bottom, y);
            }
    check(right > 20 && bottom > 5, "what is fed is painted");
    const int cellWidth = view.cellSize().width(), cellHeight = view.cellSize().height(), margin = toTerminalView::margin();
    check(cellWidth >= 4 && qAbs(cellWidth * 11 + margin - (right + 1)) <= 1, "the cursor stands on the grid", QString("%1 %2").arg(right).arg(cellWidth));
    const auto at = [&](int column, int row)
    {
        return QPointF(margin + column * cellWidth + cellWidth / 2.0, margin + row * cellHeight + cellHeight / 2.0);
    };
    const auto mouse = [&](QEvent::Type type, const QPointF &where, Qt::MouseButton button, Qt::KeyboardModifiers modifiers = {})
    {
        QMouseEvent event(type, where, view.viewport()->mapToGlobal(where), button, type == QEvent::MouseButtonRelease ? Qt::NoButton : button, modifiers);
        QApplication::sendEvent(view.viewport(), &event);
    };
    const auto key = [&](int code, Qt::KeyboardModifiers modifiers, const QString &text = QString())
    {
        QKeyEvent event(QEvent::KeyPress, code, modifiers, text);
        QApplication::sendEvent(&view, &event);
    };

    // --- keys
    taken();
    key(Qt::Key_A, {}, "a");
    key(Qt::Key_Up, {});
    key(Qt::Key_Tab, {}, "\t");
    key(Qt::Key_Backtab, Qt::ShiftModifier);
    key(Qt::Key_C, Qt::ControlModifier, "\x03");
    check(taken() == "a\x1b[A\t\x1b[Z\x03", "keys go to the program, Tab and Ctrl+C too", readable(sent));
    view.feed("\x1b[?1h");
    key(Qt::Key_Up, {});
    check(taken() == "\x1bOA", "the arrow keys the program asked for");
    view.feed("\x1b[?1l\x1b[6n");
    check(taken() == "\x1b[1;11R", "the screen's answers go to the program", readable(sent));
    {
        QKeyEvent event(QEvent::ShortcutOverride, Qt::Key_S, Qt::ControlModifier);
        event.ignore();
        QApplication::sendEvent(&view, &event);
        check(event.isAccepted(), "no shortcut of the window takes a key away");
    }
    {
        QInputMethodEvent event;
        event.setCommitString(QString::fromUtf8("漢"));
        QApplication::sendEvent(&view, &event);
        check(taken() == QByteArray("\xe6\xbc\xa2"), "composed text is sent when it is committed");
    }

    // --- selecting and copying
    view.feed("\x1b[2J\x1b[Hfirst line here\r\nsecond line\r\n");
    QGuiApplication::clipboard()->setText("old");
    mouse(QEvent::MouseButtonPress, at(6, 0), Qt::LeftButton);
    check(!view.hasSelection(), "a click alone selects nothing");
    mouse(QEvent::MouseMove, at(2, 1), Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, at(2, 1), Qt::LeftButton);
    check(view.selectedText() == "line here\nsec", "a drag selects across lines", view.selectedText());
    key(Qt::Key_C, Qt::ControlModifier | Qt::ShiftModifier);
    check(QGuiApplication::clipboard()->text() == "line here\nsec" && taken().isEmpty(), "Ctrl+Shift+C copies and sends nothing", QGuiApplication::clipboard()->text());
    mouse(QEvent::MouseButtonPress, at(8, 1), Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, at(8, 1), Qt::LeftButton);
    mouse(QEvent::MouseButtonDblClick, at(8, 1), Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, at(8, 1), Qt::LeftButton);
    check(view.selectedText() == "line", "a double click takes the word", view.selectedText());
    mouse(QEvent::MouseButtonDblClick, at(8, 1), Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, at(8, 1), Qt::LeftButton);
    check(view.selectedText() == "second line", "the next takes the line", view.selectedText());
    view.copyAll();
    check(QGuiApplication::clipboard()->text() == "first line here\nsecond line", "copy all that is on the screen", QGuiApplication::clipboard()->text());

    // --- pasting
    QGuiApplication::clipboard()->setText("one\r\ntwo");
    key(Qt::Key_V, Qt::ControlModifier | Qt::ShiftModifier);
    check(taken() == "one\rtwo", "Ctrl+Shift+V pastes", readable(sent));
    view.feed("\x1b[?2004h");
    key(Qt::Key_Insert, Qt::ShiftModifier);
    check(taken() == "\x1b[200~one\rtwo\x1b[201~", "marked as pasted where the program asked", readable(sent));
    view.feed("\x1b[?2004l");

    // --- the history and the scroll bar
    for (int line = 0; line < 100; line++)
        view.feed("line " + QByteArray::number(line) + "\r\n");
    QScrollBar *bar = view.verticalScrollBar();
    check(bar->maximum() == view.screen().history() && bar->value() == bar->maximum() && bar->maximum() > 50, "output is followed", QString::number(bar->maximum()));
    {
        QWheelEvent wheel(at(3, 3), view.viewport()->mapToGlobal(at(3, 3)), QPoint(), QPoint(0, 240), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(view.viewport(), &wheel);
    }
    const int scrolled = bar->value();
    check(scrolled == bar->maximum() - 6, "the wheel scrolls back", QString::number(bar->maximum() - scrolled));
    view.feed("more\r\n");
    check(bar->value() == scrolled, "scrolled back, new output does not move the text");
    key(Qt::Key_PageUp, Qt::ShiftModifier);
    check(bar->value() < scrolled && taken().isEmpty(), "Shift+PageUp scrolls and sends nothing");
    key(Qt::Key_X, {}, "x");
    check(bar->value() == bar->maximum() && taken() == "x", "typing goes back to the end");

    // --- a program that takes the mouse
    view.feed("\x1b[?1002h\x1b[?1006h");
    mouse(QEvent::MouseButtonPress, at(4, 2), Qt::LeftButton);
    mouse(QEvent::MouseMove, at(5, 2), Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, at(5, 2), Qt::LeftButton);
    check(taken() == "\x1b[<0;5;3M\x1b[<32;6;3M\x1b[<0;6;3m", "press, drag and release are reported", readable(sent));
    {
        QWheelEvent wheel(at(3, 3), view.viewport()->mapToGlobal(at(3, 3)), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(view.viewport(), &wheel);
        check(taken() == "\x1b[<65;4;4M", "and the wheel", readable(sent));
    }
    mouse(QEvent::MouseButtonPress, at(0, view.rows() - 2), Qt::LeftButton, Qt::ShiftModifier);
    mouse(QEvent::MouseMove, at(3, view.rows() - 2), Qt::LeftButton, Qt::ShiftModifier);
    mouse(QEvent::MouseButtonRelease, at(3, view.rows() - 2), Qt::LeftButton, Qt::ShiftModifier);
    check(taken().isEmpty() && view.selectedText() == "more", "with Shift the mouse selects all the same", view.selectedText() + readable(sent));
    view.feed("\x1b[?1002l\x1b[?1006l");

    // --- a full-screen program: no history to scroll, the wheel is arrow keys
    view.feed("\x1b[?1049h");
    {
        QWheelEvent wheel(at(3, 3), view.viewport()->mapToGlobal(at(3, 3)), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(view.viewport(), &wheel);
        check(taken() == "\x1b[A\x1b[A\x1b[A" && bar->maximum() == 0, "on the alternate screen", readable(sent));
    }
    view.feed("\x1b[?1049l");
    check(bar->maximum() == view.screen().history(), "and the history is back after it");

    // --- focus and size
    view.feed("\x1b[?1004h");
    view.clearFocus();
    app.processEvents();
    view.setFocus();
    app.processEvents();
    check(taken() == "\x1b[O\x1b[I", "focus is reported where asked", readable(sent));
    sizes.clear();
    view.resize(400, 200);
    app.processEvents();
    check(sizes.size() == 1 && sizes.last() == QSize(view.columns(), view.rows()) && view.screen().columns() == view.columns(), "another size is told once");
    view.setDark(false);
    picture = view.viewport()->grab().toImage();
    check(picture.pixel(picture.width() - 3, 3) == QColor(Qt::white).rgb(), "the light ground");
    view.feed("\x1b]11;?\x07");
    check(taken().startsWith("\x1b]11;rgb:ffff/ffff/ffff"), "and the program is told of it", readable(sent));

    // --- anything a program may send, with the view drawn, sized, scrolled
    // and selected in between: no check but that it holds (run it under a
    // sanitizer). TORA_TERMINAL_ROUNDS sets how long; the seed is fixed.
    {
        std::mt19937 random(20261222);
        const auto upTo = [&](int most) { return int(random() % uint(most)); };
        const auto piece = [&]()
        {
            QByteArray made;
            static const char *const wide[] = { "\xe4\xb8\xad", "\xf0\x9f\x98\x80", "\xcc\x81", "\xef\xb8\x8f", "\xe2\x80\x8d", "\xe2\x94\x80", "\xe2\x96\x88", "\xe2\x95\xad" };
            static const char finals[] = "@ABCDEFGHIJKLMPSTXZ`abcdefghlmnpqrstu";
            switch (upTo(10))
            {
                case 0: case 1:
                    for (int count = upTo(60); count > 0; count--)
                        made += char(0x20 + upTo(95));
                    break;
                case 2:
                    for (int count = upTo(20); count > 0; count--)
                        made += wide[upTo(8)];
                    break;
                case 3:
                    made += "\r\n";
                    break;
                case 4: case 5: case 6:
                    made = "\x1b[";
                    if (upTo(4) == 0)
                        made += "?>"[upTo(2)];
                    for (int count = upTo(5); count > 0; count--)
                        made += QByteArray::number(upTo(upTo(4) ? 60 : 100000)) + (upTo(6) ? ';' : ':');
                    made += QByteArray::number(upTo(120));
                    made += finals[upTo(int(sizeof finals) - 1)];
                    break;
                case 7:
                {
                    static const int modes[] = { 1, 6, 7, 25, 47, 1049, 1000, 1002, 1003, 1004, 1006, 2004, 2026, 4 };
                    made = "\x1b[" + QByteArray(upTo(5) ? "?" : "") + QByteArray::number(modes[upTo(14)]) + (upTo(2) ? 'h' : 'l');
                    break;
                }
                case 8:
                    made = "\x1b[" + QByteArray::number(30 + upTo(78)) + ";" + QByteArray::number(upTo(9)) + "m";
                    break;
                default:
                    for (int count = upTo(12); count > 0; count--)
                        made += char(upTo(256));
                    break;
            }
            return made;
        };
        const auto mouse = [&](QEvent::Type type, Qt::MouseButton button, Qt::KeyboardModifiers modifiers)
        {
            const QPointF at(upTo(view.viewport()->width() + 40) - 20, upTo(view.viewport()->height() + 40) - 20);
            QMouseEvent event(type, at, view.viewport()->mapToGlobal(at), button, type == QEvent::MouseButtonRelease ? Qt::NoButton : button, modifiers);
            QApplication::sendEvent(view.viewport(), &event);
        };
        bool ok = false;
        int rounds = qEnvironmentVariableIntValue("TORA_TERMINAL_ROUNDS", &ok);
        if (!ok)
            rounds = 400;
        qint64 painted = 0;
        for (int round = 0; round < rounds; round++)
        {
            QByteArray stream;
            for (int count = 1 + upTo(30); count > 0; count--)
                stream += piece();
            // in pieces, as a pipe delivers them
            for (int at = 0; at < stream.size();)
            {
                const int size = 1 + upTo(200);
                view.feed(stream.mid(at, size));
                at += size;
            }
            switch (upTo(8))
            {
                case 0:
                    view.resize(40 + upTo(900), 20 + upTo(500));
                    break;
                case 1:
                    view.verticalScrollBar()->setValue(upTo(view.verticalScrollBar()->maximum() + 1));
                    break;
                case 2:
                    mouse(QEvent::MouseButtonPress, Qt::LeftButton, upTo(2) ? Qt::ShiftModifier : Qt::NoModifier);
                    mouse(QEvent::MouseMove, Qt::LeftButton, Qt::ShiftModifier);
                    mouse(QEvent::MouseButtonRelease, Qt::LeftButton, Qt::ShiftModifier);
                    view.copy();
                    break;
                case 3:
                    mouse(QEvent::MouseButtonDblClick, Qt::LeftButton, Qt::ShiftModifier);
                    mouse(QEvent::MouseButtonRelease, Qt::LeftButton, Qt::ShiftModifier);
                    break;
                case 4:
                    view.setDark(upTo(2) == 0);
                    view.copyAll();
                    break;
                default:
                    break;
            }
            QApplication::processEvents();
            const QImage image = view.grab().toImage();
            painted += image.width() * image.height();
            sent.clear();
        }
        check(painted > 0 || rounds == 0, "the view draws whatever a program sends", QString::number(painted));
    }

    if (failed)
        printf("%d of %d checks failed\n", failed, checks);
    else
        printf("all %d checks passed\n", checks);
    return failed ? 1 : 0;
}
