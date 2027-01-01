// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toeditortheme.h"
#include "core/toquestion.h"

#include <QtGui/QFontMetrics>
#include <QtGui/QFontDatabase>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QGraphicsOpacityEffect>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QMessageBox>
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QEvent>
#include <QtCore/QEventLoop>
#include <QtCore/QList>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtGui/QKeyEvent>
#include <QtGui/QKeySequence>
#include <QtWidgets/QAbstractButton>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QApplication>
#include <QtWidgets/QDialog>
#include <QtWidgets/QWidget>

namespace
{
    // The windows the input is kept to, the last one on top. Used on the
    // interface thread only, as all of this is.
    QList<QPointer<QWidget>> &stack()
    {
        static QList<QPointer<QWidget>> windows;
        return windows;
    }

    QWidget *top()
    {
        QList<QPointer<QWidget>> &windows = stack();
        while (!windows.isEmpty() && !windows.last())
            windows.removeLast();
        return windows.isEmpty() ? nullptr : windows.last().data();
    }

    // Follow parent links across window boundaries so menus and drop-downs
    // inherit their opener's input permissions.
    bool allowed(QWidget *widget, QWidget *window)
    {
        for (QWidget *each = widget; each; each = each->parentWidget())
            if (each == window || each->property(toQuestion::StaysUsable).toBool())
                return true;
        return false;
    }

    // A question may come up at any moment, under the user's fingers. It
    // takes no key and no click until this long after it appeared and after
    // the last key that was typed; and what window gets the keyboard is the
    // window manager's to say, so the keys are dropped here.
    //
    // That is for a question nobody called for, and for one whose button
    // destroys something. A question that the user's own key or click
    // raised is expected: it waits half as long, once, and keeps its keys.
    constexpr int Quiet = 1000;
    constexpr int Own = 500;
    const char *const Asks = "toQuestionAsks";
    const char *const Guarded = "toQuestionGuarded";
    const char *const Acts = "toQuestionActs";
    const char *const Ends = "toQuestionDestroys";
    const char *const Leaves = "toQuestionLeaves";

    struct Asked
    {
        QPointer<QWidget> window;
        QElapsedTimer shown;
        bool strict = true;     // typing holds it off, not only its first moment
        bool given = false;     // it had the keyboard once
        bool gray = false;      // its buttons are dim
        QList<QPointer<QWidget>> dim;
    };

    // What is being handled, innermost last: an event the user's key or
    // click made, one that came by itself (a timer, a socket, a signal
    // from another thread), or one sent on the way of either.
    enum Origin { User, Other, Sent };
    struct Frame
    {
        Origin origin;
        int level;
    };

    QList<Frame> &frames()
    {
        static QList<Frame> handled;
        return handled;
    }

    Origin originOf(const QEvent *event)
    {
        switch (event->type())
        {
            case QEvent::Shortcut:
                return User;
            case QEvent::KeyPress:
            case QEvent::KeyRelease:
            case QEvent::MouseButtonPress:
            case QEvent::MouseButtonRelease:
            case QEvent::MouseButtonDblClick:
            case QEvent::ContextMenu:
            case QEvent::TouchBegin:
            case QEvent::TouchEnd:
            case QEvent::TabletPress:
            case QEvent::TabletRelease:
            case QEvent::Close:
                return event->spontaneous() ? User : Sent;
            case QEvent::MetaCall:
            case QEvent::Timer:
            case QEvent::ZeroTimerEvent:
            case QEvent::SockAct:
            case QEvent::DeferredDelete:
            case QEvent::ThreadChange:
            case QEvent::FutureCallOut:
            case QEvent::Quit:
                return Other;
            default:
                return event->spontaneous() || event->type() >= QEvent::User ? Other : Sent;
        }
    }

    // The question that comes up now comes straight out of the user's key
    // or click: that is what is being handled, in this event loop.
    bool byUser()
    {
        const QList<Frame> &handled = frames();
        for (qsizetype i = handled.size() - 1; i >= 0; --i)
            if (handled.at(i).origin != Sent)
                return handled.at(i).origin == User && handled.at(i).level == QThread::currentThread()->loopLevel();
        return false;
    }

    QList<Asked> &asked()
    {
        static QList<Asked> windows;
        return windows;
    }

    // When a key was last typed, and where.
    QElapsedTimer &typed()
    {
        static QElapsedTimer last;
        return last;
    }

    QPointer<QWidget> &typedIn()
    {
        static QPointer<QWidget> widget;
        return widget;
    }

    // (a key goes to the widget with the keyboard first and from there to
    // its parents: the first is where it was typed)
    void keyTyped(QWidget *seenBy)
    {
        QWidget *has = QApplication::focusWidget();
        typedIn() = has && (has == seenBy || has->isAncestorOf(seenBy) || seenBy->isAncestorOf(has)) ? has : seenBy;
        typed().start();
    }

    bool asks(QWidget *window)
    {
        return window->isWindow() && (qobject_cast<QMessageBox*>(window) || window->property(Asks).toBool() || window->property(Guarded).toBool());
    }

    // (a button given Qt's role for it, as Discard has, says so by that)
    bool hasDestroying(QWidget *window)
    {
        if (QMessageBox *box = qobject_cast<QMessageBox*>(window))
        {
            for (QAbstractButton *each : box->buttons())
                if (box->buttonRole(each) == QMessageBox::DestructiveRole)
                    each->setProperty(Ends, true);
        }
        else
            for (QDialogButtonBox *group : window->findChildren<QDialogButtonBox*>())
                for (QAbstractButton *each : group->buttons())
                    if (group->buttonRole(each) == QDialogButtonBox::DestructiveRole)
                        each->setProperty(Ends, true);
        for (QAbstractButton *each : window->findChildren<QAbstractButton*>())
            if (each->property(Ends).toBool())
                return true;
        return false;
    }

    // The question a widget is part of (a drop-down of it too).
    Asked *askedOf(QWidget *widget)
    {
        QList<Asked> &windows = asked();
        for (qsizetype i = windows.size() - 1; i >= 0; --i)
            if (!windows.at(i).window)
                windows.removeAt(i);
        if (windows.isEmpty())
            return nullptr;
        for (QWidget *each = widget; each; each = each->parentWidget())
            for (Asked &one : windows)
                if (one.window.data() == each)
                    return &one;
        return nullptr;
    }

    bool early(const Asked &question)
    {
        if (!question.strict)
            return !question.shown.hasExpired(Own);
        return !question.shown.hasExpired(Quiet) || (typed().isValid() && !typed().hasExpired(Quiet));
    }

    // A key that is typing: not a modifier on its way to one, not a key held.
    bool types(const QKeyEvent *key)
    {
        if (key->isAutoRepeat())
            return false;
        switch (key->key())
        {
            case Qt::Key_Shift:
            case Qt::Key_Control:
            case Qt::Key_Alt:
            case Qt::Key_AltGr:
            case Qt::Key_Meta:
            case Qt::Key_Super_L:
            case Qt::Key_Super_R:
            case Qt::Key_CapsLock:
            case Qt::Key_NumLock:
            case Qt::Key_ScrollLock:
            case Qt::Key_unknown:
                return false;
            default:
                return true;
        }
    }

    // How many keys and clicks of the user's there were. One is delivered
    // more than once (to the window, then to the widget), each time before
    // anything is done with it.
    int &acts()
    {
        static int count = 0;
        return count;
    }

    // The user does something: letting go of a key or a button ends what was begun.
    bool begins(const QEvent *event)
    {
        switch (event->type())
        {
            case QEvent::Shortcut:
            case QEvent::MouseButtonPress:
            case QEvent::MouseButtonDblClick:
            case QEvent::TouchBegin:
            case QEvent::TabletPress:
                return true;
            case QEvent::KeyPress:
                return types(static_cast<const QKeyEvent*>(event));
            default:
                return false;
        }
    }

    // Where no key may reach a button: it is left out of the Tab order and
    // is never the default, so that neither Tab and Space nor Return gets
    // there. A click does, and its own key with Alt. In a question nobody
    // called for that is every button but those that leave things as they
    // are; in one the user raised, the buttons that destroy something.
    void tame(QWidget *window, bool all)
    {
        struct Button
        {
            QAbstractButton *button;
            bool safe;
        };
        QList<Button> buttons;
        QAbstractButton *escape = nullptr;
        QMessageBox *box = qobject_cast<QMessageBox*>(window);
        if (box)
        {
            escape = box->escapeButton();
            for (QAbstractButton *each : box->buttons())
            {
                const QMessageBox::ButtonRole role = box->buttonRole(each);
                buttons << Button { each, each == escape || role == QMessageBox::RejectRole || role == QMessageBox::NoRole
                                    || role == QMessageBox::HelpRole };
            }
        }
        else
        {
            QList<QAbstractButton*> grouped;
            for (QDialogButtonBox *group : window->findChildren<QDialogButtonBox*>())
                for (QAbstractButton *each : group->buttons())
                {
                    const QDialogButtonBox::ButtonRole role = group->buttonRole(each);
                    grouped << each;
                    buttons << Button { each, role == QDialogButtonBox::RejectRole || role == QDialogButtonBox::NoRole
                                        || role == QDialogButtonBox::HelpRole };
                }
            // a button of the window's own: it says itself that it changes nothing
            for (QPushButton *each : window->findChildren<QPushButton*>())
                if (!grouped.contains(each))
                    buttons << Button { each, each->property(Leaves).toBool() };
        }
        // one button only: there is nothing to choose
        if (buttons.size() < 2)
            return;
        QString taken;
        for (const Button &each : std::as_const(buttons))
        {
            const QKeySequence key = each.button->shortcut();
            if (!key.isEmpty())
                taken += QChar(char16_t(key[0].key())).toLower();
        }
        QPushButton *stays = nullptr;
        bool moved = false;
        for (const Button &each : std::as_const(buttons))
        {
            QPushButton *push = qobject_cast<QPushButton*>(each.button);
            const bool ends = each.button->property(Ends).toBool();
            if (each.safe && !ends)
            {
                if (push && (!stays || each.button == escape))
                    stays = push;
                // (a window with a field to type into: Return there is typing)
                if (push && !box && all)
                {
                    push->setAutoDefault(false);
                    push->setDefault(false);
                }
                continue;
            }
            if (!all && !ends)
                continue;
            each.button->setProperty(Acts, true);
            each.button->setFocusPolicy(Qt::NoFocus);
            each.button->clearFocus();
            if (push)
            {
                moved = moved || push->isDefault();
                push->setAutoDefault(false);
                push->setDefault(false);
            }
#ifndef Q_OS_MACOS
            // (the Mac has no such keys: there it takes the click)
            if (each.button->shortcut().isEmpty())
            {
                QString text = each.button->text();
                for (qsizetype i = 0; i < text.size(); ++i)
                    if (text.at(i).isLetterOrNumber() && !taken.contains(text.at(i).toLower()))
                    {
                        taken += text.at(i).toLower();
                        each.button->setText(text.insert(i, QLatin1Char('&')));
                        break;
                    }
            }
#endif
        }
        // the default of a question nobody called for is the way out; the
        // user's own keeps the caller's, unless that one destroys
        if (box && stays && (all || moved))
            box->setDefaultButton(stays);
    }

    // A letter typed without Alt presses the button of a message box that
    // has it as its key: typing, where the button acts. In a field the
    // letter is the field's: it is asked of the widget the key goes to,
    // and again of each parent the key is passed on to.
    bool pressesActing(QWidget *window, const QWidget *receiver, const QKeyEvent *key)
    {
        if (key->modifiers() & (Qt::AltModifier | Qt::ControlModifier | Qt::MetaModifier))
            return false;
        if (receiver->testAttribute(Qt::WA_InputMethodEnabled))
            return false;
        for (QAbstractButton *each : window->findChildren<QAbstractButton*>())
            if (each->property(Acts).toBool() && !each->shortcut().isEmpty() && each->shortcut()[0].key() == key->key())
                return true;
        return false;
    }

    class Guard : public QObject
    {
        public:
            explicit Guard(QObject *parent)
                : QObject(parent)
            {
                m_hand.setInterval(Quiet / 10);
                connect(&m_hand, &QTimer::timeout, this, &Guard::hand);
            }

        private:
            QTimer m_hand;

            // No other window of the program is on the screen.
            static bool alone(QWidget *window)
            {
                for (QWidget *each : QApplication::topLevelWidgets())
                    if (each != window && each->isVisible() && (each->windowType() == Qt::Window || each->windowType() == Qt::Dialog))
                        return false;
                return true;
            }

            // The buttons are dim while the question takes nothing. Their own
            // state is left alone: a caller keeps what it switched on or off.
            static void gray(Asked &question, bool off)
            {
                if (question.gray == off || !question.window)
                    return;
                question.gray = off;
                if (!off)
                {
                    for (const QPointer<QWidget> &each : std::as_const(question.dim))
                        if (each)
                            each->setGraphicsEffect(nullptr);
                    question.dim.clear();
                    return;
                }
                QList<QAbstractButton*> grouped;
                for (QDialogButtonBox *group : question.window->findChildren<QDialogButtonBox*>())
                {
                    grouped << group->buttons();
                    question.dim << group;
                }
                for (QPushButton *each : question.window->findChildren<QPushButton*>())
                    if (!grouped.contains(each))
                        question.dim << each;
                for (const QPointer<QWidget> &each : std::as_const(question.dim))
                    if (!each->graphicsEffect())
                    {
                        QGraphicsOpacityEffect *dim = new QGraphicsOpacityEffect(each);
                        dim->setOpacity(0.35);
                        each->setGraphicsEffect(dim);
                    }
            }

            // The keyboard goes to a question once, when the user has
            // stopped typing and is in TOra.
            void hand()
            {
                askedOf(nullptr);
                for (Asked &each : asked())
                {
                    if (!each.window->isVisible())
                        continue;
                    const bool waits = early(each);
                    gray(each, waits);
                    // (once, at the moment it can first be answered: later the
                    // user may have gone to the Assistant on purpose)
                    if (each.given || waits)
                        continue;
                    if (each.window->isActiveWindow())
                        each.given = true;
                    else if (QGuiApplication::applicationState() == Qt::ApplicationActive || alone(each.window))
                    {
                        each.given = true;
                        each.window->activateWindow();
                    }
                }
                if (asked().isEmpty())
                    m_hand.stop();
            }

            // True: the event is dropped.
            bool question(QWidget *widget, QEvent *event)
            {
                const QEvent::Type type = event->type();
                if (type == QEvent::Show && asks(widget))
                {
                    QList<Asked> &windows = asked();
                    windows.removeIf([widget](const Asked &each) { return !each.window || each.window.data() == widget; });
                    const bool own = byUser();
                    Asked one;
                    one.window = widget;
                    one.shown.start();
                    one.strict = !own || hasDestroying(widget);
                    // (what the user called for takes the keyboard as any window does)
                    one.given = own;
                    widget->setAttribute(Qt::WA_ShowWithoutActivating, !own);
                    if (one.strict)
                        tame(widget, !own);
                    windows.append(one);
                    gray(windows.last(), true);
                    m_hand.start();
                    return false;
                }
                if (type == QEvent::Hide && asks(widget))
                {
                    asked().removeIf([widget](const Asked &each) { return !each.window || each.window.data() == widget; });
                    return false;
                }
                const bool key = type == QEvent::KeyPress || type == QEvent::ShortcutOverride;
                switch (type)
                {
                    case QEvent::KeyPress:
                    case QEvent::KeyRelease:
                    case QEvent::ShortcutOverride:
                    case QEvent::Shortcut:
                    case QEvent::MouseButtonPress:
                    case QEvent::MouseButtonRelease:
                    case QEvent::MouseButtonDblClick:
                    case QEvent::TouchBegin:
                    case QEvent::TabletPress:
                        break;
                    default:
                        return false;
                }
                const bool typing = key && types(static_cast<QKeyEvent*>(event));
                Asked *one = askedOf(widget);
                if (!one)
                {
                    if (typing)
                        keyTyped(widget);
                    return false;
                }
                if (early(*one))
                {
                    if (typing)
                        keyTyped(widget);
                    event->ignore();
                    return true;
                }
                if (type == QEvent::KeyPress && pressesActing(one->window, widget, static_cast<QKeyEvent*>(event)))
                {
                    event->ignore();
                    return true;
                }
                return false;
            }

        protected:
            bool eventFilter(QObject *watched, QEvent *event) override
            {
                if (watched->isWidgetType() && question(static_cast<QWidget*>(watched), event))
                    return true;
                switch (event->type())
                {
                    case QEvent::MouseButtonPress:
                    case QEvent::MouseButtonRelease:
                    case QEvent::MouseButtonDblClick:
                    case QEvent::Wheel:
                    case QEvent::KeyPress:
                    case QEvent::KeyRelease:
                    case QEvent::Shortcut:
                    case QEvent::ShortcutOverride:
                    case QEvent::ContextMenu:
                    case QEvent::DragEnter:
                    case QEvent::DragMove:
                    case QEvent::Drop:
                    case QEvent::TouchBegin:
                    case QEvent::TabletPress:
                    case QEvent::Close:
                        break;
                    default:
                        return false;
                }
                if (!watched->isWidgetType())
                    return false;
                QWidget *window = top();
                if (!window)
                    return false;
                // a modal dialog opened since is Qt's to guard, and its own input passes
                if (QWidget *modal = QApplication::activeModalWidget())
                    if (modal != window)
                        return false;
                if (allowed(static_cast<QWidget*>(watched), window))
                    return false;
                event->ignore();
                return true;
            }
    };

    // From the start of the program: a question is every message box,
    // wherever it is made, and the last key typed is known when one comes.
    void watch()
    {
        static Guard *guard = nullptr;
        if (!guard && qobject_cast<QApplication*>(QCoreApplication::instance()))
        {
            guard = new Guard(qApp);
            qApp->installEventFilter(guard);
        }
    }
    Q_COREAPP_STARTUP_FUNCTION(watch)

    void push(QWidget *window)
    {
        watch();
        stack().append(window);
    }

    void pop(QWidget *window)
    {
        QList<QPointer<QWidget>> &windows = stack();
        bool taken = false;
        for (qsizetype i = windows.size() - 1; i >= 0; --i)
            if (!windows.at(i))
                windows.removeAt(i);
            else if (!taken && windows.at(i).data() == window)
            {
                windows.removeAt(i);
                taken = true;
            }
    }
}

namespace
{
    // A question is TOra's own window with all it asks about in sight. The
    // system's own box (macOS) words its buttons in the system's language
    // and lays them out its way; and text kept behind a details button is
    // agreed to unread.
    void whole(QMessageBox *box)
    {
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        box->setOption(QMessageBox::Option::DontUseNativeDialog);
#endif
        const QString detail = box->detailedText();
        if (detail.isEmpty() || box->findChild<QPlainTextEdit*>("questionText"))
            return;
        box->setDetailedText(QString());
        QGridLayout *grid = qobject_cast<QGridLayout*>(box->layout());
        QDialogButtonBox *buttons = box->findChild<QDialogButtonBox*>();
        if (!grid || !buttons)
        {
            box->setDetailedText(detail);
            return;
        }
        QPlainTextEdit *shown = new QPlainTextEdit(detail, box);
        shown->setObjectName("questionText");
        shown->setReadOnly(true);
        // long lines fold: nothing of it is off to the side
        shown->setLineWrapMode(QPlainTextEdit::WidgetWidth);
        shown->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        shown->setFont(toEditorTheme::fixedFont());
        const QFontMetrics metrics(shown->font());
        int rows = 1;
        for (const QString &line : detail.split('\n'))
            rows += 1 + int(line.size()) / 64;
        const int lines = qBound(3, rows, 16);
        shown->setFixedHeight(lines * metrics.lineSpacing() + 2 * shown->frameWidth() + 8);
        shown->setMinimumWidth(qMin(720, 64 * metrics.averageCharWidth()));
        const int columns = qMax(1, grid->columnCount());
        const int row = grid->rowCount();
        grid->removeWidget(buttons);
        grid->addWidget(shown, row, 0, 1, columns);
        grid->addWidget(buttons, row + 1, 0, 1, columns);
    }
}

namespace toQuestion
{
    const char *const StaysUsable = "toQuestionStaysUsable";

    int exec(QDialog *dialog)
    {
        if (!dialog)
            return QDialog::Rejected;
        if (QMessageBox *box = qobject_cast<QMessageBox*>(dialog))
            whole(box);
        // Use standard modal handling without a usable window or under an
        // existing modal dialog that would block input to the question.
        if (!qApp || QApplication::activeModalWidget())
            return dialog->exec();
        QPointer<QDialog> guard(dialog);
        dialog->setModal(false);
        dialog->setWindowModality(Qt::NonModal);
        QEventLoop loop;
        QObject::connect(dialog, &QDialog::finished, &loop, &QEventLoop::quit);
        QObject::connect(dialog, &QObject::destroyed, &loop, &QEventLoop::quit);
        push(dialog);
        // A window with fields is the user's to type into when their key or
        // click called for it. One that comes by itself, or whose button
        // destroys something, is held to what a question is.
        const bool own = byUser();
        if (!qobject_cast<QMessageBox*>(dialog))
            dialog->setProperty(Guarded, !own || hasDestroying(dialog) ? QVariant(true) : QVariant());
        dialog->setAttribute(Qt::WA_ShowWithoutActivating, asks(dialog) && !own);
        dialog->show();
        // A dialog tells the field it opens on that the keyboard came as by
        // Tab, which selects a value kept from last time: what is typed then
        // replaces it. Qt does that only where the window is not active yet
        // as it is shown. Where it is active at once (macOS) the field is
        // told here, or what is typed would be put behind the old value.
        if (QWidget *field = dialog->focusWidget(); field && field->hasFocus() && !dialog->testAttribute(Qt::WA_ShowWithoutActivating))
        {
            QFocusEvent told(QEvent::FocusIn, Qt::TabFocusReason);
            QCoreApplication::sendEvent(field, &told);
        }
        dialog->raise();
        // (a question nobody called for gets the keyboard when the user has
        // stopped typing: Guard::hand)
        if (own || !asks(dialog))
            dialog->activateWindow();
        loop.exec(QEventLoop::DialogExec);
        pop(guard);
        if (!guard)
            return QDialog::Rejected;
        return dialog->result();
    }

    QMessageBox::StandardButton ask(QWidget *parent, QMessageBox::Icon icon, const QString &title, const QString &text,
                                    QMessageBox::StandardButtons buttons, QMessageBox::StandardButton defaultButton, Kind kind)
    {
        QMessageBox box(icon, title, text, buttons, parent);
        if (defaultButton != QMessageBox::NoButton)
            box.setDefaultButton(defaultButton);
        if (kind == Destroys)
            for (QAbstractButton *each : box.buttons())
            {
                const QMessageBox::ButtonRole role = box.buttonRole(each);
                if (role != QMessageBox::RejectRole && role != QMessageBox::NoRole && role != QMessageBox::HelpRole)
                    destroys(each);
            }
        exec(&box);
        QAbstractButton *clicked = box.clickedButton();
        return clicked ? box.standardButton(clicked) : (box.escapeButton() ? box.standardButton(box.escapeButton()) : QMessageBox::NoButton);
    }

    void destroys(QAbstractButton *button)
    {
        if (button)
            button->setProperty(Ends, true);
    }

    void leaves(QAbstractButton *button)
    {
        if (button)
            button->setProperty(Leaves, true);
    }

    Dispatch::Dispatch(const QEvent *event)
        : m_counted(event && qApp && QThread::currentThread() == qApp->thread())
    {
        if (!m_counted)
            return;
        const Origin origin = originOf(event);
        if (origin == User && begins(event))
            ++acts();
        frames().append(Frame { origin, QThread::currentThread()->loopLevel() });
    }

    Dispatch::~Dispatch()
    {
        if (m_counted && !frames().isEmpty())
            frames().removeLast();
    }

    int userAct()
    {
        return qApp && QThread::currentThread() == qApp->thread() && byUser() ? acts() : 0;
    }

    Resumed::Resumed(int act)
        : m_counted(act && qApp && QThread::currentThread() == qApp->thread() && act == acts())
    {
        if (m_counted)
            frames().append(Frame { User, QThread::currentThread()->loopLevel() });
    }

    Resumed::~Resumed()
    {
        if (m_counted && !frames().isEmpty())
            frames().removeLast();
    }

    bool tooSoon(QObject *receiver, QEvent *event)
    {
        switch (event->type())
        {
            case QEvent::MouseButtonPress:
            case QEvent::MouseButtonDblClick:
            case QEvent::TouchBegin:
            case QEvent::TabletPress:
                break;
            default:
                return false;
        }
        if (!receiver || !receiver->isWidgetType())
            return false;
        const Asked *one = askedOf(static_cast<QWidget*>(receiver));
        if (!one || !early(*one))
            return false;
        event->ignore();
        return true;
    }

    void unbidden(QDialog *dialog)
    {
        if (!dialog)
            return;
        watch();
        dialog->setProperty(Asks, true);
        dialog->setAttribute(Qt::WA_ShowWithoutActivating);
    }

    QWidget *open()
    {
        // (a modal dialog is always the later one: under one, exec() asks modally)
        QWidget *modal = QApplication::activeModalWidget();
        if (modal)
            return modal;
        // a window held for work (Run Script's progress) is no question
        QWidget *window = top();
        return qobject_cast<QDialog*>(window) && !window->property("toQuestionHold").toBool() ? window : nullptr;
    }

    bool waiting()
    {
        return top() != nullptr;
    }

    Hold::Hold(QWidget *window)
        : m_window(window)
    {
        if (window)
        {
            window->setProperty("toQuestionHold", true);
            push(window);
        }
    }

    Hold::~Hold()
    {
        if (m_window)
            pop(m_window);
        else
            top();  // drops what is gone
    }
}

const int toQuestion::QuietTime = Quiet;

bool toTyping::lately(int within)
{
    return typed().isValid() && !typed().hasExpired(within);
}

QWidget *toTyping::where()
{
    return typedIn();
}

bool toTyping::in(const QWidget *area)
{
    const QWidget *last = typedIn();
    const QWidget *has = QApplication::focusWidget();
    if (!area || !last || !has)
        return false;
    return (last == area || area->isAncestorOf(last)) && (has == area || area->isAncestorOf(has));
}
