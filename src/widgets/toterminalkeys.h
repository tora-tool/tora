// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QString>
#include <QtCore/Qt>

/** What a terminal sends to its program for keys, the mouse and pasted text:
 * the sequences of xterm, which the pseudo console of Windows reads. */
namespace toTerminalKeys
{
    /** A key. @param text what the key types, as the key event has it
     * @param applicationCursor the program asked for the other arrow keys
     * @return nothing for a key that sends nothing by itself (Shift, ...) */
    QByteArray key(int key, Qt::KeyboardModifiers modifiers, const QString &text, bool applicationCursor);

    /** Text from the clipboard: line ends as the Return key sends them, and
     * marked as pasted where the program asked for that. */
    QByteArray pasted(const QString &text, bool bracketed);

    /** A mouse event for a program that asked for them.
     * @param button 0 left, 1 middle, 2 right, 3 none (moved), 64 wheel up, 65 wheel down
     * @param column, row from 0 */
    QByteArray mouse(int button, bool pressed, bool moved, Qt::KeyboardModifiers modifiers, int column, int row, bool sgr);
}
