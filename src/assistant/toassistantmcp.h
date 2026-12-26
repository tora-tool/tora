// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "assistant/toassistanttools.h"

#include <QtCore/QObject>
#include <QtCore/QSet>
#include <memory>

class QLocalServer;
class QLocalSocket;

/** Is told of the tool calls an agent makes, to show them */
class toAssistantToolWatcher
{
    public:
        virtual ~toAssistantToolWatcher() {}
        /** Before a tool runs: an answer to give instead of running it, or an empty one to run it */
        virtual QJsonObject intercept(const QString &)
        {
            return QJsonObject();
        }
        /** Held while a tool runs: a tool may ask the user, and who stops the
         * agent meanwhile must not take away what the tool returns to */
        virtual std::shared_ptr<void> stay()
        {
            return nullptr;
        }
        /** After a tool ran: its answer, with what the watcher adds to it */
        virtual QJsonObject amend(const QString &, const QJsonObject &result)
        {
            return result;
        }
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
        /** No more is taken, and the agents connected are let go */
        void close();

    private:
        void accept();
        void read(QLocalSocket *socket);

        toAssistantMcp m_mcp;
        QLocalServer *m_server;
        // the sockets whose call is being answered: one call at a time for each
        QSet<const QLocalSocket*> m_reading;
        bool m_closed = false;
        QString m_error;
};

/** The program an agent starts as its MCP server: carries lines between its
 * standard input and output and the socket of the TOra that is running.
 * Runs until either side closes. @return the exit code of the process */
int toAssistantBridge(const QString &socketName);
