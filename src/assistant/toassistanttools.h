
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

#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QList>
#include <QtCore/QString>
#include <QtCore/QStringList>

#include <functional>

class toMetadataIndex;

/* The tools of the AI assistant.
 *
 * An agent that assists in TOra sees the database through these tools and
 * through nothing else. Most are lookups: code here with statements that are
 * fixed, where what the agent supplies are names and numbers, which are
 * bound, never text that becomes part of a statement. explain_plan explains
 * the statement the user has in the editor, and sample_rows reads from a
 * table whose name has been checked letter by letter.
 *
 * Three tools take SQL the agent wrote, each with its own guard:
 * - run_query runs one query, and only a query (see classify), in a
 *   transaction that is read only;
 * - execute_statement hands a statement that changes something to the
 *   user, who is shown it and decides; it runs in the user's session and
 *   is not committed for them. COMMIT and ROLLBACK are never run;
 * - write_editor puts code into the editor and runs nothing.
 *
 * No statement here reads AWR, ASH or the DBA_HIST views, which need the
 * Diagnostics or Tuning Pack of Oracle; tests/assistanttoolstest.cpp checks
 * that, and that the tools are exactly those of the list it holds.
 *
 * The tools do not know toConnection or the editor. They ask for what they
 * need through toAssistantContext, so that a test can stand in for the
 * database.
 */

/** A statement a tool may run */
struct toAssistantStatement
{
    const char *id;
    const char *sql;
    /** Names for the columns of its result, separated by spaces, as the tool's result gives them */
    const char *columns;
    /** Changes something: only the statements around EXPLAIN PLAN do, in a transaction that is rolled back */
    bool writes;
};

/** What a tool needs of its surroundings */
class toAssistantContext
{
    public:
        virtual ~toAssistantContext() {}

        struct Rows
        {
            bool ok = true;
            /** The error of the database, with its ORA number, if not ok */
            QString error;
            QList<QStringList> rows;
            /** There were more rows than asked for */
            bool truncated = false;
            /** The names of the columns, where the statement is not one of the tools' own */
            QStringList columns;
        };

        /** What became of a statement that changes something */
        struct Outcome
        {
            /** The user was shown the statement and said no */
            bool declined = false;
            /** It ran without an error */
            bool ran = false;
            /** What the database said: the rows changed, or the error */
            QString message;
        };

        /** The user lets the assistant see rows of this connection's tables.
         * If not, run_query gives the columns, the number of rows and the
         * plan of a query, and no row. */
        virtual bool rowsAllowed() const
        {
            return true;
        }
        /** The user lets the assistant ask to change data and objects on
         * this connection. If not, execute_statement is refused outright. */
        virtual bool changesAllowed() const
        {
            return true;
        }

        /** Run a query the agent wrote, in a transaction that is read only,
         * so that nothing can be changed through it, and hand over at most
         * maxRows rows with the names of their columns. In a session of its
         * own, never the user's: a transaction can be made read only at its
         * start alone. A query that runs longer than timeoutSeconds is
         * canceled. */
        virtual void runQuery(const QString &sql, int maxRows, int timeoutSeconds, std::function<void(const Rows &)> done)
        {
            Q_UNUSED(sql);
            Q_UNUSED(maxRows);
            Q_UNUSED(timeoutSeconds);
            Rows rows;
            rows.ok = false;
            rows.error = "queries cannot be run here";
            done(rows);
        }

        /** A statement the agent wrote that changes data or objects: show
         * it to the user with what kind of statement it is, and run it in
         * the user's own session only if they say so. It is never
         * committed for them.
         * @param kind from toAssistantTools::classify */
        virtual void runWithConsent(const QString &sql, int kind, const QString &reason, std::function<void(const Outcome &)> done)
        {
            Q_UNUSED(sql);
            Q_UNUSED(kind);
            Q_UNUSED(reason);
            Outcome outcome;
            outcome.message = "statements cannot be run here";
            done(outcome);
        }

        /** Run a statement in the session of the worksheet and hand over
         * its rows, at most maxRows of them. statementText is the
         * statement's sql unless the tool had to complete it (EXPLAIN PLAN
         * for the editor's statement, sample_rows for a checked table name).
         */
        virtual void run(const toAssistantStatement &statement, const QString &statementText, const QStringList &binds,
                         int maxRows, std::function<void(const Rows &)> done) = 0;

        /** The schema that names without one are looked up in */
        virtual QString currentSchema() const = 0;

        /** The statement at the cursor of the active editor, or its selection */
        virtual QString editorStatement() const = 0;

        /** The whole text of the active editor, and what is selected in it; empty if there is none */
        virtual QString editorText() const
        {
            return QString();
        }
        virtual QString editorSelection() const
        {
            return QString();
        }
        /** The connection of the session, as the user knows it: user and database, never a password */
        virtual QString connectionLabel() const
        {
            return QString();
        }

        /** Put SQL into the editor as a new block for the user to look at
         * and run. False if there is no editor to put it in. */
        virtual bool proposeSql(const QString &sql, const QString &note) = 0;

        /** Whether the user has allowed rows of tables to be read for this connection */
        virtual bool sampleRowsAllowed() const = 0;

        /** Whether the session has uncommitted changes */
        virtual bool hasTransaction() const = 0;

        /** The local index of the connection's database, if it has one.
         * What a tool finds there it takes from there in place of asking
         * the database: the index is the one catalog of completion and the
         * assistant. */
        virtual const toMetadataIndex *index() const
        {
            return nullptr;
        }
};

struct toAssistantTool
{
    QString name;
    /** For the model: what the tool is for and what it returns */
    QString description;
    /** The JSON schema of its input */
    QJsonObject inputSchema;
    bool enabledByDefault = true;
    /** The ids of the statements it may run */
    QStringList statements;
    /** Runs the tool. The result is an object; a tool that could not do
     * its work returns {"error": "..."} and never throws. */
    std::function<void(const QJsonObject &input, toAssistantContext &context, std::function<void(const QJsonObject &)> done)> run;
};

namespace toAssistantTools
{
    /** Every tool there is */
    const QList<toAssistantTool> &all();

    /** The tool of a name, or null */
    const toAssistantTool *find(const QString &name);

    /** Every statement a tool may run */
    const QList<toAssistantStatement> &statements();

    /** The statement of an id, or null */
    const toAssistantStatement *statement(const QString &id);

    /** What a model is told about its place in TOra: what it can and cannot
     * do there. The same for every agent and service. */
    QString instructions();
    /** What it is told of the connection: a name for it (never a connect
     * string), the kind and version of the database, the current schema */
    QString connectionFacts(const QString &alias, const QString &database, const QString &currentSchema);

    /** What kind of statement the agent wants run */
    enum Kind
    {
        Empty,
        Query,       // SELECT, or WITH without PL/SQL in it: run_query
        Change,      // INSERT, UPDATE, DELETE, MERGE: can be rolled back
        Definition,  // DDL and everything else: Oracle commits it at once
        Block,       // PL/SQL: may do anything
        Transaction, // COMMIT, ROLLBACK, SAVEPOINT, SET TRANSACTION: the user's alone, never run
        Several      // more than one statement: not run
    };
    /** Looks at how the statement begins; comments in front are skipped */
    Kind classify(const QString &sql);
    /** A query that locks the rows it reads: SELECT ... FOR UPDATE */
    bool locksRows(const QString &sql);
    /** What in a statement can end the user's transaction behind their
     * back, each as a few words for the user: COMMIT, ROLLBACK, EXECUTE
     * IMMEDIATE, a database link, a call of a procedure. Empty if nothing
     * of the kind is seen; which is no proof that there is none. */
    QStringList mayCommit(const QString &sql);

    /** A statement of a tool has its values as :1, :2 and so on, each maybe
     * more than once. Oracle's interface here wants every place named apart
     * and typed: this gives the statement so, and the values in the order
     * of the places. What is in quotes is left alone.
     */
    QString positionalBinds(const QString &sql, const QStringList &binds, QStringList &values);

    /** Whether text is one name of the database: letters, digits, _ $ #,
     * or anything but a double quote between double quotes */
    bool isIdentifier(const QString &text);
}
