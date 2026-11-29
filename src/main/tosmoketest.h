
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

#include <QtCore/QObject>
#include <QtCore/QStringList>

class QMainWindow;
class toConnection;
class toToolWidget;

/** "tora --smoke-test": the program goes through itself against a real
 * database and says what broke. It connects, opens every tool, runs a
 * query in the SQL Editor, explains it, and opens a table's data in the
 * Schema Browser; after each step it looks for a dialog that should not be
 * there, a warning, an exception. It reads only.
 *
 * The login comes from the environment and is never printed:
 * TORA_SMOKE_USER, TORA_SMOKE_PASS, TORA_SMOKE_DSN (host:port/service),
 * each falling back to OUAF_ORA_USER, OUAF_ORA_PASS, OUAF_ORA_DSN.
 * One line is printed for each step; the program ends with 1 if one failed.
 */
class toSmokeTest : public QObject
{
        Q_OBJECT;
    public:
        explicit toSmokeTest(QMainWindow *window);

        /** Go through the steps, then end the program */
        void run();

    private:
        void step(const QString &what, bool ok, const QString &detail = QString());
        void wait(int milliseconds);
        /** What stands in the way after a step: a dialog is noted and closed, a warning noted. False if TOra threw. */
        bool look(const QString &after);
        bool trigger(toToolWidget *tool, const QString &text);
        bool waitForRows(toToolWidget *tool, int seconds, QStringList *firstRow = nullptr);
        /** Editing rows on the Data tab, on the table TORA_SMOKE_EDIT_TABLE
         * names (columns ID number primary key, NAME varchar2 not null, with
         * the rows 1 one, 2 two, 3 three): post, what another session sees,
         * rollback, commit, a row the database refuses, add and delete. It
         * leaves the table as it found it. Not run without that variable. */
        void editTest(class toBrowser *browser, const QString &table);
        QString otherSession(const QString &sql);

        void watch();

        QMainWindow *m_window;
        // what the step under way is, for a dialog that opens during it; and whether TOra threw
        QString m_doing;
        bool m_thrown = false;
        // dialogs that belong to a step and are no failure: the offer to build the local index
        int m_expected = 0;
        toConnection *m_connection = nullptr;
        int m_failed = 0, m_steps = 0;
};
