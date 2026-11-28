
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

#include "assistant/toassistanttools.h"

#include <QtCore/QObject>

class QLocalServer;
class QLocalSocket;

/** Is told of the tool calls an agent makes, to show them */
class toAssistantToolWatcher
{
    public:
        virtual ~toAssistantToolWatcher() {}
        virtual void toolCalled(const QString &name, const QJsonObject &input) = 0;
        virtual void toolAnswered(const QString &name, const QJsonObject &result, bool failed) = 0;
};

/** TOra's tools as a server of the Model Context Protocol: what an agent
 * program - Claude Code, or any other that speaks the protocol - asks of it,
 * answered. One message in, at most one out; how the messages travel is not
 * its business (see toAssistantMcpServer).
 *
 * It offers the enabled tools of toAssistantTools and nothing else: no
 * resources, no prompts. A tool that is not enabled is neither listed nor
 * run.
 */
class toAssistantMcp
{
    public:
        toAssistantMcp(toAssistantContext &context, toAssistantToolWatcher *watcher = nullptr);

        /** The tools offered, by name. By default those that are on by default. */
        void setEnabledTools(const QStringList &names);

        /** @param message a JSON-RPC request or notification
         * @param reply called with the response, if the message calls for one; maybe later */
        void handle(const QJsonObject &message, std::function<void(const QJsonObject &)> reply);

    private:
        toAssistantContext &m_context;
        toAssistantToolWatcher *m_watcher;
        QStringList m_enabled;
};

/** Listens on a local socket that only this user can open, for the bridge
 * an agent program starts (see toAssistantBridge), and answers what comes
 * in: one JSON message a line. */
class toAssistantMcpServer : public QObject
{
        Q_OBJECT;
    public:
        toAssistantMcpServer(toAssistantContext &context, toAssistantToolWatcher *watcher, QObject *parent = nullptr);

        /** Start listening. False if that was not possible; error() says why. */
        bool listen();
        /** The name of the socket, for the bridge */
        QString socketName() const;
        QString error() const;
        void setEnabledTools(const QStringList &names);

    private:
        void accept();

        toAssistantMcp m_mcp;
        QLocalServer *m_server;
        QString m_error;
};

/** The program an agent starts as its MCP server: carries lines between its
 * standard input and output and the socket of the TOra that is running.
 * Runs until either side closes. @return the exit code of the process */
int toAssistantBridge(const QString &socketName);
