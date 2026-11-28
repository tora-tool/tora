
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

#include "assistant/toassistantmcp.h"

#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QSharedPointer>

class toConnection;
class toConnectionSubLoan;
class toWorksheet;

/** What the user lets the assistant do on a connection; kept in the
 * settings for the user and database of the connection.
 *
 * A connection the user has marked as production starts with both
 * switched off: no rows are shown to the assistant and it may not ask to
 * change anything, until the user says otherwise.
 */
struct toAssistantPermissions
{
    bool production = false;
    bool readRows = true;
    bool changeData = true;

    static toAssistantPermissions of(const toConnection &connection);
    void store(const toConnection &connection) const;
};

/** What the assistant's tools work on while the dock runs an agent for a
 * connection: a session of the database of its own, the active worksheet
 * of that connection, and the MCP server the agent reaches the tools
 * through.
 *
 * The session is not the worksheet's: what a tool does there - EXPLAIN
 * PLAN writes its rows and rolls them back - cannot touch a transaction of
 * the user. Statements run one after the other.
 */
class toAssistantSession : public QObject, public toAssistantContext, public toAssistantToolWatcher
{
        Q_OBJECT;
    public:
        toAssistantSession(toConnection &connection, QObject *parent);
        ~toAssistantSession();

        /** Start the MCP server. False if that failed; error() says why. */
        bool listen();
        QString socketName() const;
        QString error() const;

        // toAssistantContext
        void run(const toAssistantStatement &statement, const QString &statementText, const QStringList &binds,
                 int maxRows, std::function<void(const Rows &)> done) override;
        QString currentSchema() const override;
        QString editorStatement() const override;
        QString editorText() const override;
        QString editorSelection() const override;
        QString connectionLabel() const override;
        bool proposeSql(const QString &sql, const QString &note) override;
        void runQuery(const QString &sql, int maxRows, int timeoutSeconds, std::function<void(const Rows &)> done) override;
        bool rowsAllowed() const override;
        bool changesAllowed() const override;
        void runWithConsent(const QString &sql, int kind, const QString &reason, std::function<void(const Outcome &)> done) override;
        bool sampleRowsAllowed() const override;
        bool hasTransaction() const override;
        const toMetadataIndex *index() const override;

        // toAssistantToolWatcher
        void toolCalled(const QString &name, const QJsonObject &input) override;
        void toolAnswered(const QString &name, const QJsonObject &result, bool failed) override;

    signals:
        /** For a line in the dock: what the agent has TOra do */
        void activity(const QString &text);

    private:
        struct Job
        {
            QString sql;
            QStringList values;
            int maxRows = 0;
            int timeoutSeconds = 0; // 0: none
            std::function<void(const Rows &)> done;
        };
        void next();
        toWorksheet *worksheet() const;

        toConnection &m_connection;
        toAssistantMcpServer m_server;
        QSharedPointer<toConnectionSubLoan> m_loan;
        QList<Job> m_jobs;
        bool m_running = false;
};
