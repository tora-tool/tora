// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams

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
