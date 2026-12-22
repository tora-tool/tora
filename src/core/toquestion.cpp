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
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QMessageBox>
#include <QtCore/QEvent>
#include <QtCore/QEventLoop>
#include <QtCore/QList>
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

    class Guard : public QObject
    {
        public:
            using QObject::QObject;

        protected:
            bool eventFilter(QObject *watched, QEvent *event) override
            {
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

    void push(QWidget *window)
    {
        static Guard *guard = nullptr;
        if (!guard && qApp)
        {
            guard = new Guard(qApp);
            qApp->installEventFilter(guard);
        }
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
        dialog->show();
        dialog->raise();
        dialog->activateWindow();
        loop.exec(QEventLoop::DialogExec);
        pop(guard);
        if (!guard)
            return QDialog::Rejected;
        return dialog->result();
    }

    QMessageBox::StandardButton ask(QWidget *parent, QMessageBox::Icon icon, const QString &title, const QString &text,
                                    QMessageBox::StandardButtons buttons, QMessageBox::StandardButton defaultButton)
    {
        QMessageBox box(icon, title, text, buttons, parent);
        if (defaultButton != QMessageBox::NoButton)
            box.setDefaultButton(defaultButton);
        exec(&box);
        QAbstractButton *clicked = box.clickedButton();
        return clicked ? box.standardButton(clicked) : (box.escapeButton() ? box.standardButton(box.escapeButton()) : QMessageBox::NoButton);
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
