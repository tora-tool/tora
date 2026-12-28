// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtWidgets/QWidget>

/** A terminal in a widget, running one program. TOra's own interface to
 * whatever draws it, so that the widget behind it can change: QTermWidget
 * where that exists, on Windows TOra's own (toTerminalView over a pseudo
 * console).
 */
class toTerminal : public QWidget
{
        Q_OBJECT;
    public:
        /** Whether this build, on this system, can show a terminal */
        static bool available();
        /** A terminal, or null if there is none */
        static toTerminal *create(QWidget *parent);

        /** Start the program. @param environment all of it, NAME=value */
        virtual void start(const QString &program, const QStringList &arguments, const QStringList &environment,
                           const QString &workingDirectory) = 0;

        /** Light letters on a dark ground, or dark on light. Programs made
         * for terminals choose their colors for a dark one unless told
         * otherwise, so that is what a terminal starts with. */
        virtual void setDark(bool dark) = 0;

        /** Let go of the terminal: it is hidden, its program is ended, and the terminal
         * deletes itself when the program is gone. Nothing is waited for, and finished()
         * is not sent for this end. */
        virtual void retire()
        {
            deleteLater();
        }

    signals:
        /** The program has ended */
        void finished();

    protected:
        explicit toTerminal(QWidget *parent) : QWidget(parent) {}
};
