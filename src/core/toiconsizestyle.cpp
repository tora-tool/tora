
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



#include "core/toiconsizestyle.h"
#include "core/toconfiguration.h"
#include "core/toglobalconfiguration.h"

#include <QApplication>
#include <QMainWindow>
#include <QProxyStyle>
#include <QStyleFactory>
#include "core/toicons.h"
#include "core/totoolbarlabels.h"

#include <QAction>
#include <QActionEvent>
#include <QTabBar>
#include <QToolBar>

namespace
{
    class toIconSizeProxy : public QProxyStyle
    {
        public:
            explicit toIconSizeProxy(const QString &key)
                : QProxyStyle(key)
                , m_extent(toIconSizeStyle::toolbarIconExtent())
            {
                static const Qt::ToolButtonStyle styles[] = { Qt::ToolButtonIconOnly, Qt::ToolButtonTextBesideIcon, Qt::ToolButtonTextUnderIcon };
                m_buttons = styles[qBound(0, toConfigurationNewSingle::Instance().option(ToConfiguration::Global::ToolbarTextInt).toInt(), 2)];
            }

            // Every toolbar, whoever made it, shows its buttons as the
            // preference says; a new style object polishes them all again.
            void polish(QWidget *widget) override
            {
                QProxyStyle::polish(widget);
                if (QToolBar *toolbar = qobject_cast<QToolBar*>(widget))
                {
                    if (toolbar->toolButtonStyle() != m_buttons)
                        toolbar->setToolButtonStyle(m_buttons);
                    // The words of a button are one or two; the sentence an
                    // action was made with stays its tooltip.
                    for (QAction *action : toolbar->actions())
                        shorten(action);
                    toolbar->removeEventFilter(this);
                    toolbar->installEventFilter(this);
                }
            }
            using QProxyStyle::polish;

            bool eventFilter(QObject *watched, QEvent *event) override
            {
                if (event->type() == QEvent::ActionAdded && qobject_cast<QToolBar*>(watched))
                    shorten(static_cast<QActionEvent*>(event)->action());
                return QProxyStyle::eventFilter(watched, event);
            }

            int pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const override
            {
                if (metric == PM_ToolBarIconSize)
                    return m_extent;
                // The tab bars of docked windows, which belong to the main window
                // (or to a floating group of docks); other tab bars keep their size
                if (metric == PM_TabBarIconSize && qobject_cast<const QTabBar*>(widget) && widget->parentWidget()
                        && (qobject_cast<const QMainWindow*>(widget->parentWidget())
                            || widget->parentWidget()->inherits("QDockWidgetGroupWindow")))
                    return m_extent;
                return QProxyStyle::pixelMetric(metric, option, widget);
            }

        private:
            static void shorten(QAction *action)
            {
                if (!action || action->isSeparator())
                    return;
                const QString tip = action->toolTip();   // made from the text unless set
                const QString words = toToolbarLabels::shown(action->iconText(), toIcons::name(action->icon()));
                if (words != action->iconText())
                {
                    action->setIconText(words);
                    action->setToolTip(tip);
                }
            }

            const int m_extent;
            Qt::ToolButtonStyle m_buttons;
    };
}

int toIconSizeStyle::toolbarIconExtent()
{
    static const int extents[] = { 16, 24, 32 };
    const int index = toConfigurationNewSingle::Instance().option(ToConfiguration::Global::ToolbarIconSizeInt).toInt();
    return extents[qBound(0, index, 2)];
}

bool toIconSizeStyle::setStyle(const QString &name)
{
    QString key = name;
    if (key.isEmpty())
    {
        const QStyle *current = QApplication::style();
        if (const QProxyStyle *proxy = qobject_cast<const QProxyStyle*>(current))
            current = proxy->baseStyle();
        key = current->name();
    }
    if (!QStyleFactory::keys().contains(key, Qt::CaseInsensitive))
        return false;

    // A new style object, so that every widget is told the style changed and
    // toolbars take the new icon size
    QApplication::setStyle(new toIconSizeProxy(key));
    return true;
}
