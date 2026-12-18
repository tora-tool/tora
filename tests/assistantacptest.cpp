// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Exercise ACP initialization, tool registration, streaming, permissions,
// cancellation and refusals with a simulated agent.
#include "assistant/toassistantacp.h"
#include "assistant/toassistantclaudestream.h"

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

    // ---- Claude Code's own line protocol, for its chat window
    {
        toAssistantClaudeStream claude;
        QList<QJsonObject> out;
        QStringList seen;
        QJsonValue wanted;
        claude.setSender([&out](const QByteArray &line) { out << QJsonDocument::fromJson(line).object(); });
        QObject::connect(&claude, &toAssistantConversation::started, [&](const QString &agent) { seen << "started " + agent; });
        QObject::connect(&claude, &toAssistantConversation::said, [&](const QString &chunk) { seen << "said " + chunk; });
        QObject::connect(&claude, &toAssistantConversation::thought, [&](const QString &chunk) { seen << "thought " + chunk; });
        QObject::connect(&claude, &toAssistantConversation::toolChanged, [&](const QString &id, const QString &title, const QString &, const QString &status)
        {
            seen << "tool " + id + " [" + title + "] " + status;
        });
        QObject::connect(&claude, &toAssistantConversation::permissionAsked, [&](const QJsonValue &request, const QString &title, const QJsonArray &options)
        {
            wanted = request;
            seen << QString("asked [%1] %2 options").arg(title).arg(options.size());
        });
        QJsonArray asked;
        QObject::connect(&claude, &toAssistantConversation::questionsAsked, [&](const QJsonValue &request, const QJsonArray &questions)
        {
            wanted = request;
            asked = questions;
            seen << QString("questions %1").arg(questions.size());
        });
        QObject::connect(&claude, &toAssistantConversation::turnEnded, [&](const QString &reason) { seen << "ended " + reason; });
        QObject::connect(&claude, &toAssistantConversation::failed, [&](const QString &why) { seen << "failed " + why; });
        QObject::connect(&claude, &toAssistantConversation::loginNeeded, [&](const QString &) { seen << "login"; });

        claude.start("/home/u/project", QJsonArray());
        check(out.value(0).value("type").toString() == "control_request" && out.value(0).value("request").toObject().value("subtype").toString() == "initialize"
              && claude.ready() && seen == QStringList { "started Claude Code" }, "Claude Code: the program at this end makes itself known");
        claude.prompt("fix the package");
        check(out.value(1) == QJsonDocument::fromJson("{\"type\":\"user\",\"message\":{\"role\":\"user\",\"content\":\"fix the package\"},\"parent_tool_use_id\":null}").object()
              && claude.busy(), "Claude Code: what the user typed, as a user message");
        seen.clear();
        const auto in = [&claude](const char *line) { claude.receive(line); };
        in("{\"type\":\"system\",\"subtype\":\"init\",\"apiKeySource\":\"none\"}");
        in("{\"type\":\"stream_event\",\"event\":{\"type\":\"content_block_delta\",\"delta\":{\"type\":\"thinking_delta\",\"thinking\":\"hm\"}},\"parent_tool_use_id\":null}");
        in("{\"type\":\"stream_event\",\"event\":{\"type\":\"content_block_delta\",\"delta\":{\"type\":\"text_delta\",\"text\":\"I'll \"}},\"parent_tool_use_id\":null}");
        in("{\"type\":\"stream_event\",\"event\":{\"type\":\"content_block_delta\",\"delta\":{\"type\":\"text_delta\",\"text\":\"compile it.\"}},\"parent_tool_use_id\":null}");
        in("{\"type\":\"stream_event\",\"event\":{\"type\":\"content_block_delta\",\"delta\":{\"type\":\"input_json_delta\",\"partial_json\":\"{\"}},\"parent_tool_use_id\":null}");
        in("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"I'll compile it.\"}]},\"parent_tool_use_id\":null}");
        in("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"tool_use\",\"id\":\"t1\",\"name\":\"mcp__tora__compile_object\",\"input\":{}}]},\"parent_tool_use_id\":null}");
        check(seen == (QStringList { "thought hm", "said I'll ", "said compile it.", "tool t1 [compile_object] in_progress" }),
              "Claude Code: the answer in pieces, not said again whole; a tool of TOra's by its plain name: " + seen.join(" / "));
        seen.clear();
        in("{\"type\":\"control_request\",\"request_id\":\"r1\",\"request\":{\"subtype\":\"can_use_tool\",\"tool_name\":\"mcp__tora__compile_object\",\"input\":{\"sql\":\"create or replace package p as end;\"}}}");
        check(seen == QStringList { "asked [compile_object: create or replace package p as end;] 2 options" } && wanted.toString() == "r1", "Claude Code asks whether it may: " + seen.join(" / "));
        claude.answerPermission(wanted, "allow");
        check(out.last() == QJsonDocument::fromJson("{\"type\":\"control_response\",\"response\":{\"subtype\":\"success\",\"request_id\":\"r1\","
                                                    "\"response\":{\"behavior\":\"allow\",\"updatedInput\":{\"sql\":\"create or replace package p as end;\"}}}}").object(),
              "a yes goes back with the tool's input, as Claude Code wants it");
        seen.clear();
        in("{\"type\":\"user\",\"message\":{\"role\":\"user\",\"content\":[{\"type\":\"tool_result\",\"tool_use_id\":\"t1\",\"content\":\"...\"}]},\"parent_tool_use_id\":null}");
        in("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"from a subagent\"}]},\"parent_tool_use_id\":\"t9\"}");
        in("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"stop_reason\":\"end_turn\",\"result\":\"done\"}");
        check(seen == (QStringList { "tool t1 [] completed", "ended end_turn" }) && !claude.busy(), "Claude Code: the tool's result, the end of the turn; a subagent's words are not the answer: " + seen.join(" / "));

        // a no; and stopping while it waits
        claude.prompt("drop it");
        in("{\"type\":\"control_request\",\"request_id\":\"r2\",\"request\":{\"subtype\":\"can_use_tool\",\"tool_name\":\"mcp__tora__execute_statement\",\"input\":{\"sql\":\"drop table t\"}}}");
        claude.answerPermission(wanted, "deny");
        check(out.last().value("response").toObject().value("response").toObject().value("behavior").toString() == "deny", "a no is a deny");
        in("{\"type\":\"control_request\",\"request_id\":\"r3\",\"request\":{\"subtype\":\"can_use_tool\",\"tool_name\":\"Write\",\"input\":{\"file_path\":\"/tmp/x\"}}}");
        seen.clear();
        claude.cancel();
        check(out.at(out.size() - 2).value("response").toObject().value("request_id").toString() == "r3"
              && out.at(out.size() - 2).value("response").toObject().value("response").toObject().value("behavior").toString() == "deny"
              && out.last().value("request").toObject().value("subtype").toString() == "interrupt" && claude.busy(),
              "stop: what waits is denied, then the turn is interrupted");
        in("{\"type\":\"result\",\"subtype\":\"error_during_execution\",\"is_error\":true}");
        check(seen == QStringList { "ended cancelled" } && !claude.busy(), "the stopped turn ends as canceled, not as an error: " + seen.join(" / "));
        in("{\"type\":\"control_request\",\"request_id\":\"r4\",\"request\":{\"subtype\":\"mcp_message\"}}");
        check(out.last().value("response").toObject().value("subtype").toString() == "error", "what TOra does not offer is answered, so that Claude Code does not wait");

        // its questions to the user: answered with the user's choices, keyed by the question
        seen.clear();
        claude.prompt("ask me");
        in("{\"type\":\"control_request\",\"request_id\":\"q1\",\"request\":{\"subtype\":\"can_use_tool\",\"tool_name\":\"AskUserQuestion\","
           "\"input\":{\"questions\":[{\"question\":\"Which color?\",\"header\":\"Color\",\"options\":[{\"label\":\"Red\"},{\"label\":\"Blue\"}],\"multiSelect\":false}]}}}");
        check(seen == QStringList { "questions 1" } && wanted.toString() == "q1" && asked.at(0).toObject().value("header").toString() == "Color",
              "AskUserQuestion is a question to the user, not a yes or no: " + seen.join(" / "));
        claude.answerQuestions(wanted, QJsonObject { { "Which color?", "Blue" } });
        const QJsonObject answered = out.last().value("response").toObject().value("response").toObject();
        check(answered.value("behavior").toString() == "allow"
              && answered.value("updatedInput").toObject().value("answers").toObject() == QJsonObject { { "Which color?", "Blue" } }
              && answered.value("updatedInput").toObject().value("questions").toArray().size() == 1,
              "the answer goes back in the tool's input, under answers");
        in("{\"type\":\"control_request\",\"request_id\":\"q2\",\"request\":{\"subtype\":\"can_use_tool\",\"tool_name\":\"AskUserQuestion\","
           "\"input\":{\"questions\":[{\"question\":\"Go on?\",\"options\":[{\"label\":\"Yes\"}]}]}}}");
        claude.answerQuestions(wanted, QJsonObject());
        check(out.last().value("response").toObject().value("response").toObject().value("behavior").toString() == "deny",
              "not answered is said as a no, so that the agent does not wait");
        in("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"ok\"}");

        seen.clear();
        claude.prompt("hello");
        in("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":true,\"result\":\"Not logged in. Please run /login\"}");
        check(seen == (QStringList { "login", "ended error" }), "not logged in is told as that: " + seen.join(" / "));
        check(toAssistantClaudeStream::describe("Read", { { "file_path", "/tmp/a.sql" } }) == "Read: /tmp/a.sql"
              && toAssistantClaudeStream::describe("mcp__tora__get_context", {}) == "get_context", "a tool in a line for the user");
    }

    if (failures)
        std::cout << failures << " check(s) failed\n";
    else
        std::cout << "assistant acp: ok\n";
    return failures ? 1 : 0;
}
