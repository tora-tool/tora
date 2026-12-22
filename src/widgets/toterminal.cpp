// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "widgets/toterminal.h"

#ifdef TORA_HAVE_QTERMWIDGET

#include <QtGui/QFontDatabase>
#include <QtGui/QFontMetricsF>
#include <QtGui/QClipboard>
#include <QtGui/QGuiApplication>
#include <QtGui/QKeyEvent>
#include <QtWidgets/QMenu>
#include <QtWidgets/QVBoxLayout>

#include <qtermwidget6/qtermwidget.h>

namespace
{
    class QTermTerminal : public toTerminal
    {
        public:
            explicit QTermTerminal(QWidget *parent)
                : toTerminal(parent)
                , m_widget(new QTermWidget(0, this)) // 0: nothing is started yet
            {
                QVBoxLayout *layout = new QVBoxLayout(this);
                layout->setContentsMargins(0, 0, 0, 0);
                layout->addWidget(m_widget);
                setFocusProxy(m_widget);

                // Terminal cells use whole pixels. Request full hinting and use
                // color alone for bold when font weights differ in width.
                QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
                font.setHintingPreference(QFont::PreferFullHinting);
                font.setKerning(false);
                m_widget->setTerminalFont(font);
                QFont bold = font;
                bold.setBold(true);
                const QString sample(80, 'm');
                if (qAbs(QFontMetricsF(font).horizontalAdvance(sample) - QFontMetricsF(bold).horizontalAdvance(sample)) > 0.5)
                    m_widget->setBoldIntense(false);
                m_widget->setScrollBarPosition(QTermWidget::ScrollBarRight);
                m_widget->setHistorySize(10000);
                // it would close the window it is in when its program ends
                m_widget->setAutoClose(false);
                m_widget->setBlinkingCursor(true);
                m_widget->setTerminalSizeHint(false);
                setDark(true);

                // Reserve Ctrl+C for the terminal process. Handle copy and paste
                // from the widget's key events because it consumes shortcuts.
                connect(m_widget, &QTermWidget::termKeyPressed, this, [this](QKeyEvent *event)
                {
                    const Qt::KeyboardModifiers modifiers = event->modifiers() & ~Qt::KeypadModifier;
                    if (modifiers == (Qt::ControlModifier | Qt::ShiftModifier) && event->key() == Qt::Key_C)
                        m_widget->copyClipboard();
                    else if ((modifiers == (Qt::ControlModifier | Qt::ShiftModifier) && event->key() == Qt::Key_V)
                             || (modifiers == Qt::ShiftModifier && event->key() == Qt::Key_Insert))
                        m_widget->pasteClipboard();
                });
                // and a menu on the right mouse button
                m_widget->setContextMenuPolicy(Qt::CustomContextMenu);
                connect(m_widget, &QWidget::customContextMenuRequested, this, [this](const QPoint &at)
                {
                    QMenu menu(this);
                    QAction *copy = menu.addAction(tr("&Copy"), m_widget, &QTermWidget::copyClipboard);
                    copy->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C));
                    copy->setEnabled(!m_widget->selectedText().isEmpty());
                    QAction *paste = menu.addAction(tr("&Paste"), m_widget, &QTermWidget::pasteClipboard);
                    paste->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V));
                    paste->setEnabled(!QGuiApplication::clipboard()->text().isEmpty());
                    menu.addSeparator();
                    menu.addAction(tr("Copy &all that is on the screen"), this, [this]()
                    {
                        // from the first line kept to the last on the screen
                        m_widget->setSelectionStart(0, 0);
                        m_widget->setSelectionEnd(m_widget->historyLinesCount() + m_widget->screenLinesCount() - 1, m_widget->screenColumnsCount() - 1);
                        m_widget->copyClipboard();
                    });
                    menu.addSeparator();
                    QAction *hint = menu.addAction(tr("Select with the mouse; hold Shift if the program takes the mouse itself"));
                    hint->setEnabled(false);
                    menu.exec(m_widget->mapToGlobal(at));
                });
                connect(m_widget, &QTermWidget::finished, this, &toTerminal::finished);
            }

            void start(const QString &program, const QStringList &arguments, const QStringList &environment,
                       const QString &workingDirectory) override
            {
                m_widget->setShellProgram(program);
                m_widget->setArgs(arguments);
                m_widget->setEnvironment(environment);
                m_widget->setWorkingDirectory(workingDirectory);
                m_widget->startShellProgram();
                m_widget->setFocus();
            }

            void setDark(bool dark) override
            {
                const QStringList schemes = QTermWidget::availableColorSchemes();
                for (const char *scheme : dark ? std::initializer_list<const char*> { "BreezeModified", "Linux", "WhiteOnBlack" }
                                               : std::initializer_list<const char*> { "BlackOnWhite", "BlackOnLightYellow" })
                    if (schemes.contains(QLatin1String(scheme)))
                    {
                        m_widget->setColorScheme(QLatin1String(scheme));
                        break;
                    }
            }

        private:
            QTermWidget *m_widget;
    };
}

bool toTerminal::available()
{
    return true;
}

toTerminal *toTerminal::create(QWidget *parent)
{
    return new QTermTerminal(parent);
}

#elif defined(TORA_HAVE_CONPTY)

#include "widgets/toterminalconpty.h"
#include "widgets/toterminalview.h"

#include <QtCore/QTimer>
#include <QtGui/QClipboard>
#include <QtGui/QGuiApplication>
#include <QtWidgets/QMenu>
#include <QtWidgets/QVBoxLayout>

namespace
{
    // Windows: TOra's own view over a pseudo console (docs/WINDOWS-TERMINAL.md)
    class ConsoleTerminal : public toTerminal
    {
        public:
            explicit ConsoleTerminal(QWidget *parent)
                : toTerminal(parent)
                , m_view(new toTerminalView(this))
            {
                QVBoxLayout *layout = new QVBoxLayout(this);
                layout->setContentsMargins(0, 0, 0, 0);
                layout->addWidget(m_view);
                setFocusProxy(m_view);
                m_view->setObjectName("terminalView");

                m_view->setContextMenuPolicy(Qt::CustomContextMenu);
                connect(m_view, &QWidget::customContextMenuRequested, this, [this](const QPoint &at)
                {
                    QMenu menu(this);
                    QAction *copy = menu.addAction(tr("&Copy"), m_view, &toTerminalView::copy);
                    copy->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C));
                    copy->setEnabled(m_view->hasSelection());
                    QAction *paste = menu.addAction(tr("&Paste"), m_view, &toTerminalView::paste);
                    paste->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V));
                    paste->setEnabled(!QGuiApplication::clipboard()->text().isEmpty());
                    menu.addSeparator();
                    menu.addAction(tr("Copy &all that is on the screen"), m_view, &toTerminalView::copyAll);
                    menu.addSeparator();
                    QAction *hint = menu.addAction(tr("Select with the mouse; hold Shift if the program takes the mouse itself"));
                    hint->setEnabled(false);
                    menu.exec(m_view->viewport()->mapToGlobal(at));
                });
                connect(m_view, &toTerminalView::sized, this, [this](int columns, int rows)
                {
                    if (m_program)
                        m_program->resize(columns, rows);
                    else if (m_waiting)
                        begin();
                });
            }

            void start(const QString &program, const QStringList &arguments, const QStringList &environment,
                       const QString &workingDirectory) override
            {
                if (m_program || m_waiting)
                    return;
                m_file = program;
                m_arguments = arguments;
                m_environment = environment;
                m_folder = workingDirectory;
                m_waiting = true;
                // The program is told the size of its screen when it starts.
                // A terminal that was just made has none yet: it starts when
                // it has been laid out, or after a moment as it is.
                if (m_view->isVisible() && m_view->viewport()->width() > 100)
                    begin();
                else
                    QTimer::singleShot(300, this, [this]()
                    {
                        if (m_waiting)
                            begin();
                    });
                m_view->setFocus();
            }

            void setDark(bool dark) override
            {
                m_view->setDark(dark);
            }

        private:
            void begin()
            {
                m_waiting = false;
                m_program = new toTerminalConPty(this);
                connect(m_program, &toTerminalConPty::readyRead, this, &ConsoleTerminal::drain);
                connect(m_view, &toTerminalView::typed, m_program, &toTerminalConPty::write);
                QString problem;
                if (!m_program->start(m_file, m_arguments, m_environment, m_folder, m_view->columns(), m_view->rows(), &problem))
                    // stays to be read; closing the terminal is the user's
                    m_view->feed(("\x1b[31m" + tr("%1 could not be started: %2").arg(m_file, problem) + "\x1b[0m\r\n").toUtf8());
                // which program this is, for a test that looks whether it is gone
                m_view->setProperty("processId", qulonglong(m_program->processId()));
            }

            // A part at a time, so that a program that writes without end
            // leaves the window usable
            void drain()
            {
                m_view->feed(m_program->take(64 * 1024));
                if (m_program->pending())
                    QTimer::singleShot(0, this, &ConsoleTerminal::drain);
                else if (m_program->ended() && !m_over)
                {
                    m_over = true;
                    emit finished();
                }
            }

            toTerminalView *m_view;
            toTerminalConPty *m_program = nullptr;
            QString m_file, m_folder;
            QStringList m_arguments, m_environment;
            bool m_waiting = false, m_over = false;
    };
}

bool toTerminal::available()
{
    return toTerminalConPty::available();
}

toTerminal *toTerminal::create(QWidget *parent)
{
    return available() ? new ConsoleTerminal(parent) : nullptr;
}

#else

bool toTerminal::available()
{
    return false;
}

toTerminal *toTerminal::create(QWidget *)
{
    return nullptr;
}

#endif
