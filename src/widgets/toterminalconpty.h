// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QObject>
#include <QtCore/QStringList>

#include <memory>

/** A program under a pseudo console of Windows (ConPTY). Windows only.
 *
 * The object lives on the thread that made it and never waits there: pipes
 * are read and written by threads of its own, and when it is destroyed
 * while the program runs, the ending is done by another thread. How the
 * program ends in every case is in docs/WINDOWS-TERMINAL.md.
 */
class toTerminalConPty : public QObject
{
        Q_OBJECT;
    public:
        /** Whether this Windows has pseudo consoles (10 1809 and later) */
        static bool available();

        explicit toTerminalConPty(QObject *parent = nullptr);
        ~toTerminalConPty() override;

        /** Start the program; once per object.
         * @param environment all of it, NAME=value; empty: this process's own
         * @return false, with the reason in problem, if it did not start */
        bool start(const QString &program, const QStringList &arguments, const QStringList &environment, const QString &workingDirectory,
                   int columns, int rows, QString *problem);

        /** For the program to read. Never waits. */
        void write(const QByteArray &bytes);
        void resize(int columns, int rows);

        /** What the program wrote and was not taken yet, most bytes of it */
        QByteArray take(int most);
        bool pending() const;
        /** The program is over and all it wrote was taken */
        bool ended() const;
        /** The program's process id, 0 before the start */
        qint64 processId() const;

        /** The command line Windows is given for a program and its arguments */
        static QString commandLine(const QString &program, const QStringList &arguments);

    signals:
        /** There is something to take, or the program has ended */
        void readyRead();

    protected:
        bool event(QEvent *event) override;

    private:
        struct Shared;
        std::shared_ptr<Shared> Run;
        QObject *Exited = nullptr;
};
