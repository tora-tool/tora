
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

#pragma once

#include <QtWidgets/QWidget>

/** A terminal in a widget, running one program. TOra's own interface to
 * whatever draws it, so that the widget behind it can change: today
 * QTermWidget, where that exists (not on Windows).
 */
class toTerminal : public QWidget
{
        Q_OBJECT;
    public:
        /** Whether this build can show a terminal */
        static bool available();
        /** A terminal, or null if there is none in this build */
        static toTerminal *create(QWidget *parent);

        /** Start the program. @param environment all of it, NAME=value */
        virtual void start(const QString &program, const QStringList &arguments, const QStringList &environment,
                           const QString &workingDirectory) = 0;

        /** Light letters on a dark ground, or dark on light. Programs made
         * for terminals choose their colors for a dark one unless told
         * otherwise, so that is what a terminal starts with. */
        virtual void setDark(bool dark) = 0;

    signals:
        /** The program has ended */
        void finished();

    protected:
        explicit toTerminal(QWidget *parent) : QWidget(parent) {}
};
