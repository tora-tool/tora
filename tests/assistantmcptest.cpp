// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Checks TOra's tools as a Model Context Protocol server, without an agent
// and without a database: the handshake, the list of tools, a call and its
// answer, what is refused, and the same over the local socket.
#include "assistant/toassistantmcp.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QEventLoop>
#include <QtCore/QJsonDocument>
#include <QtCore/QTimer>
#include <QtNetwork/QLocalSocket>

#include <iostream>

namespace
{
int failures = 0;

void check(bool ok, const QString &what)
{
    if (!ok)
    {
        std::cout << "FAILED: " << what.toStdString() << "\n";
        ++failures;
    }
}

class Database : public toAssistantContext
{
    public:
        void run(const toAssistantStatement &statement, const QString &, const QStringList &, int, std::function<void(const Rows &)> done) override
        {
            ran << QString::fromLatin1(statement.id);
            if (meanwhile)
                meanwhile();
            Rows rows;
            if (fail)
            {
                rows.ok = false;
                rows.error = "ORA-00942: table or view does not exist";
            }
            else
                rows.rows = { { "EMP", "TABLE", "VALID", "2026-11-28 09:00:00" } };
            done(rows);
        }
        QString currentSchema() const override { return "SCOTT"; }
        QString editorStatement() const override { return QString(); }
        Placed proposeSql(const QString &sql, const QString &) override { proposed << sql; return Placed { true, QString() }; }
        Placed writeEditor(const QString &text, WriteMode) override { written << text; return Placed { true, QString() }; }
        bool sampleRowsAllowed() const override { return false; }
        bool hasTransaction() const override { return false; }
        QStringList ran, proposed, written;
        bool fail = false;
        // stands in for a tool that asks the user: what happens while it waits
        std::function<void()> meanwhile;
};

class Watcher : public toAssistantToolWatcher
{
    public:
        void toolCalled(const QString &name, const QJsonObject &) override { log << "call " + name; }
        void toolAnswered(const QString &name, const QJsonObject &, bool failed) override { log << (failed ? "failed " : "answer ") + name; }
        QJsonObject intercept(const QString &name) override
        {
            return refuse && name != "get_context" ? QJsonObject { { "error", "connection changed" } } : QJsonObject();
        }
        std::shared_ptr<void> stay() override
        {
            ++waiting;
            return std::shared_ptr<void>(nullptr, [this](void *) { --waiting; });
        }
        QStringList log;
        bool refuse = false;
        int waiting = 0;
};

QJsonObject request(int id, const char *method, const QJsonObject &params = QJsonObject())
{
    return QJsonObject { { "jsonrpc", "2.0" }, { "id", id }, { "method", method }, { "params", params } };
}

QJsonObject ask(toAssistantMcp &mcp, const QJsonObject &message, int *answers = nullptr)
{
    QJsonObject answer;
    int count = 0;
    mcp.handle(message, [&](const QJsonObject &a)
    {
        answer = a;
        ++count;
    });
    if (answers)
        *answers = count;
    return answer;
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    Database database;
    Watcher watcher;
    toAssistantMcp mcp(database, &watcher);

    QJsonObject answer = ask(mcp, request(1, "initialize", { { "protocolVersion", "2025-03-26" }, { "capabilities", QJsonObject() } }));
    QJsonObject result = answer.value("result").toObject();
    check(answer.value("id").toInt() == 1 && answer.value("jsonrpc").toString() == "2.0", "an answer carries the id of its request");
    check(result.value("protocolVersion").toString() == "2025-03-26", "a known version of the protocol is taken up");
    check(result.value("capabilities").toObject().contains("tools") && result.value("serverInfo").toObject().value("name").toString() == "tora",
          "initialize: tools, and who answers");
    check(ask(mcp, request(2, "initialize", { { "protocolVersion", "1999-01-01" } })).value("result").toObject().value("protocolVersion").toString() == "2025-06-18",
          "an unknown version is answered with the newest known");

    int answers = -1;
    ask(mcp, QJsonObject { { "jsonrpc", "2.0" }, { "method", "notifications/initialized" } }, &answers);
    check(answers == 0, "a notification gets no answer");
    check(ask(mcp, request(3, "ping")).contains("result"), "ping");

    const QJsonArray tools = ask(mcp, request(4, "tools/list")).value("result").toObject().value("tools").toArray();
    QStringList names;
    for (const QJsonValue &tool : tools)
    {
        names << tool.toObject().value("name").toString();
        check(tool.toObject().value("inputSchema").toObject().value("type").toString() == "object" && !tool.toObject().value("description").toString().isEmpty(),
              names.last() + " is listed with a description and a schema");
    }
    for (const QJsonValue &tool : tools)
    {
        const QJsonObject each = tool.toObject(), hints = each.value("annotations").toObject();
        const QString name = each.value("name").toString();
        check(hints.contains("readOnlyHint") && hints.contains("destructiveHint") && hints.contains("idempotentHint"), name + " carries the three hints");
        if (name == "run_query" || name == "describe_table" || name == "read_editor" || name == "get_context")
            check(hints.value("readOnlyHint").toBool() && !hints.value("destructiveHint").toBool(), name + " is marked as only reading");
        if (name == "run_script" || name == "compile_object" || name == "execute_statement")
            check(!hints.value("readOnlyHint").toBool() && hints.value("destructiveHint").toBool(), name + " is marked as changing the database");
        if (name == "write_editor")
            check(!hints.value("readOnlyHint").toBool() && !hints.value("destructiveHint").toBool(), "write_editor neither only reads nor destroys");
    }
    check(names.contains("describe_table") && names.contains("write_editor") && names.contains("run_query") && names.contains("search_schema"), "the tools are listed: " + names.join(' '));
    {
        // a tool the host leaves out is neither listed nor run
        QStringList fewer = names;
        fewer.removeAll("sample_rows");
        mcp.setEnabledTools(fewer);
        QStringList listed;
        for (const QJsonValue &tool : ask(mcp, request(40, "tools/list", {})).value("result").toObject().value("tools").toArray())
            listed << tool.toObject().value("name").toString();
        check(names.contains("sample_rows") && !listed.contains("sample_rows") && listed.size() == names.size() - 1, "a tool left out is not listed");
        mcp.setEnabledTools(names);
    }

    answer = ask(mcp, request(5, "tools/call", { { "name", "list_objects" }, { "arguments", QJsonObject { { "name_like", "E%" } } } }));
    result = answer.value("result").toObject();
    const QJsonObject content = result.value("content").toArray().at(0).toObject();
    check(database.ran == QStringList { "objects" } && !result.value("isError").toBool() && content.value("type").toString() == "text"
          && QJsonDocument::fromJson(content.value("text").toString().toUtf8()).object().value("objects").toArray().size() == 1,
          "a call runs the tool and returns its result as text: " + QString::fromUtf8(QJsonDocument(answer).toJson(QJsonDocument::Compact)).left(300));
    check(watcher.log == (QStringList { "call list_objects", "answer list_objects" }), "the watcher is told: " + watcher.log.join(", "));

    // the watcher may answer instead of the tool: after a switch of connection
    watcher.refuse = true;
    watcher.log.clear();
    database.ran.clear();
    answer = ask(mcp, request(50, "tools/call", { { "name", "list_objects" }, { "arguments", QJsonObject { { "name_like", "E%" } } } }));
    check(answer.value("result").toObject().value("isError").toBool() && database.ran.isEmpty() && watcher.log.isEmpty()
          && answer.value("result").toObject().value("content").toArray().at(0).toObject().value("text").toString().contains("connection changed"),
          "an intercepted call is answered with the watcher's answer and not run: " + QString::fromUtf8(QJsonDocument(answer).toJson(QJsonDocument::Compact)).left(300));
    watcher.refuse = false;

    // an input left out or misnamed is said so, and the tool is not run
    database.ran.clear();
    answer = ask(mcp, request(51, "tools/call", { { "name", "search_schema" }, { "arguments", QJsonObject { { "query", "emp" } } } }));
    {
        const QString said = answer.value("result").toObject().value("content").toArray().at(0).toObject().value("text").toString();
        check(answer.value("result").toObject().value("isError").toBool() && database.ran.isEmpty()
              && said.contains("missing required input: words") && said.contains("has no input query"),
              "a misnamed input is refused by name: " + said);
    }
    answer = ask(mcp, request(52, "tools/call", { { "name", "list_objects" }, { "arguments", QJsonObject { { "name_lik", "E%" } } } }));
    check(answer.value("result").toObject().value("isError").toBool() && database.ran.isEmpty(),
          "an unknown input of a tool without required ones is refused too");

    // write_editor's sql may be given empty, for replace: the tool judges it, not the check of required inputs
    database.written.clear();
    answer = ask(mcp, request(53, "tools/call", { { "name", "write_editor" }, { "arguments", QJsonObject { { "sql", "" }, { "mode", "replace" } } } }));
    check(!answer.value("result").toObject().value("isError").toBool() && database.written == QStringList { QString() },
          "write_editor replace with an empty sql empties the tab: " + QString::fromUtf8(QJsonDocument(answer).toJson(QJsonDocument::Compact)).left(300));
    answer = ask(mcp, request(54, "tools/call", { { "name", "write_editor" }, { "arguments", QJsonObject { { "sql", "" } } } }));
    {
        const QString said = answer.value("result").toObject().value("content").toArray().at(0).toObject().value("text").toString();
        check(answer.value("result").toObject().value("isError").toBool() && said.contains("no SQL given") && database.proposed.isEmpty(),
              "write_editor with an empty sql to append is refused by the tool: " + said);
    }
    answer = ask(mcp, request(55, "tools/call", { { "name", "write_editor" }, { "arguments", QJsonObject { { "mode", "replace" } } } }));
    check(answer.value("result").toObject().value("content").toArray().at(0).toObject().value("text").toString().contains("missing required input: sql"),
          "write_editor without sql is refused as missing, also for replace");

    answer = ask(mcp, request(6, "tools/call", { { "name", "read_editor" }, { "arguments", QJsonObject() } }));
    check(answer.value("result").toObject().value("isError").toBool(), "a tool that could not do its work answers with isError");

    database.ran.clear();
    {
        QStringList fewer = names;
        fewer.removeAll("sample_rows");
        mcp.setEnabledTools(fewer);
        answer = ask(mcp, request(7, "tools/call", { { "name", "sample_rows" }, { "arguments", QJsonObject { { "table", "EMP" } } } }));
        check(answer.contains("error") && database.ran.isEmpty(), "a tool that is switched off is refused and runs nothing");
        mcp.setEnabledTools(names);
    }
    check(ask(mcp, request(8, "tools/call", { { "name", "drop_everything" } })).value("error").toObject().value("code").toInt() == -32602, "an unknown tool is refused");
    check(ask(mcp, request(9, "resources/list")).value("error").toObject().value("code").toInt() == -32601, "what is not offered is not found");

    mcp.setEnabledTools({ "list_objects" });
    check(ask(mcp, request(10, "tools/list")).value("result").toObject().value("tools").toArray().size() == 1, "only what is enabled is listed");

    // over the socket, a line each way
    toAssistantMcpServer server(database, nullptr);
    check(server.listen() && !server.socketName().isEmpty(), "the server listens: " + server.error());
    QLocalSocket socket;
    socket.connectToServer(server.socketName());
    check(socket.waitForConnected(3000), "the socket is reached");
    socket.write("this is not JSON\n" + QJsonDocument(request(11, "ping")).toJson(QJsonDocument::Compact) + "\n"
                 + QJsonDocument(request(12, "tools/list")).toJson(QJsonDocument::Compact) + "\n");
    QByteArray received;
    QElapsedTimer timer;
    timer.start();
    while (received.count('\n') < 2 && timer.elapsed() < 5000)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        received += socket.readAll();
    }
    const QList<QByteArray> lines = received.trimmed().split('\n');
    check(lines.size() == 2 && QJsonDocument::fromJson(lines.value(0)).object().value("id").toInt() == 11
          && QJsonDocument::fromJson(lines.value(1)).object().value("result").toObject().value("tools").toArray().size() > 5,
          "two requests over the socket, two answers, a line each; what is not JSON is passed over");

    // a tool that waits for the user: the agent may go meanwhile, the next
    // call waits its turn, and the server may be closed
    {
        Database waits;
        Watcher sees;
        toAssistantMcpServer other(waits, &sees);
        other.listen();
        const QByteArray call = QJsonDocument(request(21, "tools/call", { { "name", "list_objects" }, { "arguments", QJsonObject { { "type", "TABLE" } } } }))
                                .toJson(QJsonDocument::Compact) + '\n';
        const auto spin = [](int ms)
        {
            QEventLoop loop;
            QTimer::singleShot(ms, &loop, &QEventLoop::quit);
            loop.exec();
        };
        QLocalSocket agent;
        agent.connectToServer(other.socketName());
        agent.waitForConnected(3000);
        int most = 0, held = 0;
        waits.meanwhile = [&]()
        {
            const int before = int(waits.ran.size());
            spin(150);
            most = qMax(most, int(waits.ran.size()) - before);
            held = qMax(held, sees.waiting);
        };
        agent.write(call + call);
        spin(700);
        check(waits.ran.size() == 2 && most == 0 && agent.readAll().count('\n') == 2, "two calls at once: the second waits for the first, and both are answered");
        check(held == 1 && sees.waiting == 0, "who watches is told how long a tool stays");

        waits.ran.clear();
        waits.meanwhile = [&]() { agent.abort(); spin(150); };
        agent.write(call);
        spin(500);
        check(waits.ran.size() == 1, "the agent goes while its tool waits");
        waits.meanwhile = nullptr;
        QLocalSocket next;
        next.connectToServer(other.socketName());
        next.waitForConnected(3000);
        next.write(call);
        spin(200);
        check(next.readAll().count('\n') == 1, "and the next one is answered");

        waits.ran.clear();
        waits.meanwhile = [&]() { other.close(); spin(150); };
        next.write(call + call);
        spin(500);
        check(waits.ran.size() == 1 && next.state() == QLocalSocket::UnconnectedState, "closed while a tool waits: nothing more is taken, the agent is let go");
    }

    if (failures)
        std::cout << failures << " check(s) failed\n";
    else
        std::cout << "assistant mcp: ok\n";
    return failures ? 1 : 0;
}
