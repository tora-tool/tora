// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "assistant/toassistantmcp.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QJsonDocument>
#include <QtCore/QPointer>
#include <QtCore/QThread>
#include <QtCore/QUuid>
#include <QtNetwork/QLocalServer>
#include <QtNetwork/QLocalSocket>

#include <cstdio>
#include <iostream>
#include <string>

namespace
{
    // The versions of the protocol this answers as asked; any other is answered with the newest of them
    const char *const Versions[] = { "2025-06-18", "2025-03-26", "2024-11-05" };

    QJsonObject response(const QJsonValue &id, const QJsonObject &result)
    {
        return QJsonObject { { "jsonrpc", "2.0" }, { "id", id }, { "result", result } };
    }

    QJsonObject failure(const QJsonValue &id, int code, const QString &message)
    {
        return QJsonObject { { "jsonrpc", "2.0" }, { "id", id }, { "error", QJsonObject { { "code", code }, { "message", message } } } };
    }
}

toAssistantMcp::toAssistantMcp(toAssistantContext &context, toAssistantToolWatcher *watcher)
    : m_context(context)
    , m_watcher(watcher)
{
    for (const toAssistantTool &tool : toAssistantTools::all())
        if (tool.enabledByDefault)
            m_enabled << tool.name;
}

void toAssistantMcp::setEnabledTools(const QStringList &names)
{
    m_enabled = names;
}

void toAssistantMcp::handle(const QJsonObject &message, std::function<void(const QJsonObject &)> reply)
{
    const QString method = message.value("method").toString();
    const QJsonValue id = message.value("id");
    const QJsonObject params = message.value("params").toObject();
    if (id.isUndefined() || id.isNull())
        return; // a notification, or an answer to something never asked: nothing to say

    if (method == "initialize")
    {
        QString version = QString::fromLatin1(Versions[0]);
        for (const char *known : Versions)
            if (params.value("protocolVersion").toString() == QLatin1String(known))
                version = QString::fromLatin1(known);
        reply(response(id, QJsonObject
        {
            { "protocolVersion", version },
            { "capabilities", QJsonObject { { "tools", QJsonObject() } } },
            { "serverInfo", QJsonObject { { "name", "tora" }, { "title", "TOra" }, { "version", "1" } } },
            { "instructions", toAssistantTools::briefing() },
        }));
    }
    else if (method == "ping")
        reply(response(id, QJsonObject()));
    else if (method == "tools/list")
    {
        QJsonArray tools;
        for (const toAssistantTool &tool : toAssistantTools::all())
            if (m_enabled.contains(tool.name))
                tools << QJsonObject { { "name", tool.name }, { "description", tool.description }, { "inputSchema", tool.inputSchema },
                                       // for the agent's own modes of asking: what the tool does to the world
                                       { "annotations", QJsonObject { { "readOnlyHint", tool.effect == toAssistantTool::Reads },
                                                                      { "destructiveHint", tool.effect == toAssistantTool::Changes },
                                                                      { "idempotentHint", tool.idempotent },
                                                                      { "openWorldHint", false } } } };
        reply(response(id, QJsonObject { { "tools", tools } }));
    }
    else if (method == "tools/call")
    {
        const QString name = params.value("name").toString();
        const QJsonObject input = params.value("arguments").toObject();
        const toAssistantTool *tool = toAssistantTools::find(name);
        if (!tool || !m_enabled.contains(name))
        {
            reply(failure(id, -32602, QString("Unknown tool: %1").arg(name)));
            return;
        }
        // an input left out, or under a name the tool does not have, is said
        // so: the tool went on with it empty (search_schema found nothing,
        // get_ddl spoke of packages)
        {
            const QJsonObject properties = tool->inputSchema.value("properties").toObject();
            QStringList missing, unknown;
            for (const QJsonValue &required : tool->inputSchema.value("required").toArray())
            {
                const QJsonValue given = input.value(required.toString());
                const bool mayBeEmpty = properties.value(required.toString()).toObject().value("minLength") == QJsonValue(0);
                if (given.isUndefined() || given.isNull()
                    || (given.isString() && given.toString().trimmed().isEmpty() && !mayBeEmpty))
                    missing << required.toString();
            }
            for (auto it = input.constBegin(); it != input.constEnd(); ++it)
                if (!properties.contains(it.key()))
                    unknown << it.key();
            if (!missing.isEmpty() || !unknown.isEmpty())
            {
                QStringList said;
                if (!missing.isEmpty())
                    said << QString("missing required input: %1").arg(missing.join(", "));
                if (!unknown.isEmpty())
                    said << QString("%1 has no input %2 (its inputs: %3)")
                            .arg(name, unknown.join(", "), properties.keys().join(", "));
                const QJsonObject result { { "error", said.join("; ") } };
                if (m_watcher)
                {
                    m_watcher->toolCalled(name, input);
                    m_watcher->toolAnswered(name, result, true);
                }
                reply(response(id, QJsonObject
                {
                    { "content", QJsonArray { QJsonObject { { "type", "text" },
                        { "text", QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact)) } } } },
                    { "isError", true },
                }));
                return;
            }
        }
        if (m_watcher)
        {
            const QJsonObject instead = m_watcher->intercept(name);
            if (!instead.isEmpty())
            {
                reply(response(id, QJsonObject
                {
                    { "content", QJsonArray { QJsonObject { { "type", "text" },
                        { "text", QString::fromUtf8(QJsonDocument(instead).toJson(QJsonDocument::Compact)) } } } },
                    { "isError", true },
                }));
                return;
            }
            m_watcher->toolCalled(name, input);
        }
        toAssistantToolWatcher *watcher = m_watcher;
        const auto answer = [id, name, reply, watcher](const QJsonObject &answered)
        {
            const QJsonObject result = watcher ? watcher->amend(name, answered) : answered;
            // a tool that could not do its work says so in its result: the model reads that and goes on
            const bool failed = result.contains("error");
            if (watcher)
                watcher->toolAnswered(name, result, failed);
            reply(response(id, QJsonObject
            {
                { "content", QJsonArray { QJsonObject { { "type", "text" },
                    { "text", QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact)) } } } },
                { "isError", failed },
            }));
        };
        toAssistantContext *context = &m_context;
        const auto run = [tool, input, context, watcher, answer]()
        {
            const std::shared_ptr<void> stay = watcher ? watcher->stay() : nullptr;
            const toAssistantTools::TextModes reading(context->textModes());
            tool->run(input, *context, answer);
        };
        // a tool that acts on the screen does not start under the user's fingers
        if (tool->screen)
            m_context.whenFree(run, [answer](const QString &why) { answer(QJsonObject { { "error", why } }); });
        else
            run();
    }
    else
        reply(failure(id, -32601, QString("Method not found: %1").arg(method)));
}

toAssistantMcpServer::toAssistantMcpServer(toAssistantContext &context, toAssistantToolWatcher *watcher, QObject *parent)
    : QObject(parent)
    , m_mcp(context, watcher)
    , m_server(new QLocalServer(this))
{
    // nobody but the user who runs TOra may connect
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    connect(m_server, &QLocalServer::newConnection, this, &toAssistantMcpServer::accept);
}

bool toAssistantMcpServer::listen()
{
    if (m_server->isListening())
        return true;
    // a name that cannot be guessed
    if (m_server->listen("tora-assistant-" + QUuid::createUuid().toString(QUuid::WithoutBraces)))
        return true;
    m_error = m_server->errorString();
    return false;
}

QString toAssistantMcpServer::socketName() const
{
    return m_server->fullServerName();
}

QString toAssistantMcpServer::error() const
{
    return m_error;
}

void toAssistantMcpServer::setEnabledTools(const QStringList &names)
{
    m_mcp.setEnabledTools(names);
}

void toAssistantMcpServer::accept()
{
    while (QLocalSocket *socket = m_server->nextPendingConnection())
    {
        connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        // Queued: a tool may wait for the user, and the socket goes when the
        // agent ends meanwhile, which it must not inside its own signal
        const QPointer<QLocalSocket> from(socket);
        connect(socket, &QLocalSocket::readyRead, this, [this, from]() { read(from); }, Qt::QueuedConnection);
    }
}

void toAssistantMcpServer::read(QLocalSocket *socket)
{
    if (!socket || m_reading.contains(socket))
        return;
    // the answer of a tool may come when the socket is gone
    const QPointer<QLocalSocket> to(socket);
    m_reading << socket;
    while (!m_closed && to && to->canReadLine())
    {
        const QJsonDocument message = QJsonDocument::fromJson(to->readLine());
        if (!message.isObject())
            continue;
        m_mcp.handle(message.object(), [to](const QJsonObject &answer)
        {
            if (to && to->state() == QLocalSocket::ConnectedState)
                to->write(QJsonDocument(answer).toJson(QJsonDocument::Compact) + '\n');
        });
    }
    m_reading.remove(socket);
}

void toAssistantMcpServer::close()
{
    m_closed = true;
    m_server->close();
    for (QLocalSocket *socket : m_server->findChildren<QLocalSocket*>())
        socket->abort();
}

namespace
{
    // Reads the lines of standard input in a thread of its own: there is no
    // way to wait for it together with a socket that works on every system.
    class StdinReader : public QThread
    {
        public:
            StdinReader(QLocalSocket *socket, QObject *parent) : QThread(parent), m_socket(socket) {}
        protected:
            void run() override
            {
                std::string line;
                while (std::getline(std::cin, line))
                {
                    const QByteArray bytes = QByteArray::fromStdString(line) + '\n';
                    QMetaObject::invokeMethod(m_socket, [socket = m_socket, bytes]()
                    {
                        socket->write(bytes);
                    }, Qt::QueuedConnection);
                }
                // the agent has closed its side: let what is on its way out, then end
                QMetaObject::invokeMethod(m_socket, [socket = m_socket]()
                {
                    socket->disconnectFromServer();
                    if (socket->state() == QLocalSocket::UnconnectedState)
                        QCoreApplication::quit();
                }, Qt::QueuedConnection);
            }
        private:
            QLocalSocket *m_socket;
    };
}

int toAssistantBridge(const QString &socketName)
{
    QLocalSocket socket;
    socket.connectToServer(socketName);
    if (!socket.waitForConnected(5000))
    {
        std::cerr << "tora: the assistant's socket could not be reached: " << socket.errorString().toStdString() << std::endl;
        return 1;
    }
    QObject::connect(&socket, &QLocalSocket::readyRead, [&socket]()
    {
        const QByteArray bytes = socket.readAll();
        std::fwrite(bytes.constData(), 1, size_t(bytes.size()), stdout);
        std::fflush(stdout);
    });
    QObject::connect(&socket, &QLocalSocket::disconnected, QCoreApplication::instance(), &QCoreApplication::quit);
    StdinReader *reader = new StdinReader(&socket, nullptr);
    reader->start();
    const int code = QCoreApplication::exec();
    // the reader may sit in a read that never returns; the process ends with it
    std::fflush(stdout);
    std::_Exit(code);
}
