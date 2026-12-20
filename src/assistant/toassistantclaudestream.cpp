// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "assistant/toassistantclaudestream.h"

#include <QtCore/QJsonDocument>

toAssistantClaudeStream::toAssistantClaudeStream(QObject *parent)
    : toAssistantConversation(parent)
{
}

void toAssistantClaudeStream::setSender(std::function<void(const QByteArray &)> send)
{
    m_send = std::move(send);
}

void toAssistantClaudeStream::send(const QJsonObject &message)
{
    if (m_send)
        m_send(QJsonDocument(message).toJson(QJsonDocument::Compact));
}

void toAssistantClaudeStream::respond(const QString &request, const QJsonObject &response)
{
    send(QJsonObject { { "type", "control_response" },
                       { "response", QJsonObject { { "subtype", "success" }, { "request_id", request }, { "response", response } } } });
}

bool toAssistantClaudeStream::ready() const
{
    return m_ready;
}

bool toAssistantClaudeStream::busy() const
{
    return m_busy;
}

void toAssistantClaudeStream::start(const QString &, const QJsonArray &)
{
    // The folder and the MCP servers are on the command line. This says
    // that there is a program at the other end which answers questions of
    // permission; Claude Code then sends them here.
    send(QJsonObject { { "type", "control_request" }, { "request_id", QString("tora-%1").arg(m_nextId++) },
                       { "request", QJsonObject { { "subtype", "initialize" }, { "hooks", QJsonValue() } } } });
    m_ready = true;
    emit started("Claude Code");
}

QList<toAssistantConversation::Mode> toAssistantClaudeStream::modes() const
{
    // Claude Code's own modes, by its names for them; checked against 2.1.332.
    // The two that never ask ("bypassPermissions", "dontAsk") are not offered here.
    return
    {
        { "default", tr("Ask"), tr("Ask before every change: Claude Code's default mode") },
        { "acceptEdits", tr("Accept edits"), tr("Edits of files in the project folder are not asked about; everything else is") },
        { "plan", tr("Plan"), tr("Look and plan only: nothing is changed until you agree to the plan") },
        { "auto", tr("Auto"), tr("Claude Code decides by itself what is safe to do without asking") },
    };
}

QString toAssistantClaudeStream::mode() const
{
    return m_mode;
}

void toAssistantClaudeStream::setMode(const QString &id)
{
    send(QJsonObject { { "type", "control_request" }, { "request_id", QString("tora-%1").arg(m_nextId++) },
                       { "request", QJsonObject { { "subtype", "set_permission_mode" }, { "mode", id } } } });
}

QList<toAssistantConversation::Model> toAssistantClaudeStream::models() const
{
    return m_models;
}

QString toAssistantClaudeStream::model() const
{
    return m_model;
}

void toAssistantClaudeStream::setModel(const QString &id)
{
    const QString request = QString("tora-%1").arg(m_nextId++);
    m_modelAsked.insert(request, id);
    send(QJsonObject { { "type", "control_request" }, { "request_id", request },
                       { "request", QJsonObject { { "subtype", "set_model" }, { "model", id } } } });
}

void toAssistantClaudeStream::prompt(const QString &text)
{
    if (!m_ready || m_busy)
        return;
    m_busy = true;
    m_canceling = false;
    send(QJsonObject { { "type", "user" }, { "message", QJsonObject { { "role", "user" }, { "content", text } } },
                       { "parent_tool_use_id", QJsonValue() } });
}

void toAssistantClaudeStream::cancel()
{
    if (!m_busy)
        return;
    m_canceling = true;
    // what it waits to be allowed is answered with a no
    for (auto it = m_asked.constBegin(); it != m_asked.constEnd(); ++it)
        respond(it.key(), QJsonObject { { "behavior", "deny" }, { "message", "The user stopped the turn." }, { "interrupt", true } });
    m_asked.clear();
    send(QJsonObject { { "type", "control_request" }, { "request_id", QString("tora-%1").arg(m_nextId++) },
                       { "request", QJsonObject { { "subtype", "interrupt" } } } });
    // the turn is over when the result arrives
}

void toAssistantClaudeStream::answerPermission(const QJsonValue &request, const QString &optionId)
{
    const QString id = request.toString();
    if (!m_asked.contains(id))
        return; // answered already, or canceled
    const QJsonObject input = m_asked.take(id);
    if (optionId == "allow")
        // the input goes back as it came: Claude Code wants it with a yes
        respond(id, QJsonObject { { "behavior", "allow" }, { "updatedInput", input } });
    else
        respond(id, QJsonObject { { "behavior", "deny" }, { "message", "The user said no. Do not try again unless they ask." } });
}

void toAssistantClaudeStream::answerQuestions(const QJsonValue &request, const QJsonObject &answers)
{
    const QString id = request.toString();
    if (!m_asked.contains(id))
        return;
    QJsonObject input = m_asked.take(id);
    if (answers.isEmpty())
    {
        respond(id, QJsonObject { { "behavior", "deny" }, { "message", "The user chose not to answer. Go on without it, or ask in the chat." } });
        return;
    }
    // Claude Code reads the answers from the tool's input, by the question's text
    input.insert("answers", answers);
    respond(id, QJsonObject { { "behavior", "allow" }, { "updatedInput", input } });
}

QString toAssistantClaudeStream::describe(const QString &tool, const QJsonObject &input)
{
    // TOra's own tools by their plain names
    QString name = tool;
    if (name.startsWith("mcp__tora__"))
        name.remove(0, 11);
    // what says most about the call: the SQL, the name, the path
    QString detail;
    for (const char *key : { "sql", "script", "name", "table", "words", "path", "file_path", "command", "pattern", "url", "query" })
        if (input.value(QLatin1String(key)).isString() && !input.value(QLatin1String(key)).toString().trimmed().isEmpty())
        {
            detail = input.value(QLatin1String(key)).toString().simplified();
            break;
        }
    if (detail.size() > 160)
        detail = detail.left(157) + "...";
    return detail.isEmpty() ? name : name + ": " + detail;
}

void toAssistantClaudeStream::receive(const QByteArray &line)
{
    const QJsonDocument document = QJsonDocument::fromJson(line);
    if (!document.isObject())
        return;
    const QJsonObject message = document.object();
    const QString type = message.value("type").toString();
    // every message of a conversation carries its id
    if (m_sessionId.isEmpty() && message.value("session_id").isString())
        m_sessionId = message.value("session_id").toString();
    // what an agent started by Claude Code says among its own is not the answer to the user
    const bool inner = message.contains("parent_tool_use_id") && !message.value("parent_tool_use_id").isNull();

    if (type == "stream_event")
    {
        if (inner)
            return;
        const QJsonObject event = message.value("event").toObject();
        if (event.value("type").toString() != "content_block_delta")
            return;
        const QJsonObject delta = event.value("delta").toObject();
        if (delta.value("type").toString() == "text_delta")
        {
            m_pieces = true;
            emit said(delta.value("text").toString());
        }
        else if (delta.value("type").toString() == "thinking_delta")
        {
            m_pieces = true;
            emit thought(delta.value("thinking").toString());
        }
    }
    else if (type == "assistant")
    {
        if (inner)
            return;
        for (const QJsonValue &value : message.value("message").toObject().value("content").toArray())
        {
            const QJsonObject block = value.toObject();
            const QString kind = block.value("type").toString();
            if (kind == "tool_use")
                emit toolChanged(block.value("id").toString(), describe(block.value("name").toString(), block.value("input").toObject()),
                                 QString(), "in_progress");
            else if (kind == "text" && !m_pieces)
                emit said(block.value("text").toString());
            else if (kind == "thinking" && !m_pieces)
                emit thought(block.value("thinking").toString());
        }
    }
    else if (type == "user")
    {
        // the results of tools come back as a message of the user's
        if (inner)
            return;
        for (const QJsonValue &value : message.value("message").toObject().value("content").toArray())
        {
            const QJsonObject block = value.toObject();
            if (block.value("type").toString() == "tool_result")
                emit toolChanged(block.value("tool_use_id").toString(), QString(), QString(), block.value("is_error").toBool() ? "failed" : "completed");
        }
    }
    else if (type == "control_request")
    {
        const QString id = message.value("request_id").toString();
        const QJsonObject request = message.value("request").toObject();
        if (request.value("subtype").toString() == "can_use_tool")
        {
            const QJsonObject input = request.value("input").toObject();
            m_asked.insert(id, input);
            // its questions to the user: answered with the user's choices, not a yes
            if (request.value("tool_name").toString() == "AskUserQuestion" && input.value("questions").isArray())
                emit questionsAsked(id, input.value("questions").toArray());
            else
                emit permissionAsked(id, describe(request.value("tool_name").toString(), input),
                                 QJsonArray { QJsonObject { { "optionId", "allow" }, { "name", tr("Allow") }, { "kind", "allow_once" } },
                                              QJsonObject { { "optionId", "deny" }, { "name", tr("Don't allow") }, { "kind", "reject_once" } } });
        }
        else
            // something this side does not offer: said, so that Claude Code does not wait
            send(QJsonObject { { "type", "control_response" },
                               { "response", QJsonObject { { "subtype", "error" }, { "request_id", id }, { "error", "not supported by TOra" } } } });
    }
    else if (type == "result")
    {
        m_busy = false;
        m_asked.clear();
        const bool canceled = m_canceling;
        m_canceling = false;
        const QString subtype = message.value("subtype").toString();
        if (canceled || message.value("terminal_reason").toString().startsWith("aborted"))
            emit turnEnded("cancelled");
        else if (message.value("is_error").toBool() || (subtype != "success" && !subtype.isEmpty()))
        {
            const QString said = message.value("result").toString();
            // not logged in is the one error with a way out for the user
            if (said.contains("/login") || said.contains("not logged in", Qt::CaseInsensitive))
                emit loginNeeded(QString());
            else
                emit failed(said.isEmpty() ? subtype : said);
            emit turnEnded("error");
        }
        else
            emit turnEnded(message.value("stop_reason").toString("end_turn"));
    }
    else if (type == "control_response")
    {
        // the answer to set_permission_mode says the mode it is in now
        const QJsonObject response = message.value("response").toObject();
        // the answer to the first request lists the models of this login
        const QJsonArray offered = response.value("response").toObject().value("models").toArray();
        if (!offered.isEmpty())
        {
            m_models.clear();
            for (const QJsonValue &each : offered)
            {
                const QJsonObject one = each.toObject();
                if (!one.value("value").toString().isEmpty())
                    m_models << Model { one.value("value").toString(), one.value("displayName").toString(),
                                        one.value("description").toString(), one.value("overflow").toBool() };
            }
            emit modelChanged();
        }
        // and the answer to set_model says whether it took it
        const QString asked = m_modelAsked.take(response.value("request_id").toString());
        if (!asked.isEmpty())
        {
            if (response.value("subtype").toString() == "success")
                m_model = asked;
            else
                emit failed(tr("The model was not changed: %1").arg(response.value("error").toString()));
            emit modelChanged();
        }
        const QString now = response.value("response").toObject().value("mode").toString();
        if (response.value("subtype").toString() == "success" && !now.isEmpty() && now != m_mode)
        {
            m_mode = now;
            emit modeChanged();
        }
    }
    else if (type == "system")
    {
        // Claude Code changes its mode by itself too: leaving a plan, for one
        const QString now = message.value("permissionMode").toString();
        if (!now.isEmpty() && now != m_mode)
        {
            m_mode = now;
            emit modeChanged();
        }
    }
    // what else there may be is passed over
}
