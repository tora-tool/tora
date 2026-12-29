// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "main/tosmoketest.h"
#include "core/toquestion.h"
#include "core/utils.h"
#include "core/toconfiguration.h"
#include "core/totool.h"
#include "core/toconnectionlife.h"
#include "widgets/toworkspace.h"
#include "tools/toworksheet.h"
#include "editor/toworksheettext.h"
#include "core/toeditorconfiguration.h"
#include "shortcuteditor/shortcuteditordialog.h"
#include "shortcuteditor/shortcutmodel.h"

#include <QtCore/QScopedValueRollback>
#include <QtCore/QTimer>
#include <QtGui/QWindow>
#include <QtWidgets/QApplication>
#include <QtWidgets/QDialog>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QTableView>
#include <QtWidgets/QVBoxLayout>

#include <functional>

// Keys and the mouse as the window system delivers them (what QTest's functions call), declared as Qt's own test headers declare them
Q_GUI_EXPORT void qt_handleMouseEvent(QWindow *window, const QPointF &local, const QPointF &global, Qt::MouseButtons state, Qt::MouseButton button,
                                      QEvent::Type type, Qt::KeyboardModifiers mods, int timestamp);
Q_GUI_EXPORT void qt_handleKeyEvent(QWindow *window, QEvent::Type type, int key, Qt::KeyboardModifiers modifiers, const QString &text, bool autorepeat,
                                    ushort count);

namespace
{
    // A key to a window, as when the window manager has given it the keyboard.
    void key(QWidget *window, int code, const QString &text = QString(), Qt::KeyboardModifiers held = Qt::NoModifier)
    {
        QWindow *native = window && window->isVisible() ? window->window()->windowHandle() : nullptr;
        if (!native)
            return;
        // (a window system sends keys to the window that has the keyboard, and
        // Qt looks for a key's shortcut in that one)
        if (!window->window()->isActiveWindow())
        {
            window->window()->activateWindow();
            QApplication::processEvents();
        }
        qt_handleKeyEvent(native, QEvent::KeyPress, code, held, text, false, 1);
        qt_handleKeyEvent(native, QEvent::KeyRelease, code, held, text, false, 1);
        // The key held with it is let go as well. Qt takes the keyboard's
        // state from the last key event, and a window that opened inside
        // the press has had keys of its own before the release above.
        if (held != Qt::NoModifier)
            qt_handleKeyEvent(native, QEvent::KeyRelease, held & Qt::ControlModifier ? Qt::Key_Control : held & Qt::AltModifier ? Qt::Key_Alt : Qt::Key_Shift,
                              Qt::NoModifier, QString(), false, 1);
    }

    void click(QWidget *on)
    {
        static int stamp = 900000;
        QWindow *native = on && on->isVisible() ? on->window()->windowHandle() : nullptr;
        if (!native)
            return;
        const QPoint at = on->rect().center();
        const QPoint local = on->mapTo(on->window(), at), global = on->mapToGlobal(at);
        stamp += 1000;
        qt_handleMouseEvent(native, local, global, Qt::LeftButton, Qt::LeftButton, QEvent::MouseButtonPress, Qt::NoModifier, stamp);
        stamp += 50;
        qt_handleMouseEvent(native, local, global, Qt::NoButton, Qt::LeftButton, QEvent::MouseButtonRelease, Qt::NoModifier, stamp);
    }

    // What is done to a question, and how long after the step before it
    // (the first: after it was asked), in milliseconds.
    struct Then
    {
        int after;
        std::function<void(QDialog *)> does;
    };

    // (a script is over when the next one starts: its question may have been answered early)
    int Playing = 0;

    // The step's own questions, by their text (a message box has no title on macOS).
    bool own(const QDialog *dialog)
    {
        const QMessageBox *box = qobject_cast<const QMessageBox*>(dialog);
        if (dialog->objectName() == "smokeForm" || dialog->objectName() == "substitutionDialog" || dialog->inherits("toParamGet"))
            return true;
        return box && QStringList({ "Delete everything?", "Run this on PRODUCTION?", "What now?", "Done.", "Save the file?", "Drop the table?",
                                    "Work waits.", "Some of key values are empty. These items will be lost. Do you want to return to the "
                                    "shortcut editor to fix it?" }).contains(box->text());
    }

    void next(const QList<Then> &script, int at, int end, int mine, int wait = -1)
    {
        const bool last = at >= script.size();
        QTimer::singleShot(wait >= 0 ? wait : last ? end : script.at(at).after, qApp, [script, at, end, mine, last]()
        {
            QDialog *dialog = mine == Playing ? qobject_cast<QDialog*>(toQuestion::open()) : nullptr;
            if (!dialog)
                return;
            // a question of TOra's own that came up meanwhile (the offer to
            // build the local index): said no to, and the step goes on
            if (!own(dialog))
            {
                dialog->reject();
                next(script, at, end, mine, 100);
                return;
            }
            // (a message box without a way out does not close: it is ended)
            if (last)
                dialog->reject();
            else
            {
                script.at(at).does(dialog);
                next(script, at + 1, end, mine);
            }
        });
    }

    // The script runs inside the question's own wait. A question that is
    // still there at the end is ended, which presses nothing.
    void play(const QList<Then> &script, int end)
    {
        next(script, 0, end, ++Playing);
    }

    QAbstractButton *named(QDialog *dialog, const QString &text)
    {
        for (QAbstractButton *each : dialog->findChildren<QAbstractButton*>())
            if (QString(each->text()).remove('&') == text)
                return each;
        return nullptr;
    }
}

// A question comes up while the user types: what keys and clicks do to it.
// The keys are sent to the question's own window, as when the window
// manager has given it the keyboard, and to the main window, as when not.
void toSmokeTest::questionKeysTest()
{
    // (the step answers its questions itself)
    const QScopedValueRollback own(m_answersOwn, true);
    // what the connection still does after its start is over first: a second
    // without a turn of the event loop would read as the user having stopped typing
    waitQuiet();
    wait(1500);
    QStringList wrong;
    const auto note = [&wrong](bool ok, const QString &what)
    {
        if (!ok)
            wrong << what;
    };
    // the user's sentence, with its Tab, blanks and Return
    const auto type = [](QWidget *window)
    {
        key(window, Qt::Key_Tab, "\t");
        key(window, Qt::Key_A, "a");
        key(window, Qt::Key_N, "n");
        key(window, Qt::Key_D, "d");
        key(window, Qt::Key_Space, " ");
        key(window, Qt::Key_Y, "y");
        key(window, Qt::Key_R, "r");
        key(window, Qt::Key_Return, "\r");
        key(window, Qt::Key_Enter, "\r");
    };
    // Yes and No, asked with Yes as the default: the caller's default acts
    const auto yesNo = [&](const QList<Then> &script, int end)
    {
        play(script, end);
        return toQuestion::ask(m_window, QMessageBox::Question, "Smoke question", "Delete everything?",
                               QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
    };
    bool open = false, seen = false, active = true, later = false, asked = false;

    // 1. typed into at once and on, with the keyboard in the question
    QMessageBox::StandardButton answer = yesNo(
    {
        { 100, [&](QDialog *box) { seen = true; active = box->isActiveWindow(); asked = box->testAttribute(Qt::WA_ShowWithoutActivating); type(box); click(named(box, "Yes")); } },
        { 300, [&](QDialog *box) { type(box); } },
        { 500, [&](QDialog *box) { type(box); } },
        { 600, [&](QDialog *box) { type(box); click(named(box, "Yes")); } },
        { 600, [&](QDialog *box) { open = true; click(named(box, "Yes")); } },
        { 120, [&](QDialog *) { later = true; } },
        // quiet for a second: Return takes the button that changes nothing
        { 1300, [&](QDialog *box) { key(box, Qt::Key_Return, "\r"); } },
    }, 500);
    note(seen && open, "the question was gone while it was typed into");
    note(later, "a click less than a second after the last key was taken");
    note(answer == QMessageBox::No, QString("after a quiet second Return gave %1, not No").arg(int(answer)));
    const bool came = !active;

    // 2. the keyboard stayed in the main window: the typing there counts too
    open = later = false;
    answer = yesNo(
    {
        { 100, [&](QDialog *) { type(m_window); } },
        { 600, [&](QDialog *) { type(m_window); } },
        { 600, [&](QDialog *box) { open = true; click(named(box, "Yes")); } },
        { 120, [&](QDialog *) { later = true; } },
        { 1300, [&](QDialog *box) { active = box->isActiveWindow(); key(box, Qt::Key_Tab, "\t"); key(box, Qt::Key_Space, " "); } },
    }, 500);
    note(open && later, "a click was taken while keys still went to the main window");
    note(answer == QMessageBox::No, QString("after a quiet second Tab and a blank gave %1, not No").arg(int(answer)));
    const bool handed = active;

    // 3. the acting button: not by its letter, by its key with Alt
    open = false;
    answer = yesNo(
    {
        { 1300, [&](QDialog *box) { key(box, Qt::Key_Y, "y"); } },
        { 200, [&](QDialog *box) { open = true; key(box, Qt::Key_Y, QString(), Qt::AltModifier); } },
    }, 700);
    note(open, "the letter y alone pressed Yes");
#ifndef Q_OS_MACOS
    note(answer == QMessageBox::Yes, QString("Alt and Y gave %1, not Yes").arg(int(answer)));
#endif

    // 4. and by a click, once it is quiet; a click at once is not taken
    open = false;
    answer = yesNo(
    {
        { 100, [&](QDialog *box) { click(named(box, "Yes")); } },
        { 200, [&](QDialog *) { open = true; } },
        { 1200, [&](QDialog *box) { click(named(box, "Yes")); } },
    }, 700);
    note(open, "a click a tenth of a second after the question came was taken");
    note(answer == QMessageBox::Yes, QString("a click after a second gave %1, not Yes").arg(int(answer)));

    // 5. a box that does not go through toQuestion: the same
    open = false;
    play(
    {
        { 100, [&](QDialog *box) { type(box); click(named(box, "Yes")); } },
        { 500, [&](QDialog *) { open = true; } },
        { 1200, [&](QDialog *box) { key(box, Qt::Key_Tab, "\t"); key(box, Qt::Key_Space, " "); key(box, Qt::Key_Return, "\r"); } },
    }, 600);
    answer = QMessageBox::question(m_window, "Smoke question", "Delete everything?", QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
    note(open, "a plain message box was answered by what was typed at once");
    note(answer == QMessageBox::No, QString("a plain message box gave %1 to Tab, a blank and Return, not No").arg(int(answer)));

    // 6. the assistant's question as it is built: "Run it" acts, "Don't run" is the way out
    {
        QMessageBox box(QMessageBox::Warning, "Smoke question", "Run this on PRODUCTION?", QMessageBox::NoButton, m_window);
        QPushButton *run = box.addButton("Run it", QMessageBox::ActionRole);
        QPushButton *no = box.addButton("Don't run", QMessageBox::RejectRole);
        box.setDefaultButton(no);
        box.setEscapeButton(no);
        open = false;
        play(
        {
            { 150, [&](QDialog *window) { key(window, Qt::Key_Tab, "\t"); key(window, Qt::Key_Space, " "); } },
            { 350, [&](QDialog *window) { type(window); } },
            { 500, [&](QDialog *window) { type(window); } },
            { 700, [&](QDialog *) { open = true; } },
            // quiet now, and the user types on: Tab, a blank, the words, Return
            { 600, [&](QDialog *window) { key(window, Qt::Key_Tab, "\t"); key(window, Qt::Key_Space, " "); } },
            { 100, [&](QDialog *window) { type(window); } },
        }, 600);
        toQuestion::exec(&box);
        note(open, "the assistant's question was answered by what was typed at once");
        note(box.clickedButton() != run, "typing pressed \"Run it\"");
        note(run->focusPolicy() == Qt::NoFocus && !run->isDefault() && !run->autoDefault(), "\"Run it\" can have the cursor or be the default");
#ifndef Q_OS_MACOS
        note(!run->shortcut().isEmpty(), "\"Run it\" has no key of its own");
#endif
    }

    // 7. buttons of which none is known to change nothing: no key reaches any
    {
        open = false;
        play(
        {
            { 1300, [&](QDialog *box) { key(box, Qt::Key_Tab, "\t"); key(box, Qt::Key_Space, " "); key(box, Qt::Key_Return, "\r"); } },
            { 300, [&](QDialog *box) { open = true; click(named(box, "Drop it")); } },
        }, 600);
        const int pressed = Utils::toAskUser(m_window, QMessageBox::Warning, "Smoke question", "What now?", { "Keep it", "Drop it", "Empty it" }, 0, -1);
        note(open, "Tab, a blank or Return pressed a button where none is the way out");
        note(pressed == 1, QString("the click on \"Drop it\" gave button %1").arg(pressed));
    }

    // 8. one button: nothing to choose, Return closes it once it is quiet
    {
        open = false;
        bool gone = false;
        play(
        {
            { 100, [&](QDialog *box) { key(box, Qt::Key_Return, "\r"); } },
            { 200, [&](QDialog *) { open = true; } },
            { 1200, [&](QDialog *box) { key(box, Qt::Key_Return, "\r"); } },
            { 300, [&](QDialog *) { gone = true; } },
        }, 500);
        toQuestion::ask(m_window, QMessageBox::Information, "Smoke note", "Done.", QMessageBox::Ok);
        note(open && !gone, open ? "a note with one button did not take Return after a second" : "a note with one button was closed by Return at once");
    }

    // 9. a window with a field that comes up unasked (the agent's question):
    //    nothing typed at once lands in it, later it does, and Return answers nothing
    {
        QDialog dialog(m_window);
        QVBoxLayout *layout = new QVBoxLayout(&dialog);
        QLineEdit *field = new QLineEdit(&dialog);
        layout->addWidget(field);
        QDialogButtonBox *buttons = new QDialogButtonBox(&dialog);
        QPushButton *accept = buttons->addButton("Answer", QDialogButtonBox::AcceptRole);
        buttons->addButton("Don't Answer", QDialogButtonBox::RejectRole);
        QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        layout->addWidget(buttons);
        field->setFocus();
        QString first = "?", second;
        bool there = false;
        ++Playing;
        toQuestion::unbidden(&dialog);
        dialog.open();
        wait(100);
        key(&dialog, Qt::Key_X, "x");
        key(&dialog, Qt::Key_Return, "\r");
        wait(200);
        first = field->text();
        wait(1200);
        key(&dialog, Qt::Key_Z, "z");
        key(&dialog, Qt::Key_Return, "\r");
        wait(200);
        second = field->text();
        there = dialog.isVisible();
        click(accept);
        wait(200);
        note(first.isEmpty(), QString("a key typed at once went into the field of a window that came unasked (\"%1\")").arg(first));
        note(second == "z" && there, QString("after a second the field holds \"%1\" and the window is %2").arg(second, there ? "open" : "gone"));
        note(!dialog.isVisible() && dialog.result() == QDialog::Accepted, "the click on Answer did not answer");
        dialog.close();
    }

    step("Questions, raised by nobody: one that comes up while the user types takes no key and no click until a second after it came and a second "
         "after the last key, whichever window has the keyboard; after that Tab, a blank, Return and a button's letter reach only the button "
         "that changes nothing, and the one that acts takes a click or its key with Alt; so for a box asked through toQuestion, a plain "
         "message box, the assistant's \"Run it\", buttons with no way out, a note with one button and a window that comes unasked",
         wrong.isEmpty(), wrong.join("; "));
    wrong.clear();

    // ---- raised by the user's own click: a window of buttons, pressed with the mouse
    QWidget panel(m_window, Qt::Window);
    panel.setObjectName("smokeQuestionPanel");
    panel.setProperty(toQuestion::StaysUsable, true);
    QVBoxLayout *column = new QVBoxLayout(&panel);
    QPushButton *plain = new QPushButton("Plain", &panel), *drop = new QPushButton("Drop", &panel), *work = new QPushButton("Work", &panel),
                *form = new QPushButton("Form", &panel);
    for (QPushButton *each : { plain, drop, work, form })
        column->addWidget(each);
    QMessageBox::StandardButton said = QMessageBox::NoButton;
    int chose = -9, formResult = -9;
    QString formText;
    connect(plain, &QPushButton::clicked, &panel, [&]()
    {
        said = toQuestion::ask(&panel, QMessageBox::Question, "Smoke question", "Save the file?", QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
    });
    connect(drop, &QPushButton::clicked, &panel, [&]()
    {
        said = toQuestion::ask(&panel, QMessageBox::Warning, "Smoke question", "Drop the table?", QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes,
                               toQuestion::Destroys);
    });
    connect(work, &QPushButton::clicked, &panel, [&]()
    {
        chose = Utils::toAskUser(&panel, QMessageBox::Warning, "Smoke question", "Work waits.", { "&Commit", "&Rollback", "Cancel" }, 0, 2, { 1 });
    });
    connect(form, &QPushButton::clicked, &panel, [&]()
    {
        QDialog dialog(&panel);
        dialog.setObjectName("smokeForm");
        QVBoxLayout *layout = new QVBoxLayout(&dialog);
        QLineEdit *field = new QLineEdit(&dialog);
        field->setObjectName("smokeFormField");
        layout->addWidget(field);
        QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
        QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        layout->addWidget(buttons);
        field->setFocus();
        formResult = toQuestion::exec(&dialog);
        formText = field->text();
    });
    panel.show();
    wait(300);
    const auto off = [](QDialog *box)
    {
        const QDialogButtonBox *buttons = box->findChild<QDialogButtonBox*>();
        return buttons && buttons->graphicsEffect();
    };
    bool grayFirst = false, grayLater = true, noKeyboard = true;

    // 10. the user's own question: half a second, then its keys as they were
    open = false;
    play(
    {
        { 100, [&](QDialog *box) { grayFirst = off(box); noKeyboard = box->testAttribute(Qt::WA_ShowWithoutActivating); key(box, Qt::Key_Return, "\r"); click(named(box, "Yes")); } },
        { 200, [&](QDialog *) { open = true; } },
        { 400, [&](QDialog *box) { grayLater = off(box); key(box, Qt::Key_Return, "\r"); } },
    }, 600);
    said = QMessageBox::NoButton;
    click(plain);
    note(open, "the user's own question took a key or a click a tenth of a second after it came");
    note(grayFirst && !grayLater, QString("its buttons were %1 at first and %2 after half a second").arg(grayFirst ? "dim" : "not dim", grayLater ? "dim" : "not dim"));
    note(!noKeyboard, "the user's own question was shown as a window that is not to take the keyboard");
    note(said == QMessageBox::Yes, QString("Return after half a second gave %1, not the caller's default Yes").arg(int(said)));

    // 11. the user's own question that destroys: the strict rule
    open = false;
    play(
    {
        { 700, [&](QDialog *box) { grayFirst = off(box); key(box, Qt::Key_Return, "\r"); } },
        { 200, [&](QDialog *) { open = true; } },
        { 1300, [&](QDialog *box) { grayLater = off(box); key(box, Qt::Key_Tab, "\t"); key(box, Qt::Key_Space, " "); } },
    }, 600);
    said = QMessageBox::NoButton;
    click(drop);
    note(open && grayFirst, "the user's own question that destroys took Return after 0.7 seconds, or its buttons were not dim");
    note(said == QMessageBox::No && !grayLater, QString("Tab and a blank on it gave %1, not No").arg(int(said)));
    play({ { 1300, [&](QDialog *box) { click(named(box, "Yes")); } } }, 600);
    said = QMessageBox::NoButton;
    click(drop);
    note(said == QMessageBox::Yes, QString("a click on its Yes after the second gave %1").arg(int(said)));

    // 12. Commit, Rollback, Cancel raised by the user: Commit keeps its keys, Rollback takes the click
    play(
    {
        { 1300, [&](QDialog *box) { key(box, Qt::Key_R, "r"); } },
        { 200, [&](QDialog *box) { open = box->isVisible(); key(box, Qt::Key_Return, "\r"); } },
    }, 600);
    chose = -9;
    open = false;
    click(work);
    note(open && chose == 0, QString("the letter r pressed Rollback, or Return did not press the default Commit (button %1)").arg(chose));
    play({ { 1300, [&](QDialog *box) { click(named(box, "Rollback")); } } }, 600);
    chose = -9;
    click(work);
    note(chose == 1, QString("the click on Rollback gave button %1").arg(chose));

    // 12b. a click that came too soon leaves nothing behind: Return presses
    // the caller's default, not the button the click was on
    play(
    {
        { 100, [&](QDialog *box) { click(named(box, "No")); } },
        { 700, [&](QDialog *box) { key(box, Qt::Key_Return, "\r"); } },
    }, 600);
    said = QMessageBox::NoButton;
    click(plain);
    note(said == QMessageBox::Yes, QString("after a click on No in the first half second Return gave %1, not the default Yes").arg(int(said)));
    play(
    {
        { 100, [&](QDialog *box) { click(named(box, "Cancel")); } },
        { 1300, [&](QDialog *box) { key(box, Qt::Key_Return, "\r"); } },
    }, 600);
    chose = -9;
    click(work);
    note(chose == 0, QString("after a click on Cancel in the first second Return gave button %1, not the default Commit").arg(chose));

    // 13. a window with a field: free when the user's click opened it
    play(
    {
        { 100, [&](QDialog *window) { key(window, Qt::Key_X, "x"); key(window, Qt::Key_Return, "\r"); } },
    }, 1500);
    formResult = -9;
    formText.clear();
    click(form);
    note(formResult == QDialog::Accepted && formText == "x", QString("opened by the user it gave \"%1\" and %2 to x and Return typed at once").arg(formText).arg(formResult));
    //     and held when it comes by itself: nothing at once, then the text, and no Return
    {
        QString early = "?", late, beside;
        bool there = false;
        play(
        {
            { 100, [&](QDialog *window) { key(window, Qt::Key_X, "x"); key(window, Qt::Key_Return, "\r"); } },
            { 200, [&](QDialog *window) { early = window->findChild<QLineEdit*>("smokeFormField")->text(); } },
            // (o and c are the keys of its OK and Cancel: in the field they are letters)
            { 1100, [&](QDialog *window) { key(window, Qt::Key_Z, "z"); key(window, Qt::Key_O, "o"); key(window, Qt::Key_C, "c"); key(window, Qt::Key_Return, "\r"); } },
            // next door: outside the field the letter of a button types nothing and presses nothing
            { 200, [&](QDialog *window) { late = window->findChild<QLineEdit*>("smokeFormField")->text(); window->setFocus(); key(window, Qt::Key_O, "o"); } },
            { 200, [&](QDialog *window) { there = true; beside = window->findChild<QLineEdit*>("smokeFormField")->text(); click(named(window, "OK")); } },
        }, 600);
        formResult = -9;
        formText.clear();
        form->click();      // not the user's: the test's own call
        note(early.isEmpty() && there && late == "zoc", QString("come by itself it held \"%1\" at once and \"%2\" later (typed: zoc), and was %3 after Return and a letter outside the field")
             .arg(early, late, there ? "open" : "gone"));
        note(beside == "zoc", QString("a letter typed outside the field left \"%1\" in it").arg(beside));
        note(formResult == QDialog::Accepted && formText == "zoc", QString("the click on OK gave \"%1\" and %2").arg(formText).arg(formResult));
    }
    //     and the user's plain question asked by the test's own call is nobody's: Return gives No
    play({ { 1300, [&](QDialog *box) { key(box, Qt::Key_Return, "\r"); } } }, 600);
    said = QMessageBox::NoButton;
    plain->click();
    note(said == QMessageBox::No, QString("the same question not raised by a key or click gave %1 to Return, not No").arg(int(said)));
    panel.close();

    // The question whose No is the answer that loses something: the editor of
    // the editor's shortcuts, closed with a key left empty.
    QStringList inverted;
    {
        const QVariant before = toConfigurationNewSingle::Instance().option(ToConfiguration::Editor::EditorShortcutsMap);
        // what the question's keys and clicks leave of the editor: still open, or closed with the item gone
        const auto closes = [&](const QList<Then> &script)
        {
            ShortcutEditorDialog editor(m_window);
            editor.show();
            wait(200);
            // an item whose key is left empty
            if (QTableView *table = editor.findChild<QTableView*>("tableView"))
                if (ShortcutModel *model = qobject_cast<ShortcutModel*>(table->model()))
                    model->insertRow(QString(), "smoke");
            wait(100);
            QDialogButtonBox *buttons = editor.findChild<QDialogButtonBox*>("buttonBox");
            play(script, 1500);
            // (the question stands inside this click)
            if (buttons)
                click(buttons->button(QDialogButtonBox::Ok));
            wait(100);
            const bool closed = !editor.isVisible();
            editor.close();
            return closed;
        };
        bool tamed = false;
        if (closes({ { 1300, [&](QDialog *box) { key(box, Qt::Key_Escape); } } }))
            inverted << "Escape closed the editor and lost the item";
        if (closes({ { 1300, [&](QDialog *box) { tamed = named(box, "No") && named(box, "No")->focusPolicy() == Qt::NoFocus;
                                                key(box, Qt::Key_Tab, "\t"); key(box, Qt::Key_Space, " "); } } }))
            inverted << "Tab and a blank closed the editor and lost the item";
        if (!tamed)
            inverted << "No can be reached with Tab";
        if (closes({ { 1300, [&](QDialog *box) { key(box, Qt::Key_Return, "\r"); } } }))
            inverted << "Return closed the editor and lost the item";
        if (closes({ { 100, [&](QDialog *box) { click(named(box, "No")); } }, { 1300, [&](QDialog *box) { key(box, Qt::Key_Return, "\r"); } } }))
            inverted << "a click on No in the first second closed the editor";
        if (!closes({ { 1300, [&](QDialog *box) { click(named(box, "No")); } } }))
            inverted << "a click on No after the second did not close the editor";
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Editor::EditorShortcutsMap, before);
        // (the last script's own end is not to reach a question of the next test)
        ++Playing;
    }
    step("Questions: where No is the answer that loses something (the editor's shortcuts, closed with a key left empty), Escape, Return, and Tab "
         "with a blank go back to the editor, and No takes a click after the second",
         inverted.isEmpty(), inverted.join("; "));

    step("Questions, raised by the user's own click: one takes nothing for half a second with its buttons dim, then its keys as they were, "
         "Return on the caller's default included; one that destroys waits the second and its destroying button takes a click or its key, "
         "while Commit beside Rollback keeps Return; a click that came too soon does not choose the button for a later Return; a window with a field takes what is typed at once, and the same window come by itself "
         "takes nothing at once and no Return, and then every letter typed in its field, those that are a button's key too; the same question from a call "
         "that no key or click made is nobody's",
         wrong.isEmpty(), wrong.join("; "));
    // (whether a new window gets the keyboard is the window system's to say, and the test's own gives it to every one)
    step("Questions: one is shown as a window that is not to take the keyboard, and TOra gives it the keyboard when the user has stopped typing",
         asked && handed, QString("asked for no keyboard: %1; with it after a quiet second: %2; without it at first on this display: %3")
         .arg(asked ? "yes" : "no", handed ? "yes" : "no", came ? "yes" : "no"));

    // ---- Execute right behind the last letter: the run waits until the
    // text is read again, and the window for its values is still the user's
    // (PostgreSQL has no such window: neither :name nor &name is TOra's there)
    if (!m_pg)
    {
        toWorksheet *sheet = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (!sheet && tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
                sheet = qobject_cast<toWorksheet *>(tool->createWindow());
        waitQuiet();
        QStringList off, left;
        struct Seen
        {
            bool waited = false, came = false, quiet = false, stayed = false;
            QString held, cell;
        };
        // The statement is typed, the reading held, Execute pressed with the
        // key or called; then the reading ends and the window comes.
        // Meanwhile the user may go on to something else (then).
        const auto run = [&](bool byKey, int digit, const char *mark, const std::function<void()> &then = {})
        {
            Seen seen;
            if (!sheet)
                return seen;
            toTestBarrier::arm("editor.statements");
            sheet->editor()->setText(QString("select %1tora_q as v%2;\n").arg(mark, m_oracle ? " from dual" : ""));
            sheet->editor()->setCursorPosition(0, 3);
            sheet->editor()->setFocus();
            QCoreApplication::processEvents();
            if (byKey)
                key(sheet->editor(), Qt::Key_Return, "\r", Qt::ControlModifier);
            else
                for (QAction *each : sheet->findChildren<QAction*>())
                    if (each->toolTip().startsWith("Execute current statement") || each->text().remove('&') == "Execute current statement")
                    {
                        each->trigger();
                        break;
                    }
            seen.waited = waitUntil([&]() { return toTestBarrier::reached("editor.statements"); }, 10) && sheet->editor()->waitsForStatements();
            if (then)
            {
                then();
                seen.waited = seen.waited && sheet->editor()->waitsForStatements();
            }
            const QString typed = QString::number(digit);
            play(
            {
                { 200, [&, typed](QDialog *window)
                       {
                           seen.came = true;
                           seen.quiet = window->testAttribute(Qt::WA_ShowWithoutActivating);
                           key(window, Qt::Key_0 + typed.toInt(), typed);
                           if (const QLineEdit *value = window->findChild<QLineEdit*>())
                               seen.held = value->text();
                           key(window, Qt::Key_Return, "\r");
                       } },
                { 300, [&](QDialog *window) { seen.stayed = true; window->reject(); } },
            }, 1500);
            toTestBarrier::open("editor.statements");
            waitUntil([&]() { return !sheet->editor()->waitsForStatements() && !toQuestion::open(); }, 10);
            wait(700);
            waitUntil([&]() { return !sheet->working(); }, 20);
            wait(200);
            for (QTableView *view : sheet->findChildren<QTableView *>())
                if (seen.cell.isEmpty() && view->isVisible() && view->model() && view->model()->rowCount() > 0)
                    for (int column = 0; column < view->model()->columnCount(); ++column)
                        seen.cell += view->model()->index(0, column).data().toString() + "|";
            // (the script's own end is not to reach a question of the next run)
            ++Playing;
            return seen;
        };
        const auto told = [](const Seen &seen)
        {
            return QString("waited %1, the window came %2, shown as one that is not to take the keyboard %3, it held \"%4\" behind the digit, "
                           "still open after Return %5, the grid's first row [%6]")
                   .arg(seen.waited).arg(seen.came).arg(seen.quiet).arg(seen.held).arg(seen.stayed).arg(seen.cell);
        };
        // the user's own key: the window takes the value and Return at once
        const Seen mine = run(true, 7, ":");
        if (!mine.waited || !mine.came || mine.quiet || mine.held != "7" || mine.stayed || !mine.cell.contains("7"))
            off << "Ctrl+Return, :name: " + told(mine);
        // (substitution variables are Oracle's)
        if (m_oracle)
        {
            const Seen replaced = run(true, 6, "&");
            if (!replaced.waited || !replaced.came || replaced.quiet || replaced.held != "6" || replaced.stayed || !replaced.cell.contains("6"))
                off << "Ctrl+Return, &name: " + told(replaced);
        }
        // next door: the same run called by no key or click is nobody's, and takes nothing at once
        const Seen nobodys = run(false, 8, ":");
        if (!nobodys.waited || !nobodys.came || !nobodys.quiet || nobodys.held.contains("8") || !nobodys.stayed)
            off << "called by no key: " + told(nobodys);
        // the user's key, and before the window comes the user has clicked into another field, or typed there
        QLineEdit *field = nullptr;
        for (QLineEdit *each : m_window->findChildren<QLineEdit*>())
            if (!field && each->isVisible() && each->isEnabled() && !each->isReadOnly() && !each->visibleRegion().isEmpty())
                field = each;
        if (!field && sheet)
            left << "no field to click into";
        else if (sheet)
        {
            const QString before = field->text();
            const Seen clicked = run(true, 5, ":", [&]() { click(field); });
            if (!clicked.waited || !clicked.came || !clicked.quiet || clicked.held.contains("5") || !clicked.stayed)
                left << "Ctrl+Return, then a click into another field: " + told(clicked);
            const Seen typing = run(true, 4, ":", [&]()
            {
                field->setFocus();
                key(field, Qt::Key_X, "x");
            });
            if (!typing.waited || !typing.came || !typing.quiet || typing.held.contains("4") || !typing.stayed)
                left << "Ctrl+Return, then a letter in another field: " + told(typing);
            field->setText(before);
            wait(300);
        }
        // and the user's key with nothing to wait for
        Seen direct;
        if (sheet)
        {
            sheet->editor()->setText(QString("select :tora_q as v%1;\n").arg(m_oracle ? " from dual" : ""));
            sheet->editor()->setCursorPosition(0, 3);
            sheet->editor()->setFocus();
            waitUntil([&]() { return sheet->editor()->statementsKnown(); }, 10);
            play(
            {
                { 200, [&](QDialog *window)
                       {
                           direct.came = true;
                           direct.quiet = window->testAttribute(Qt::WA_ShowWithoutActivating);
                           key(window, Qt::Key_9, "9");
                           if (const QLineEdit *value = window->findChild<QLineEdit*>())
                               direct.held = value->text();
                           key(window, Qt::Key_Return, "\r");
                       } },
                { 300, [&](QDialog *window) { direct.stayed = true; window->reject(); } },
            }, 1500);
            key(sheet->editor(), Qt::Key_Return, "\r", Qt::ControlModifier);
            wait(700);
            waitUntil([&]() { return !sheet->working() && !toQuestion::open(); }, 20);
            ++Playing;
            if (!direct.came || direct.quiet || direct.held != "9" || direct.stayed)
                off << "Ctrl+Return with the text read: " + told(direct);
        }
        if (sheet)
        {
            sheet->editor()->setModified(false);
            toWorkSpaceSingle::Instance().closeToolWidget(sheet);
            wait(300);
        }
        step("Questions: the window for a statement's values, when Execute had to wait for the text to be read again, is the user's who pressed the key: "
             "it takes the value and Return at once; called by no key or click it is nobody's and takes nothing at once",
             sheet && off.isEmpty(), sheet ? off.join(" || ") : QString("no SQL Editor"));
        step("Questions: the same window when the user has clicked or typed somewhere else while Execute waited: it is nobody's, and a Return "
             "meant for the other field does not run the statement",
             sheet && left.isEmpty(), sheet ? left.join(" || ") : QString("no SQL Editor"));
    }
}
