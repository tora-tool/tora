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

// Keep the Assistant available while a question is open.
//
// exec() waits like QDialog::exec(), but a filter restricts input and close
// events to the question, StaysUsable widgets and their popups. This lets users
// consult the Assistant before answering.
//
// Only the innermost question accepts answers. Native Qt modality still applies
// to QDialog::exec().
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
