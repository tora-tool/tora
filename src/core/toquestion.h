// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/tora_export.h"

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtWidgets/QMessageBox>

class QDialog;
class QWidget;

// A question of TOra's that leaves the Assistant usable.
//
// A modal dialog takes the keyboard and the mouse from every other window
// of the program, the Assistant's chat with it: the user could not tell the
// assistant what the question on the screen says, nor ask it what to
// answer. A question run through here is shown as an ordinary window, and
// TOra itself keeps the input away from everything but
//  - the question (and what it opens: a menu, a list that drops down), and
//  - the widgets that carry the property toQuestion::StaysUsable (the
//    Assistant's panel), with what they open.
// Keys, clicks, the wheel, shortcuts, drops and a window's close button are
// held back for all else, as a modal dialog holds them back; nothing is
// grayed. The caller waits in exec() as it does in QDialog::exec().
//
// Questions nest: the one opened last is the one that can be answered. A
// modal dialog opened meanwhile (QDialog::exec) is modal as ever.
namespace toQuestion
{
    /** The name of the property (true) of a widget that stays usable. */
    TORA_EXPORT extern const char *const StaysUsable;

    /** Show the dialog and wait until it is done; its result code. */
    TORA_EXPORT int exec(QDialog *dialog);

    /** A message box run so; the button that was pressed. */
    TORA_EXPORT QMessageBox::StandardButton ask(QWidget *parent, QMessageBox::Icon icon, const QString &title, const QString &text,
            QMessageBox::StandardButtons buttons, QMessageBox::StandardButton defaultButton = QMessageBox::NoButton);

    /** The question that can be answered now: the one opened last through
     *  here, else Qt's active modal widget. Null: none is open. */
    TORA_EXPORT QWidget *open();

    /** A question opened through here is waiting. */
    TORA_EXPORT bool waiting();

    /** For a window that is no question but stands for work that must not
     *  be disturbed (Run Script's progress): while one of these lives, the
     *  input is kept to that window and the widgets that stay usable. */
    class TORA_EXPORT Hold
    {
        public:
            explicit Hold(QWidget *window);
            ~Hold();
            Hold(const Hold &) = delete;
            Hold &operator=(const Hold &) = delete;
        private:
            QPointer<QWidget> m_window;
    };
}
