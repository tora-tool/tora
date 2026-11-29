// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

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
