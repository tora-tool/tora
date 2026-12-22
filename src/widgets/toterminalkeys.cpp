// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "widgets/toterminalkeys.h"

namespace
{
    // xterm's number for the modifiers held, 1 for none
    int held(Qt::KeyboardModifiers modifiers)
    {
        return 1 + (modifiers & Qt::ShiftModifier ? 1 : 0) + (modifiers & Qt::AltModifier ? 2 : 0) + (modifiers & Qt::ControlModifier ? 4 : 0);
    }

    // ESC [ 1 ; m X with modifiers, else ESC [ X, or ESC O X where the program asked
    QByteArray lettered(char final, Qt::KeyboardModifiers modifiers, bool application)
    {
        const int with = held(modifiers);
        if (with > 1)
            return "\x1b[1;" + QByteArray::number(with) + final;
        return QByteArray(application ? "\x1bO" : "\x1b[") + final;
    }

    QByteArray numbered(int number, Qt::KeyboardModifiers modifiers)
    {
        const int with = held(modifiers);
        if (with > 1)
            return "\x1b[" + QByteArray::number(number) + ";" + QByteArray::number(with) + "~";
        return "\x1b[" + QByteArray::number(number) + "~";
    }
}

QByteArray toTerminalKeys::key(int key, Qt::KeyboardModifiers modifiers, const QString &text, bool applicationCursor)
{
    modifiers &= Qt::ShiftModifier | Qt::AltModifier | Qt::ControlModifier;
    const bool control = modifiers & Qt::ControlModifier;
    const bool alt = modifiers & Qt::AltModifier;
    const QByteArray prefix = alt ? QByteArray("\x1b") : QByteArray();

    switch (key)
    {
        case Qt::Key_Up:
            return lettered('A', modifiers, applicationCursor);
        case Qt::Key_Down:
            return lettered('B', modifiers, applicationCursor);
        case Qt::Key_Right:
            return lettered('C', modifiers, applicationCursor);
        case Qt::Key_Left:
            return lettered('D', modifiers, applicationCursor);
        case Qt::Key_Home:
            return lettered('H', modifiers, applicationCursor);
        case Qt::Key_End:
            return lettered('F', modifiers, applicationCursor);
        case Qt::Key_Insert:
            return numbered(2, modifiers);
        case Qt::Key_Delete:
            return numbered(3, modifiers);
        case Qt::Key_PageUp:
            return numbered(5, modifiers);
        case Qt::Key_PageDown:
            return numbered(6, modifiers);
        case Qt::Key_F1:
        case Qt::Key_F2:
        case Qt::Key_F3:
        case Qt::Key_F4:
            return lettered(char('P' + (key - Qt::Key_F1)), modifiers, true);
        case Qt::Key_F5:
            return numbered(15, modifiers);
        case Qt::Key_F6:
        case Qt::Key_F7:
        case Qt::Key_F8:
            return numbered(17 + (key - Qt::Key_F6), modifiers);
        case Qt::Key_F9:
        case Qt::Key_F10:
            return numbered(20 + (key - Qt::Key_F9), modifiers);
        case Qt::Key_F11:
        case Qt::Key_F12:
            return numbered(23 + (key - Qt::Key_F11), modifiers);
        case Qt::Key_Return:
        case Qt::Key_Enter:
            // Shift+Return as Alt+Return: programs that take several lines
            // read that as "a new line, do not send yet"
            return (modifiers & Qt::ShiftModifier) ? QByteArray("\x1b\r") : prefix + "\r";
        case Qt::Key_Backspace:
            return prefix + (control ? "\x08" : "\x7f");
        case Qt::Key_Tab:
            return (modifiers & Qt::ShiftModifier) ? QByteArray("\x1b[Z") : prefix + "\t";
        case Qt::Key_Backtab:
            return "\x1b[Z";
        case Qt::Key_Escape:
            return prefix + "\x1b";
        default:
            break;
    }

    // AltGr arrives as Ctrl+Alt with the character it types
    const bool typed = !text.isEmpty() && text.at(0).unicode() >= 0x20 && text.at(0).unicode() != 0x7f;
    if (control && !(alt && typed))
    {
        if (key >= Qt::Key_A && key <= Qt::Key_Z)
            return prefix + char(key - Qt::Key_A + 1);
        switch (key)
        {
            case Qt::Key_Space:
            case Qt::Key_At:
            case Qt::Key_2:
                return prefix + QByteArray(1, '\0');
            case Qt::Key_BracketLeft:
            case Qt::Key_3:
                return prefix + "\x1b";
            case Qt::Key_Backslash:
            case Qt::Key_4:
                return prefix + "\x1c";
            case Qt::Key_BracketRight:
            case Qt::Key_5:
                return prefix + "\x1d";
            case Qt::Key_AsciiCircum:
            case Qt::Key_6:
                return prefix + "\x1e";
            case Qt::Key_Underscore:
            case Qt::Key_Minus:
            case Qt::Key_Slash:
            case Qt::Key_7:
                return prefix + "\x1f";
            case Qt::Key_Question:
            case Qt::Key_8:
                return prefix + "\x7f";
            default:
                break;
        }
        // a control character the system made of the key already
        if (!text.isEmpty() && text.at(0).unicode() < 0x20)
            return prefix + text.toUtf8();
        return QByteArray();
    }
    if (text.isEmpty())
        return QByteArray();
    return (alt && !control ? prefix : QByteArray()) + text.toUtf8();
}

QByteArray toTerminalKeys::pasted(const QString &text, bool bracketed)
{
    QString sent = text;
    sent.replace("\r\n", "\r");
    sent.replace('\n', '\r');
    if (!bracketed)
        return sent.toUtf8();
    // Text that holds the end mark itself must not end the paste early, and
    // no other control may reach the program as if typed: of the controls
    // only tab and the line end stay (U+009B is the 8-bit form of ESC [).
    QString clean;
    clean.reserve(sent.size());
    for (const QChar one : std::as_const(sent))
    {
        const ushort code = one.unicode();
        const bool control = code < 0x20 || code == 0x7f || (code >= 0x80 && code <= 0x9f);
        if (!control || code == '\t' || code == '\r')
            clean += one;
    }
    sent = clean;
    return "\x1b[200~" + sent.toUtf8() + "\x1b[201~";
}

QByteArray toTerminalKeys::mouse(int button, bool pressed, bool moved, Qt::KeyboardModifiers modifiers, int column, int row, bool sgr)
{
    int code = button + (moved ? 32 : 0) + (modifiers & Qt::ShiftModifier ? 4 : 0) + (modifiers & Qt::AltModifier ? 8 : 0)
               + (modifiers & Qt::ControlModifier ? 16 : 0);
    if (sgr)
        return "\x1b[<" + QByteArray::number(code) + ";" + QByteArray::number(column + 1) + ";" + QByteArray::number(row + 1) + (pressed ? "M" : "m");
    // the old form: no button named at release, and no place past 223
    if (!pressed)
        code = (code & ~3) | 3;
    if (column > 222 || row > 222)
        return QByteArray();
    QByteArray result("\x1b[M");
    result += char(32 + code);
    result += char(32 + column + 1);
    result += char(32 + row + 1);
    return result;
}
