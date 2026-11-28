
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
        // those that change the database, the editor or a file
        static const QStringList changing { "execute_statement", "run_script", "compile_object", "write_editor", "open_tab", "save_editor_to_file" };
        for (const toAssistantTool &tool : toAssistantTools::all())
            if (m_enabled.contains(tool.name))
                tools << QJsonObject { { "name", tool.name }, { "description", tool.description }, { "inputSchema", tool.inputSchema },
                                       // execute_statement changes the database, if the user lets it; write_editor the editor
                                       { "annotations", QJsonObject { { "readOnlyHint", !changing.contains(tool.name) },
                                                                      { "destructiveHint", tool.name == "execute_statement" || tool.name == "run_script" } } } };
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
        if (m_watcher)
            m_watcher->toolCalled(name, input);
        toAssistantToolWatcher *watcher = m_watcher;
        tool->run(input, m_context, [id, name, reply, watcher](const QJsonObject &result)
        {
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
        });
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
        connect(socket, &QLocalSocket::readyRead, this, [this, socket]()
        {
            while (socket->canReadLine())
            {
                const QJsonDocument message = QJsonDocument::fromJson(socket->readLine());
                if (!message.isObject())
                    continue;
                // the answer of a tool may come when the socket is gone
                const QPointer<QLocalSocket> to(socket);
                m_mcp.handle(message.object(), [to](const QJsonObject &answer)
                {
                    if (to && to->state() == QLocalSocket::ConnectedState)
                        to->write(QJsonDocument(answer).toJson(QJsonDocument::Compact) + '\n');
                });
            }
        });
    }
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
