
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

#include "assistant/toassistantacp.h"

#include <QtCore/QJsonDocument>

toAssistantAcp::toAssistantAcp(QObject *parent)
    : toAssistantConversation(parent)
{
}

void toAssistantAcp::setSender(std::function<void(const QByteArray &)> send)
{
    m_send = std::move(send);
}

void toAssistantAcp::send(const QJsonObject &message)
{
    if (m_send)
        m_send(QJsonDocument(message).toJson(QJsonDocument::Compact));
}

int toAssistantAcp::request(const QString &method, const QJsonObject &params, const QString &what)
{
    const int id = m_nextId++;
    m_waiting.insert(id, what);
    send(QJsonObject { { "jsonrpc", "2.0" }, { "id", id }, { "method", method }, { "params", params } });
    return id;
}

bool toAssistantAcp::ready() const
{
    return !m_session.isEmpty();
}

bool toAssistantAcp::busy() const
{
    return m_busy;
}

void toAssistantAcp::start(const QString &workingDirectory, const QJsonArray &mcpServers)
{
    m_folder = workingDirectory;
    m_servers = mcpServers;
    m_session.clear();
    // Nothing of the client's own is offered: files and commands are the
    // agent's business, under its own settings, and TOra's tools reach it
    // as an MCP server.
    request("initialize", QJsonObject
    {
        { "protocolVersion", 1 },
        { "clientCapabilities", QJsonObject { { "fs", QJsonObject { { "readTextFile", false }, { "writeTextFile", false } } }, { "terminal", false } } },
        { "clientInfo", QJsonObject { { "name", "tora" }, { "title", "TOra" }, { "version", "4" } } },
    }, "initialize");
}

void toAssistantAcp::prompt(const QString &text)
{
    if (!ready() || m_busy)
        return;
    m_busy = true;
    request("session/prompt", QJsonObject { { "sessionId", m_session },
        { "prompt", QJsonArray { QJsonObject { { "type", "text" }, { "text", text } } } } }, "prompt");
}

void toAssistantAcp::cancel()
{
    if (!m_busy)
        return;
    // what it waits to be allowed has to be answered, as canceled
    for (const QJsonValue &asked : std::as_const(m_permissions))
        send(QJsonObject { { "jsonrpc", "2.0" }, { "id", asked }, { "result", QJsonObject { { "outcome", QJsonObject { { "outcome", "cancelled" } } } } } });
    m_permissions.clear();
    send(QJsonObject { { "jsonrpc", "2.0" }, { "method", "session/cancel" }, { "params", QJsonObject { { "sessionId", m_session } } } });
    // the turn ends when the agent answers the prompt, with "cancelled"
}

QList<toAssistantConversation::Mode> toAssistantAcp::modes() const
{
    return m_modes;
}

QString toAssistantAcp::mode() const
{
    return m_mode;
}

void toAssistantAcp::setMode(const QString &id)
{
    if (m_session.isEmpty())
        return;
    m_wantedMode = id;
    request("session/set_mode", QJsonObject { { "sessionId", m_session }, { "modeId", id } }, "mode");
}

void toAssistantAcp::answerPermission(const QJsonValue &asked, const QString &optionId)
{
    if (!m_permissions.removeOne(asked))
        return; // answered already, or canceled
    const QJsonObject outcome = optionId.isEmpty() ? QJsonObject { { "outcome", "cancelled" } }
                                : QJsonObject { { "outcome", "selected" }, { "optionId", optionId } };
    send(QJsonObject { { "jsonrpc", "2.0" }, { "id", asked }, { "result", QJsonObject { { "outcome", outcome } } } });
}

void toAssistantAcp::receive(const QByteArray &line)
{
    const QJsonDocument document = QJsonDocument::fromJson(line);
    if (!document.isObject())
        return; // not a message: agents may write other things
    const QJsonObject message = document.object();
    const QString method = message.value("method").toString();
    const QJsonValue id = message.value("id");

    if (!method.isEmpty() && !id.isUndefined() && !id.isNull())
    {
        // the agent asks something of the client
        const QJsonObject params = message.value("params").toObject();
        if (method == "session/request_permission")
        {
            m_permissions << id;
            const QJsonObject tool = params.value("toolCall").toObject();
            emit permissionAsked(id, tool.value("title").toString(), params.value("options").toArray());
        }
        else
            send(QJsonObject { { "jsonrpc", "2.0" }, { "id", id },
                               { "error", QJsonObject { { "code", -32601 }, { "message", "Method not found" } } } });
        return;
    }
    if (!method.isEmpty())
    {
        if (method == "session/update")
            update(message.value("params").toObject().value("update").toObject());
        return; // other notifications are passed over
    }

    // an answer to something asked
    const QString what = m_waiting.take(id.toInt());
    if (what.isEmpty())
        return;
    if (message.contains("error"))
    {
        const QJsonObject error = message.value("error").toObject();
        if (what == "prompt")
            m_busy = false;
        if (error.value("code").toInt() == -32000)
        {
            QStringList ways;
            for (const QJsonValue &method : std::as_const(m_authMethods))
                ways << method.toObject().value("name").toString();
            emit loginNeeded(ways.join(", "));
        }
        else
            emit failed(error.value("message").toString());
        if (what == "prompt")
            emit turnEnded("error");
        return;
    }
    const QJsonObject result = message.value("result").toObject();
    if (what == "initialize")
    {
        if (result.value("protocolVersion").toInt() != 1)
        {
            emit failed(tr("The agent speaks version %1 of the protocol; TOra speaks version 1.").arg(result.value("protocolVersion").toInt()));
            return;
        }
        m_authMethods = result.value("authMethods").toArray();
        m_agent = result.value("agentInfo").toObject().value("title").toString(result.value("agentInfo").toObject().value("name").toString());
        request("session/new", QJsonObject { { "cwd", m_folder }, { "mcpServers", m_servers } }, "new");
    }
    else if (what == "new")
    {
        m_session = result.value("sessionId").toString();
        if (m_session.isEmpty())
            emit failed(tr("The agent opened no session."));
        else
            emit started(m_agent);
        // an agent with modes says them with the session
        const QJsonObject modes = result.value("modes").toObject();
        m_modes.clear();
        for (const QJsonValue &value : modes.value("availableModes").toArray())
        {
            const QJsonObject each = value.toObject();
            m_modes << Mode { each.value("id").toString(), each.value("name").toString(each.value("id").toString()), each.value("description").toString() };
        }
        m_mode = modes.value("currentModeId").toString();
        if (!m_modes.isEmpty())
            emit modeChanged();
    }
    else if (what == "mode")
    {
        // agreed to; an agent may also say so with an update
        if (!m_wantedMode.isEmpty() && m_wantedMode != m_mode)
        {
            m_mode = m_wantedMode;
            emit modeChanged();
        }
    }
    else if (what == "prompt")
    {
        m_busy = false;
        emit turnEnded(result.value("stopReason").toString());
    }
}

void toAssistantAcp::update(const QJsonObject &update)
{
    const QString kind = update.value("sessionUpdate").toString();
    if (kind == "agent_message_chunk" || kind == "agent_thought_chunk")
    {
        const QJsonObject content = update.value("content").toObject();
        if (content.value("type").toString() != "text")
            return;
        if (kind == "agent_message_chunk")
            emit said(content.value("text").toString());
        else
            emit thought(content.value("text").toString());
    }
    else if (kind == "tool_call" || kind == "tool_call_update")
        emit toolChanged(update.value("toolCallId").toString(), update.value("title").toString(),
                         update.value("kind").toString(), update.value("status").toString());
    else if (kind == "current_mode_update")
    {
        const QString now = update.value("currentModeId").toString();
        if (!now.isEmpty() && now != m_mode)
        {
            m_mode = now;
            emit modeChanged();
        }
    }
    // plans, commands and what may come later are passed over
}
