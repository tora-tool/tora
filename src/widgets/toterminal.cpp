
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
#include <QtGui/QPalette>
#include <QtGui/QShortcut>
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
                // light or dark, as the rest of the program
                const bool dark = palette().color(QPalette::Window).lightness() < 128;
                const QStringList schemes = QTermWidget::availableColorSchemes();
                for (const char *scheme : dark ? std::initializer_list<const char*> { "Breeze", "Linux", "WhiteOnBlack" }
                                               : std::initializer_list<const char*> { "BlackOnWhite", "BlackOnLightYellow" })
                    if (schemes.contains(QLatin1String(scheme)))
                    {
                        m_widget->setColorScheme(QLatin1String(scheme));
                        break;
                    }

                // the keys of every terminal; Ctrl+C alone belongs to the program
                QShortcut *copy = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C), m_widget, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
                connect(copy, &QShortcut::activated, m_widget, &QTermWidget::copyClipboard);
                QShortcut *paste = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V), m_widget, nullptr, nullptr, Qt::WidgetWithChildrenShortcut);
                connect(paste, &QShortcut::activated, m_widget, &QTermWidget::pasteClipboard);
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
