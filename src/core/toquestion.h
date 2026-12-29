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

class QAbstractButton;
class QDialog;
class QEvent;
class QWidget;

// Keep the Assistant available while a question is open.
//
// exec() waits like QDialog::exec(), but a filter restricts input and close
// events to the question, StaysUsable widgets and their popups. This lets users
// consult the Assistant before answering.
//
// Only the innermost question accepts answers. Native Qt modality still applies
// to QDialog::exec().
//
// A question can come up while the user types. So a message box that the
// user's own key or click did not raise, however it is shown, comes up
// without the keyboard and takes no key and no click until a second after it
// appeared and a second after the last key typed. Its buttons that act (all
// but those that leave things as they are) are reached by a click or by their
// own key with Alt, never by Tab and Space or by Return. A window with fields
// that is asked through exec() is held to the same when nobody called for it.
//
// A question the user raised takes nothing for half a second and keeps its
// keys; a button of it that destroys something (destroys()) is held to the
// strict rule all the same. While a question takes nothing its buttons are dim.
namespace toQuestion
{
    /** How long after the last key a question takes nothing, in milliseconds. */
    TORA_EXPORT extern const int QuietTime;

    /** The name of the property (true) of a widget that stays usable. */
    TORA_EXPORT extern const char *const StaysUsable;

    /** Show the dialog and wait until it is done; its result code. */
    TORA_EXPORT int exec(QDialog *dialog);

    /** What saying yes does: Destroys when something is then gone for good
     *  (dropped, truncated, deleted, rolled back, a session ended, text
     *  discarded, a file written over). */
    enum Kind { Plain, Destroys };

    /** A message box run so; the button that was pressed. */
    TORA_EXPORT QMessageBox::StandardButton ask(QWidget *parent, QMessageBox::Icon icon, const QString &title, const QString &text,
            QMessageBox::StandardButtons buttons, QMessageBox::StandardButton defaultButton = QMessageBox::NoButton,
            Kind kind = Plain);

    /** This button of a question destroys something for good. Call before
     *  the question is shown. */
    TORA_EXPORT void destroys(QAbstractButton *button);

    /** This button of a window with fields, which is in no button box,
     *  leaves things as they are (its Cancel). */
    TORA_EXPORT void leaves(QAbstractButton *button);

    /** Around the handling of one event, in the application's notify(): by
     *  these a question knows whether the user's own key or click raised it. */
    class TORA_EXPORT Dispatch
    {
        public:
            explicit Dispatch(const QEvent *event);
            ~Dispatch();
            Dispatch(const Dispatch &) = delete;
            Dispatch &operator=(const Dispatch &) = delete;
        private:
            bool m_counted;
    };

    /** The user's own key or click that what is being handled now comes
     *  straight from: a question raised now would be the user's. 0: none. */
    TORA_EXPORT int userAct();

    /** For work that the user's key or click started and that had to wait
     *  for something read beside the interface: made with what userAct()
     *  said when the work was put off, around the work when it goes on.
     *  While one of these lives, what is raised is the user's as it would
     *  have been without the wait. A key or a click since then means that
     *  the user has gone on to something else: then it is nobody's. */
    class TORA_EXPORT Resumed
    {
        public:
            explicit Resumed(int act);
            ~Resumed();
            Resumed(const Resumed &) = delete;
            Resumed &operator=(const Resumed &) = delete;
        private:
            bool m_counted;
    };

    /** For the application's notify(), before the event goes on: true when
     *  it is a click on a question that takes nothing yet. It is dropped
     *  here, ahead of Qt, which gives the keyboard focus to the widget under
     *  a click before any filter sees it: a later Return would press the
     *  button the dropped click was on. */
    TORA_EXPORT bool tooSoon(QObject *receiver, QEvent *event);

    /** A dialog that is no message box and comes up without the user having
     *  called for it: it is treated as a question, as described above. Call
     *  before it is shown. */
    TORA_EXPORT void unbidden(QDialog *dialog);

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

/** The user's typing, known in one place: the last key pressed and the
 *  widget it was pressed in. Whatever TOra does by itself on the screen (a
 *  question, a tool of the assistant) asks here first. A key that a question
 *  dropped counts: the user typed it. */
namespace toTyping
{
    /** A key was pressed within the last @p within milliseconds. */
    TORA_EXPORT bool lately(int within = toQuestion::QuietTime);

    /** The widget the last key was pressed in. Null: none, or it is gone. */
    TORA_EXPORT QWidget *where();

    /** The user is in @p area: the last key was pressed in it or in a widget
     *  of it, and the keyboard is still there. */
    TORA_EXPORT bool in(const QWidget *area);
}
