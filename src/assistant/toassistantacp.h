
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

#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonValue>
#include <QtCore/QMap>

#include <functional>

/** The client's side of the Agent Client Protocol, version 1: how TOra's
 * chat window talks to an agent program that speaks it. JSON-RPC, one
 * message a line. This class holds the conversation; how the lines travel
 * - a process's standard input and output - is its user's business, so
 * that a test can play the agent.
 *
 * TOra offers the agent nothing of its own but the tools it names when the
 * session is made: no reading or writing of files through the client, no
 * terminal. What the agent asks permission for is passed on to the user.
 */
class toAssistantAcp : public toAssistantConversation
{
        Q_OBJECT;
    public:
        explicit toAssistantAcp(QObject *parent = nullptr);

        void setSender(std::function<void(const QByteArray &)> send) override;
        void receive(const QByteArray &line) override;
        void start(const QString &workingDirectory, const QJsonArray &mcpServers) override;
        bool ready() const override;
        bool busy() const override;
        void prompt(const QString &text) override;
        void cancel() override;
        void answerPermission(const QJsonValue &request, const QString &optionId) override;
        QString sessionId() const override { return m_session; }
        QList<Mode> modes() const override;
        QString mode() const override;
        void setMode(const QString &id) override;

    private:
        int request(const QString &method, const QJsonObject &params, const QString &what);
        void send(const QJsonObject &message);
        void update(const QJsonObject &update);

        std::function<void(const QByteArray &)> m_send;
        int m_nextId = 1;
        // the requests that wait for their answer: what each was
        QMap<int, QString> m_waiting;
        QString m_session, m_folder, m_agent;
        QJsonArray m_servers, m_authMethods;
        QList<QJsonValue> m_permissions; // asked and not yet answered
        bool m_busy = false;
        // the session's modes, if the agent has any (session/new says them)
        QList<Mode> m_modes;
        QString m_mode, m_wantedMode;
};
