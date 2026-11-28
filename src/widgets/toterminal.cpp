
/* BEGIN_COMMON_COPYRIGHT_HEADER
 *
 * TOra - An Oracle Toolkit for DBA's and developers
 *
 * Shared/mixed copyright is held throughout files in this product
 *
 * Portions Copyright (C) 2000-2001 Underscore AB
 * Portions Copyright (C) 2003-2005 Quest Software, Inc.
 * Portions Copyright (C) 2004-2013 Numerous Other Contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation;  only version 2 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.txt.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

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

                // The widget puts every character into a cell of a whole
                // number of pixels. A font whose letters are a fraction
                // wider runs over what follows, so it is asked for with
                // full hinting; and if bold is not as wide as regular,
                // bold is shown by color alone.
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

                // Copy and paste. Ctrl+C alone belongs to the program in the
                // terminal, so the keys are those of every terminal:
                // Ctrl+Shift+C and Ctrl+Shift+V, and Shift+Insert. The
                // widget keeps its keys from shortcuts, so they are taken
                // from what it reports as pressed.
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
