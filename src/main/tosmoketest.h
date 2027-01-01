// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QObject>
#include <functional>
#include <source_location>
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
 * TORA_TEST_USER, TORA_TEST_PASS, TORA_TEST_DSN (host:port/service).
 * "tora --smoke-test mysql" tests a MySQL server instead, with
 * TORA_TEST_MYSQL_USER, TORA_TEST_MYSQL_PASS, TORA_TEST_MYSQL_DSN
 * (host:port/database); the Oracle-only steps are left out.
 * "tora --smoke-test postgres" tests PostgreSQL in the same way, with
 * TORA_TEST_PG_USER, TORA_TEST_PG_PASS, TORA_TEST_PG_DSN.
 * Without them nothing is tested and the program ends with 77 (skipped).
 * One line is printed for each step; the program ends with 1 if one failed.
 */
class toSmokeTest : public QObject
{
        Q_OBJECT;
    public:
        explicit toSmokeTest(QMainWindow *window);

        /** Go through the steps, then end the program */
        void run();
        void runGuarded();

    private:
        void step(const QString &what, bool ok, const QString &detail = QString());
        /** A step on what TOra does with the server's state as it comes with
         * each answer (MySQL and MariaDB). Where the driver's client library
         * has no call for that state and the step fails, it says "not tested". */
        void stepOnServerState(const QString &what, bool ok, const QString &detail = QString());
        void wait(int milliseconds, const std::source_location &from = std::source_location::current());
        bool waitUntil(const std::function<bool()> &there, int seconds);
        bool waitIdle(toToolWidget *tool, int seconds);
        /** What stands in the way after a step: a dialog is noted and closed, a warning noted. False if TOra threw. */
        bool look(const QString &after);
        void picture(const QString &name);
        bool trigger(toToolWidget *tool, const QString &text);
        bool waitRan(toToolWidget *tool, int seconds = 30);
        bool waitQuiet(int seconds = 30);
        /** Every grid's rows read to their end, so that none of TOra's sessions
         *  holds a snapshot: a concurrent index build in PostgreSQL waits for those */
        void readGridsToEnd();
        bool waitForRows(toToolWidget *tool, int seconds, QStringList *firstRow = nullptr);
        /** Editing rows on the Data tab, on the table TORA_TEST_EDIT_TABLE
         * names (columns ID number primary key, NAME varchar2 not null, with
         * the rows 1 one, 2 two, 3 three): post, what another session sees,
         * rollback, commit, a row the database refuses, add and delete. It
         * leaves the table as it found it. Not run without that variable. */
        void editTest(class toBrowser *browser, const QString &table);
        /** MySQL, with TORA_TEST_EDIT_TABLE set: a table of its own,
         * TORA_EDIT_TYPES, made and dropped by the test, edited on the Data
         * tab: names that need backticks, quotes and backslashes, dates,
         * decimals, a value set to what it was, AUTO_INCREMENT */
        void editTypesTest(class toBrowser *browser);
        void editWholeTest(class toBrowser *browser);
        void recordFormAlone(bool chosenOnly);
        void recordFormStore(class toResultTableData *data, class toResultTableViewEdit *grid);
        void recordViewTest(class toBrowser *browser);
        void recordFormRefreshTest(class toBrowser *browser);
        void binaryNotTextTest(class toBrowser *browser);
        void editPasteTest(class toBrowser *browser);
        void memoNullTest(class toBrowser *browser);
        void keyTimeTest(class toBrowser *browser);
        void postWarningsTest(class toBrowser *browser);
        void postWarningsAlone();
        void readBackTest(class toBrowser *browser);
        void addedStaysTest(class toBrowser *browser);
        void afterPostTest(class toBrowser *browser);
        void refusedOnceTest(class toBrowser *browser);
        void readBackAlone();
        void keyTypesTest(class toBrowser *browser);
        void typedValuesTest(class toBrowser *browser);
        void addAfterEditTest(class toBrowser *browser);
        void addTwiceTest(class toBrowser *browser);
        void newRowDefaultsTest(class toBrowser *browser);
        void duplicateXmlTest(class toBrowser *browser);
        void duplicateStoredTest(class toBrowser *browser);
        void duplicateSourceTest(class toBrowser *browser);
        void duplicateAsShownTest(class toBrowser *browser);
        void keyMeetsTwoRowsTest(class toBrowser *browser);
        void duplicateKeyPartsTest(class toBrowser *browser);
        void deleteUnchosenTest(class toBrowser *browser);
        void dragOverCellsTest(class toBrowser *browser);
        void pageOfTableTest(class toBrowser *browser);
        void pageStaysTest(class toBrowser *browser);
        void postedElsewhereTest(class toBrowser *browser);
        void untouchedRowTest(class toBrowser *browser);
        void untouchedClickTest(class toBrowser *browser);
        void leftColumnSchemaTest();
        void plsqlSheetSchemaTest();
        void securityQuotaTest();
        void storageDialogTest();
        void keyChangedTest(class toBrowser *browser);
        void backslashModeTest(class toBrowser *browser);
        void extractRowsTest();
        void refreshAllPagesTest(class toBrowser *browser);
        void endElsewhereTest(class toBrowser *browser);
        void gridRefreshTest(class toBrowser *browser);
        void runAgainTest();
        void nullInNewRowTest(class toBrowser *browser);
        // an action that may ask: the button pressed, and what was asked (empty: nothing)
        QString answered(class QAction *action, const QString &button);
        void browserPage(class toBrowser *browser, const QString &text);
        bool browserPick(class toBrowser *browser, const QString &object);
        void commitWhileReadingTest(class toBrowser *browser);
        void recordNoKeyTest(class toBrowser *browser);
        void recordKeyBackTest(class toBrowser *browser);
        void changeCheckTest(class toBrowser *browser);
        void exactNamesTest(class toBrowser *browser);
        void exactTablesTest(class toBrowser *browser);
        void copyNullKeyTest(class toBrowser *browser);
        void ruleWritesRowsTest(class toBrowser *browser);
        void assistantKeyKindsTest(class toBrowser *browser);
        void assistantLongValueTest(class toBrowser *browser);
        void postReadsCommittedTest(class toBrowser *browser);
        void errorAtEventTest();
        void lostSessionTest(toBrowser *browser);
        void binaryKeyTest(class toBrowser *browser);
        void dataFailuresTest(class toBrowser *browser);
        /** With TORA_TEST_EDIT_TABLE set: a table of its own,
         * TORA_EXPORT_TEST, made and dropped by the test, with a column of
         * each kind and values that hold quotes, semicolons and line ends:
         * exported as SQL from the Data tab, emptied, and filled again by
         * running what was exported */
        void exportSqlTest(class toBrowser *browser);
        void importTest();
        void importNumbersTest();
        void importUndecidedTest();
        void importFormulaTest();
        void importWriterTest();
        void importDeadlockTest();
        void importSeveralTest();
        void importModeTest();
        void importTypesTest();
        void importSourceChangedTest();
        void importFileMendedTest();
        void importTableChangedTest();
        /** The table chosen in the Schema Browser and its rows on the Data
         * tab; false (and a failed step) if it does not come */
        bool openData(class toBrowser *browser, const QString &table, class toResultTableData *&data, class toResultTableViewEdit *&grid,
                      const QString &kind = QStringLiteral("Tables"));
        void rollBack(class toWorksheet *sheet);
        QString otherSession(const QString &sql);
        QString otherChange(const QString &sql);
        /** Oracle: the DBMS_DEBUG engine through a debug session, on a
         * procedure and a package of its own (TORA_DBG_SMOKE*), made,
         * compiled for debugging and dropped by the test: a breakpoint, the
         * values there (a collection's elements too), steps into and out of
         * the package, its variable, a changed value, output, Stop while
         * halted, and a run after it in the same session. Skipped without
         * DEBUG CONNECT SESSION. */
        void debuggerTest();
        void packageTest();
        void lookTest();
        void connectionsPanelTest();
        void filesPanelTest();
        void connectionTypeTest();
        void questionKeysTest();
        void assistantCopyTest();
        void assistantQueryTest();
        void assistantOneStatementTest();
        void assistantPlanGuardTest();
        void assistantOwnFilesTest();
        void assistantAsksTest();
        void mysqlOpenWorkTest();
        void schemaBeforeListTest();
        void schemaWhileListTest();
        void schemaHeldTest();
        void remarksTest();
        void loggedPasswordTest();
        void recordFormAssistantTest();
        void pgZoneTest();
        void assistantTriggerUndoTest();
        void assistantViewTriggerTest();
        void scriptEndTest();
        void leaveConnectionTest();
        void leaveConnectionDataTest();
        void describeOwnConnectionTest();
        class toConnection *otherConnection(const QString &schema, QString &why);
        void dropOtherConnection(class toConnection *other);
        void xmlTogetherTest();
        void assistantStopTest();
        void assistantLossTest();
        void assistantTypingTest();
        QStringList lossObjects();
        QString lossCleanUp();
        void expiredPasswordTest();
        void sqlTraceEdges(class toWorksheet *sheet);
        void sqlTraceClose(class toWorksheet *sheet, const QString &scenario);
        bool panelsApart(bool apart);
        void everyLookViewsTest();
        void auditTools();
        void oldToolsTest(class toBrowser *browser);
        void lookPictures();
        void terminalTest();
        void statusBarTest();
        void shot();
        void postgresBodyTest(class toBrowser *browser);
        void postgresEditorTest(class toWorksheet *sheet);
        void catalogRoleTest();
        void pgTransactionTest();
        void storeExportTest();
        void ownershipTest();
        void stopAtEndTest();
        void stopWordsTest();
        void sessionPagesTest();
        void lobLifeTest();
        void exitTest();
        bool debuggerJdwpTest(const QString &owner);
        void debuggerEngineTest(const QString &owner, bool jdwpWorks);
        void debuggerKeysTest(const QString &owner, bool jdwpWorks);
        void debuggerCloseTest(const QString &owner);
        void debuggerWindowTest(const QString &owner);
        void debuggerEditorTest(const QString &owner, bool jdwpWorks);
        /** TORA_HELP_PICTURES=<folder>: the pictures of the help manual, of
         * TORA_HELP_TABLE (EMPLOYEES if not given) */
        void helpPictures(class toWorksheet *sheet, class toBrowser *browser, const QString &folder);

        void watch();

        // run() goes on in these, and they share what it found
        void runPart2();
        void runPart3();
        void runPart4();
        void runPart5();
        void runPart6();
        void runPart7();
        void runPart8();
        bool m_alive = false;
        toWorksheet *m_sheet = nullptr;
        toBrowser *m_browser = nullptr;
        QString m_editTable;
        QMainWindow *m_window;
        // what the step under way is, for a dialog that opens during it; and whether TOra threw
        QString m_doing;
        bool m_thrown = false;
        bool m_answersOwn = false;      // a step answers every question it raises itself
        bool m_answersFormat = false;   // a step answers the Copy or Export dialog itself
        // dialogs that belong to a step and are no failure: the offer to build the local index
        int m_expected = 0;
        toConnection *m_connection = nullptr;
        QString m_seen;  // what a window said, for a step's detail
        QString m_awaited;   // text of a warning the step in hand waits for
        int m_failed = 0, m_steps = 0;
        bool m_mysql = false;  // testing against MySQL, not Oracle
        int m_stateTold = -1;  // MySQL: the client library tells the server's state (-1: not asked yet)
        bool m_pg = false;     // testing against PostgreSQL
        bool m_oracle = true;  // neither
};
