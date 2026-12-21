// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include "core/totool.h"
#include "widgets/totoolwidget.h"
#include "debugger/todebugcall.h"

#include <QtCore/QElapsedTimer>
#include <QtCore/QPointer>
#include <QtCore/QSharedPointer>

class QAction;
class QCloseEvent;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;
class toConnectionSubLoan;
class toEventQuery;
class toSqlText;

/** Runs one procedure or function with values typed into a grid and shows
 * what it gave back and what it wrote with DBMS_OUTPUT; Debug hands the
 * same routine to the PL/SQL Debugger. One tab a routine.
 *
 * The call is a block made from the routine's parameters (toDebugCallBlock);
 * the user may change it, and it is then theirs until they ask for the made
 * one again. For a parameter with a default, "Default" leaves it out of the
 * call, "NULL" passes a null, "Value" what is typed.
 *
 * The tab has a session of its own, taken at the first run and kept: what a
 * run changes stays uncommitted until Commit or Rollback here, and closing
 * the tab asks. Nothing waits on the database in the UI thread but those
 * two and the taking of the session.
 */
class toRoutineTest : public toToolWidget
{
        Q_OBJECT;
    public:
        toRoutineTest(QWidget *parent, toConnection &connection);
        ~toRoutineTest() override;

        /** The tab of this routine on the connection, a new one if there is none.
         * @param package empty for a routine on its own
         * @return nullptr with a status message when a new tab cannot be made */
        static toRoutineTest *open(toConnection &connection, const QString &owner, const QString &package, const QString &name);

        /** Asks which routine of a package to test, then opens its tab */
        static void choose(toConnection &connection, const QString &owner, const QString &package);

        void setRoutine(const QString &owner, const QString &package, const QString &name);

    public slots:
        void slotWindowActivated(toToolWidget *) override {}

    protected:
        void closeEvent(QCloseEvent *event) override;

    private:
        /** Whether the tab may go: no run under way, and what its runs changed ended one way or the other */
        bool mayClose();
        enum Step { Idle, Reading, Enabling, Calling, Output, Asking };
        const toDebugRoutine *routine() const;
        void showOverload(int index);
        void remake();
        QStringList omitted() const;
        void remember() const;
        QString settingsGroup() const;
        void run();
        void stop();
        void debug();
        void next(Step step);
        void called(const QString &error, const QList<QPair<bool, QString>> &values, const QList<toDebugBindRef> &binds);
        void finish(const QString &error);
        void endTransaction(bool commit);
        void busy(bool running);
        void say(const QString &text, bool bad = false);
        QString routineText() const;

        QAction *RunAct, *DebugAct, *StopAct, *CommitAct, *RollbackAct;
        QLabel *Name, *OverloadLabel, *ScriptState, *RunCount, *Said, *Foot, *Hint;
        QComboBox *Overloads;
        QTableWidget *Grid, *Results;
        toSqlText *Script;
        QPlainTextEdit *Out;
        QPushButton *EditScript, *Reset;

        QString Owner, Package, Routine;
        QList<toDebugRoutine> Routines;
        int Overload = 0;
        bool Edited = false, Remaking = false, Dirty = false, Stopping = false;
        int Runs = 0;
        Step At = Idle;
        QSharedPointer<toConnectionSubLoan> Session;
        QPointer<toEventQuery> Query;
        QElapsedTimer Took;
        qint64 TookMs = 0;
        QString CallError;
        // which call an answer from the thread belongs to
        quint64 CallSerial = 0;
};
