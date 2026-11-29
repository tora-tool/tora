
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

#include "assistant/toassistantconversation.h"

#include <QtCore/QJsonObject>
#include <QtCore/QMap>

/** A conversation with Claude Code in its mode for programs: started with
 * -p and JSON lines both ways, the protocol its own SDKs use. For the chat
 * window; in the terminal Claude Code needs none of this.
 *
 * What the user types goes in as a user message. Out come pieces of the
 * answer as they are written, the tools used, and - for a tool that is
 * not allowed beforehand - the question whether it may be used, which is
 * passed on to the user. The MCP servers are given on the command line
 * (toAssistantLaunch::claudeChat), not here.
 *
 * Written from Anthropic's documentation and the source of its SDK, and
 * checked against Claude Code 2.1.332: a turn in pieces, a tool asked
 * about and allowed, a turn interrupted and the next one after it.
 */
class toAssistantClaudeStream : public toAssistantConversation
{
        Q_OBJECT;
    public:
        explicit toAssistantClaudeStream(QObject *parent = nullptr);

        void setSender(std::function<void(const QByteArray &)> send) override;
        void receive(const QByteArray &line) override;
        void start(const QString &workingDirectory, const QJsonArray &mcpServers) override;
        bool ready() const override;
        bool busy() const override;
        void prompt(const QString &text) override;
        void cancel() override;
        void answerPermission(const QJsonValue &request, const QString &optionId) override;
        QString sessionId() const override { return m_sessionId; }
        QList<Mode> modes() const override;
        QString mode() const override;
        void setMode(const QString &id) override;

        /** A tool and what it is given, in a line for the user */
        static QString describe(const QString &tool, const QJsonObject &input);

    private:
        void send(const QJsonObject &message);
        void respond(const QString &request, const QJsonObject &response);

        std::function<void(const QByteArray &)> m_send;
        bool m_ready = false, m_busy = false, m_canceling = false;
        // pieces of the answer arrive as they are written: then the whole message that follows them is not said again
        bool m_pieces = false;
        // asked and not yet answered: the request, and the input of the tool, which goes back with a yes
        QMap<QString, QJsonObject> m_asked;
        int m_nextId = 1;
        // Claude Code's permission mode; it says when it changes, by itself as well
        QString m_mode = QStringLiteral("default");
        QString m_sessionId;
};
