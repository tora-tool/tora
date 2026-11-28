// Checks TOra's side of the Agent Client Protocol against a stand-in for
// the agent: the greeting, the session with TOra's tools, a turn with
// pieces of an answer, a tool and a permission, stopping, and what is
// refused.
#include "assistant/toassistantacp.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QJsonDocument>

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

QByteArray json(const QJsonObject &object)
{
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

QJsonObject update(const QJsonObject &content)
{
    return QJsonObject { { "jsonrpc", "2.0" }, { "method", "session/update" },
                         { "params", QJsonObject { { "sessionId", "s1" }, { "update", content } } } };
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    toAssistantAcp acp;
    QList<QJsonObject> sent;
    acp.setSender([&sent](const QByteArray &line)
    {
        check(!line.contains('\n'), "a message is one line");
        sent << QJsonDocument::fromJson(line).object();
    });
    QStringList log;
    QJsonValue asked;
    QObject::connect(&acp, &toAssistantAcp::started, [&](const QString &agent) { log << "started " + agent; });
    QObject::connect(&acp, &toAssistantAcp::said, [&](const QString &chunk) { log << "said " + chunk; });
    QObject::connect(&acp, &toAssistantAcp::thought, [&](const QString &chunk) { log << "thought " + chunk; });
    QObject::connect(&acp, &toAssistantAcp::toolChanged, [&](const QString &id, const QString &title, const QString &kind, const QString &status)
    {
        log << "tool " + id + " " + title + " " + kind + " " + status;
    });
    QObject::connect(&acp, &toAssistantAcp::permissionAsked, [&](const QJsonValue &request, const QString &title, const QJsonArray &options)
    {
        asked = request;
        log << QString("asked %1 (%2 options)").arg(title).arg(options.size());
    });
    QObject::connect(&acp, &toAssistantAcp::turnEnded, [&](const QString &reason) { log << "ended " + reason; });
    QObject::connect(&acp, &toAssistantAcp::loginNeeded, [&](const QString &how) { log << "login " + how; });
    QObject::connect(&acp, &toAssistantAcp::failed, [&](const QString &why) { log << "failed " + why; });

    const QJsonArray servers { QJsonObject { { "name", "tora" }, { "command", "/opt/tora" }, { "args", QJsonArray { "--assistant-mcp", "S" } }, { "env", QJsonArray() } } };
    acp.start("/home/u/project", servers);
    QJsonObject hello = sent.value(0);
    const QJsonObject capabilities = hello.value("params").toObject().value("clientCapabilities").toObject();
    check(hello.value("method").toString() == "initialize" && hello.value("params").toObject().value("protocolVersion").toInt() == 1
          && !capabilities.value("fs").toObject().value("writeTextFile").toBool() && !capabilities.value("fs").toObject().value("readTextFile").toBool()
          && !capabilities.value("terminal").toBool(), "the greeting: version 1, and nothing of the client's own offered");
    acp.prompt("too early");
    check(sent.size() == 1 && !acp.ready(), "nothing is asked before the session is open");

    acp.receive("this is a log line, not a message");
    acp.receive(json({ { "jsonrpc", "2.0" }, { "id", hello.value("id") },
                       { "result", QJsonObject { { "protocolVersion", 1 }, { "agentInfo", QJsonObject { { "name", "demo" }, { "title", "Demo Agent" } } },
                                                 { "authMethods", QJsonArray { QJsonObject { { "id", "web" }, { "name", "Log in with the browser" } } } } } } }));
    const QJsonObject opened = sent.value(1);
    check(opened.value("method").toString() == "session/new" && opened.value("params").toObject().value("cwd").toString() == "/home/u/project"
          && opened.value("params").toObject().value("mcpServers").toArray() == servers, "the session is asked for with the folder and TOra's tools");
    acp.receive(json({ { "jsonrpc", "2.0" }, { "id", opened.value("id") }, { "result", QJsonObject { { "sessionId", "s1" } } } }));
    check(acp.ready() && log == QStringList { "started Demo Agent" }, "the session is open: " + log.join(" / "));

    // a turn
    log.clear();
    acp.prompt("what is in EMP?");
    const QJsonObject prompt = sent.value(2);
    check(acp.busy() && prompt.value("method").toString() == "session/prompt" && prompt.value("params").toObject().value("sessionId").toString() == "s1"
          && prompt.value("params").toObject().value("prompt").toArray().at(0).toObject().value("text").toString() == "what is in EMP?", "the prompt as text");
    acp.prompt("again");
    check(sent.size() == 3, "one turn at a time");
    acp.receive(json(update({ { "sessionUpdate", "agent_thought_chunk" }, { "content", QJsonObject { { "type", "text" }, { "text", "look it up" } } } })));
    acp.receive(json(update({ { "sessionUpdate", "tool_call" }, { "toolCallId", "c1" }, { "title", "describe_table EMP" }, { "kind", "read" }, { "status", "pending" } })));
    acp.receive(json(update({ { "sessionUpdate", "tool_call_update" }, { "toolCallId", "c1" }, { "status", "completed" } })));
    acp.receive(json(update({ { "sessionUpdate", "agent_message_chunk" }, { "content", QJsonObject { { "type", "text" }, { "text", "EMP has " } } } })));
    acp.receive(json(update({ { "sessionUpdate", "agent_message_chunk" }, { "content", QJsonObject { { "type", "text" }, { "text", "8 columns." } } } })));
    acp.receive(json(update({ { "sessionUpdate", "plan" }, { "entries", QJsonArray() } })));
    acp.receive(json(update({ { "sessionUpdate", "something_new" } })));
    acp.receive(json({ { "jsonrpc", "2.0" }, { "id", prompt.value("id") }, { "result", QJsonObject { { "stopReason", "end_turn" } } } }));
    check(log == (QStringList { "thought look it up", "tool c1 describe_table EMP read pending", "tool c1   completed", "said EMP has ", "said 8 columns.", "ended end_turn" })
          && !acp.busy(), "a turn: " + log.join(" / "));

    // the agent asks to be allowed; the user says yes
    log.clear();
    acp.prompt("delete them");
    const QJsonObject permission { { "jsonrpc", "2.0" }, { "id", "p-7" }, { "method", "session/request_permission" },
        { "params", QJsonObject { { "sessionId", "s1" }, { "toolCall", QJsonObject { { "toolCallId", "c2" }, { "title", "execute_statement" } } },
                                  { "options", QJsonArray { QJsonObject { { "optionId", "yes" }, { "name", "Allow" }, { "kind", "allow_once" } },
                                                            QJsonObject { { "optionId", "no" }, { "name", "Reject" }, { "kind", "reject_once" } } } } } } };
    acp.receive(json(permission));
    check(log == QStringList { "asked execute_statement (2 options)" } && asked.toString() == "p-7", "the user is asked: " + log.join(" / "));
    acp.answerPermission(asked, "yes");
    check(sent.last().value("id").toString() == "p-7"
          && sent.last().value("result").toObject().value("outcome").toObject() == (QJsonObject { { "outcome", "selected" }, { "optionId", "yes" } }),
          "the answer goes back under the id of the question");
    const qsizetype before = sent.size();
    acp.answerPermission(asked, "yes");
    check(sent.size() == before, "a question is answered once");

    // stopping while it waits to be allowed something
    acp.receive(json(QJsonObject { { "jsonrpc", "2.0" }, { "id", 99 }, { "method", "session/request_permission" },
                                   { "params", QJsonObject { { "toolCall", QJsonObject { { "title", "run_script" } } }, { "options", QJsonArray() } } } }));
    acp.cancel();
    check(sent.at(sent.size() - 2).value("id").toInt() == 99
          && sent.at(sent.size() - 2).value("result").toObject().value("outcome").toObject().value("outcome").toString() == "cancelled"
          && sent.last().value("method").toString() == "session/cancel" && !sent.last().contains("id") && acp.busy(),
          "stop: what waits is answered as canceled, then the turn is canceled; it is over when the agent says so");
    acp.receive(json({ { "jsonrpc", "2.0" }, { "id", sent.at(before - 2).value("id") }, { "result", QJsonObject { { "stopReason", "cancelled" } } } }));
    check(!acp.busy() && log.last() == "ended cancelled", "the turn ends as canceled: " + log.join(" / "));

    // what TOra does not offer is refused
    acp.receive(json({ { "jsonrpc", "2.0" }, { "id", 5 }, { "method", "fs/write_text_file" }, { "params", QJsonObject { { "path", "/etc/passwd" }, { "content", "x" } } } }));
    check(sent.last().value("id").toInt() == 5 && sent.last().value("error").toObject().value("code").toInt() == -32601, "writing a file through the client is refused");
    acp.receive(json({ { "jsonrpc", "2.0" }, { "method", "some/notification" } }));

    // a login is wanted; an error
    log.clear();
    acp.prompt("hello");
    acp.receive(json({ { "jsonrpc", "2.0" }, { "id", sent.last().value("id") }, { "error", QJsonObject { { "code", -32000 }, { "message", "Authentication required" } } } }));
    check(log == (QStringList { "login Log in with the browser", "ended error" }) && !acp.busy(), "a login is wanted: " + log.join(" / "));
    log.clear();
    acp.prompt("hello");
    acp.receive(json({ { "jsonrpc", "2.0" }, { "id", sent.last().value("id") }, { "error", QJsonObject { { "code", -32603 }, { "message", "boom" } } } }));
    check(log == (QStringList { "failed boom", "ended error" }), "an error ends the turn and is told: " + log.join(" / "));

    // another version of the protocol
    toAssistantAcp other;
    QList<QJsonObject> otherSent;
    QStringList otherLog;
    other.setSender([&otherSent](const QByteArray &line) { otherSent << QJsonDocument::fromJson(line).object(); });
    QObject::connect(&other, &toAssistantAcp::failed, [&](const QString &why) { otherLog << why; });
    other.start("/tmp", QJsonArray());
    other.receive(json({ { "jsonrpc", "2.0" }, { "id", otherSent.value(0).value("id") }, { "result", QJsonObject { { "protocolVersion", 2 } } } }));
    check(otherSent.size() == 1 && otherLog.size() == 1 && otherLog[0].contains("version 2") && !other.ready(), "an agent of another version is not talked to");

    if (failures)
        std::cout << failures << " check(s) failed\n";
    else
        std::cout << "assistant acp: ok\n";
    return failures ? 1 : 0;
}
