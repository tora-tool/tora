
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
 * as published by the Free Software Foundation;  only version 3 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * https://www.gnu.org/licenses/.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#ifndef TOWORKSPACE_H
#define TOWORKSPACE_H

#include "core/tosingleton.h"

#include <QWidget>
#include <QtCore/QMap>

// Complete types for the signatures moc generates code for
Q_MOC_INCLUDE("widgets/totoolwidget.h")

class toToolWidget;

class QTabBar;
class QLabel;
class QStackedWidget;

/**
 * This widget is a replacement for buggy QMdiArea
 */
class toWorkSpace : public QWidget
{
        Q_OBJECT;

        struct ToolIndex
        {
            int TabBarIndex;
            int WidgetIndex;
        };
        typedef QMap<toToolWidget*, ToolIndex> ToolWindowsRegistry;

    public:
        toWorkSpace(QWidget *parent = NULL);

        void addToolWidget(toToolWidget*);

        bool closeToolWidget(toToolWidget*);

        void closeAllToolWidgets();

        QList<toToolWidget*> toolWindowList() const;

        toToolWidget* currentTool() const;

        void setCurrentTool(toToolWidget*);

    signals:
        void activeToolChaged(toToolWidget*);
    private slots:
        void slotCurrentIndexChanged(int);
        void slotTabMoved(int from, int to);
        void slotTabCloseRequested(int);
        void slotToolCaptionChanged(QWidget*);

    private:
        // The tabs say what a window is, in few words: the connection is
        // named on them only while windows of several are open; the whole
        // title is the tab's tooltip.
        void retitle();
        QTabBar *m_tabBar;
#if defined(TORA_EXPERIMENTAL)
        QLabel *m_label;
#endif
        QStackedWidget *m_stackedWidget;
        ToolWindowsRegistry m_toolsRegistry;
        toToolWidget *m_lastWidget;
};

/* The singleton does not control the lifetime of this widget. It is deleted by it's parent widget - if any */
typedef toSingleton<toWorkSpace, toSingletonNoDestroy> toWorkSpaceSingle;

#endif
