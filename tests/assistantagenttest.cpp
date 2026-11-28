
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

// Checks the conversation of the AI assistant without a network and without
// a database: what is sent to each of the three services, that the tools
// the model asks for are run and answered in the form the service expects,
// and that every way a turn can end is told to the user.
#include "assistant/toassistantagent.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QJsonDocument>
#include <QtCore/QMap>
#include <QtCore/QTimeZone>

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
        void run(const toAssistantStatement &statement, const QString &, const QStringList &binds,
                 int, std::function<void(const Rows &)> done) override
        {
            ran << QString::fromLatin1(statement.id);
            bound << binds;
            done(answers.value(QString::fromLatin1(statement.id)));
        }
        QString currentSchema() const override { return "SCOTT"; }
        QString editorStatement() const override { return QString(); }
        void proposeSql(const QString &sql, const QString &) override { proposed << sql; }
        bool sampleRowsAllowed() const override { return false; }
        bool hasTransaction() const override { return false; }

        QMap<QString, Rows> answers;
        QStringList ran, proposed;
        QList<QStringList> bound;
};

// Answers with what the test has lined up, and keeps what was sent
class Service : public toAssistantTransport
{
    public:
        void post(const toAssistantHttpRequest &request,
                  std::function<void(int, const QByteArray &, const QString &)> done) override
        {
            sent << request;
            if (hold)
            {
                held = done;
                return;
            }
            if (replies.isEmpty())
            {
                done(0, QByteArray(), "nothing lined up");
                return;
            }
            const Reply reply = replies.takeFirst();
            done(reply.status, QJsonDocument(reply.body).toJson(QJsonDocument::Compact), reply.error);
        }
        struct Reply
        {
            int status;
            QJsonObject body;
            QString error;
        };
        void reply(const QJsonArray &content, const char *stopReason, int in = 100, int out = 10)
        {
            replies << Reply { 200, QJsonObject { { "role", "assistant" }, { "content", content }, { "stop_reason", stopReason },
                { "usage", QJsonObject { { "input_tokens", in }, { "output_tokens", out } } } }, QString() };
        }
        QJsonObject body(qsizetype at) const
        {
            return QJsonDocument::fromJson(sent.value(at).body).object();
        }
        QList<Reply> replies;
        QList<toAssistantHttpRequest> sent;
        bool hold = false;
        std::function<void(int, const QByteArray &, const QString &)> held;
};

class Screen : public toAssistantObserver
{
    public:
        void said(const QString &text) override { log << "said: " + text; }
        void toolCalled(const QString &name, const QJsonObject &) override { log << "call: " + name; }
        void toolAnswered(const QString &name, const QJsonObject &, bool failed) override
        {
            log << QString(failed ? "failed: " : "answer: ") + name;
        }
        void usageChanged(const toAssistantUsage &) override {}
        void finished(const QString &problem) override { log << "finished: " + problem; }
        QStringList log;
};

QJsonObject text(const QString &t)
{
    return QJsonObject { { "type", "text" }, { "text", t } };
}

QJsonObject toolUse(const char *id, const char *name, const QJsonObject &input)
{
    return QJsonObject { { "type", "tool_use" }, { "id", id }, { "name", name }, { "input", input } };
}

QByteArray headerOf(const toAssistantHttpRequest &request, const char *name)
{
    for (const auto &header : request.headers)
        if (header.first.toLower() == QByteArray(name).toLower())
            return header.second;
    return QByteArray();
}

toAssistantCredentials key()
{
    toAssistantCredentials credentials;
    credentials.secret = "sk-test-not-a-key";
    return credentials;
}

void requests()
{
    const QDateTime now(QDate(2026, 11, 28), QTime(12, 0, 0), QTimeZone::UTC);
    const QJsonObject body { { "max_tokens", 16 } };

    toAssistantBackend anthropic;
    toAssistantHttpRequest request = toAssistantBuildRequest(anthropic, key(), body, now);
    check(request.url.toString() == "https://api.anthropic.com/v1/messages", "Anthropic: address " + request.url.toString());
    check(headerOf(request, "x-api-key") == "sk-test-not-a-key", "Anthropic: the key is in x-api-key");
    check(!headerOf(request, "anthropic-version").isEmpty(), "Anthropic: the version is named");
    check(headerOf(request, "content-type") == "application/json", "Anthropic: content type");
    QJsonObject sent = QJsonDocument::fromJson(request.body).object();
    check(sent.value("model").toString() == "claude-opus-5-5", "Anthropic: model");
    check(!request.body.contains("sk-test"), "Anthropic: the key is not in the body");
    check(anthropic.incomplete().isEmpty(), "Anthropic: nothing missing");

    toAssistantBackend bedrock;
    bedrock.kind = toAssistantBackend::Bedrock;
    bedrock.auth = toAssistantBackend::AwsSignature;
    check(!bedrock.incomplete().isEmpty(), "Bedrock: a region is asked for");
    bedrock.region = "us-east-1";
    toAssistantCredentials aws;
    aws.awsAccessKey = "AKIDEXAMPLE";
    aws.awsSecretKey = "wJalrXUtnFEMI/K7MDENG+bPxRfiCYEXAMPLEKEY";
    request = toAssistantBuildRequest(bedrock, aws, body, now);
    check(request.url.toString() == "https://bedrock-mantle.us-east-1.api.aws/anthropic/v1/messages", "Bedrock: address " + request.url.toString());
    check(request.body == "{\"max_tokens\":16,\"model\":\"anthropic.claude-opus-5-5\"}", "Bedrock: body " + QString::fromUtf8(request.body));
    // the signature Amazon's own library (botocore) computes for this request
    check(headerOf(request, "authorization").endsWith("Signature=d5116773561da33a25fbf8a3c222e4511faef31dd0361fcd99e8c5cb7c94da00"),
          "Bedrock: signature " + QString::fromLatin1(headerOf(request, "authorization")));
    check(headerOf(request, "x-amz-date") == "20261128T120000Z", "Bedrock: date");
    check(headerOf(request, "x-amz-security-token").isEmpty(), "Bedrock: no session token unless there is one");
    check(!request.body.contains("fallbacks") && headerOf(request, "anthropic-beta").isEmpty(), "Bedrock: nothing only Anthropic's service knows");
    aws.awsSessionToken = "token";
    request = toAssistantBuildRequest(bedrock, aws, body, now);
    check(headerOf(request, "x-amz-security-token") == "token", "Bedrock: session token");
    check(headerOf(request, "authorization").contains("x-amz-security-token"), "Bedrock: the session token is signed");
    bedrock.auth = toAssistantBackend::BearerToken;
    request = toAssistantBuildRequest(bedrock, key(), body, now);
    check(headerOf(request, "authorization") == "Bearer sk-test-not-a-key", "Bedrock: bearer token");

    toAssistantBackend foundry;
    foundry.kind = toAssistantBackend::Foundry;
    check(!foundry.incomplete().isEmpty(), "Foundry: a resource is asked for");
    foundry.resource = "example";
    foundry.model = "my-deployment";
    request = toAssistantBuildRequest(foundry, key(), body, now);
    check(request.url.toString() == "https://example.services.ai.azure.com/anthropic/v1/messages", "Foundry: address " + request.url.toString());
    check(headerOf(request, "api-key") == "sk-test-not-a-key" || headerOf(request, "x-api-key") == "sk-test-not-a-key", "Foundry: key");
    check(QJsonDocument::fromJson(request.body).object().value("model").toString() == "my-deployment", "Foundry: the deployment is the model");
    foundry.auth = toAssistantBackend::BearerToken;
    request = toAssistantBuildRequest(foundry, key(), body, now);
    check(headerOf(request, "authorization") == "Bearer sk-test-not-a-key", "Foundry: Entra token");

    anthropic.baseUrl = "https://gateway.example.com/llm";
    request = toAssistantBuildRequest(anthropic, key(), body, now);
    check(request.url.toString() == "https://gateway.example.com/llm/v1/messages", "gateway: address " + request.url.toString());
}

struct Talk
{
    Database database;
    Service service;
    Screen screen;
    toAssistantBackend backend;
    toAssistantAgent agent { backend, key, service, database, screen };
};

void conversation()
{
    // a question answered with the help of two tools asked for at once
    {
        Talk t;
        toAssistantContext::Rows columns;
        columns.rows = { { "EMPNO", "NUMBER(4)", "N", "", "" } };
        t.database.answers["describe_table.columns"] = columns;
        t.agent.setConnection("test db", "Oracle 26ai");
        t.service.reply({ text("Let me look."), toolUse("tu_1", "list_objects", { { "name_like", "EMP%" } }),
                          toolUse("tu_2", "no_such_tool", {}) }, "tool_use");
        t.service.reply({ text("EMP has one column.") }, "end_turn", 300, 20);
        t.agent.ask("what is in EMP?");

        check(t.service.sent.size() == 2, QString("two requests, got %1").arg(t.service.sent.size()));
        check(!t.agent.busy(), "the turn is over");
        check(t.screen.log.value(0) == "said: Let me look." && t.screen.log.value(1) == "call: list_objects"
              && t.screen.log.value(3) == "call: no_such_tool" && t.screen.log.value(4) == "failed: no_such_tool"
              && t.screen.log.value(5) == "said: EMP has one column." && t.screen.log.value(6) == "finished: ",
              "what the screen is told: " + t.screen.log.join(" / "));

        const QJsonObject first = t.service.body(0);
        check(first.value("max_tokens").toInt() > 0, "max_tokens is set");
        check(first.value("tools").toArray().size() > 5, "the tools are sent");
        check(first.value("messages").toArray().size() == 1, "first request: the question alone");
        const QJsonArray system = first.value("system").toArray();
        check(system.size() == 2 && system[0].toObject().contains("cache_control") && !system[1].toObject().contains("cache_control"),
              "system prompt: the fixed part is marked for the cache, the connection's is not");
        check(system[1].toObject().value("text").toString().contains("test db")
              && system[1].toObject().value("text").toString().contains("SCOTT"), "system prompt names connection and schema");
        check(!t.service.sent[0].body.contains("sk-test"), "the key is not in the body");
        for (const QJsonValue &tool : first.value("tools").toArray())
            check(tool.toObject().value("name").toString() != "sample_rows", "sample_rows is not offered unless switched on");

        const QJsonArray messages = t.service.body(1).value("messages").toArray();
        check(messages.size() == 3, QString("second request: question, answer, results; got %1").arg(messages.size()));
        check(messages[1].toObject().value("role").toString() == "assistant"
              && messages[1].toObject().value("content").toArray().size() == 3, "the model's answer goes back whole");
        const QJsonArray results = messages[2].toObject().value("content").toArray();
        check(messages[2].toObject().value("role").toString() == "user" && results.size() == 2, "both results in one message");
        check(results[0].toObject().value("tool_use_id").toString() == "tu_1" && !results[0].toObject().contains("is_error")
              && results[1].toObject().value("tool_use_id").toString() == "tu_2" && results[1].toObject().value("is_error").toBool(),
              "results carry their ids, the unknown tool an error");
        check(t.agent.usage().inputTokens == 400 && t.agent.usage().outputTokens == 30 && t.agent.usage().requests == 2, "usage adds up");
    }

    // a tool that is switched off is not run even if the model names it
    {
        Talk t;
        t.agent.setEnabledTools({ "list_objects" });
        t.service.reply({ toolUse("tu_1", "describe_table", { { "table", "EMP" } }) }, "tool_use");
        t.service.reply({ text("ok") }, "end_turn");
        t.agent.ask("describe EMP");
        check(t.database.ran.isEmpty(), "a tool that is off runs nothing: " + t.database.ran.join(","));
        check(t.service.body(0).value("tools").toArray().size() == 1, "only the enabled tool is offered");
        check(t.screen.log.contains("failed: describe_table"), "and the model is told");
    }

    // the ways a turn ends early
    {
        Talk t;
        t.service.replies << Service::Reply { 401, QJsonObject { { "type", "error" },
            { "error", QJsonObject { { "type", "authentication_error" }, { "message", "invalid x-api-key" } } } }, QString() };
        t.agent.ask("hello");
        check(t.screen.log.value(0).contains("refused the credentials") && t.screen.log.value(0).contains("invalid x-api-key"),
              "401: " + t.screen.log.join(" / "));
        check(!t.screen.log.join(" ").contains("sk-test"), "the key is not in the message");
        check(!t.agent.busy(), "401: not busy");

        t.screen.log.clear();
        t.service.replies << Service::Reply { 0, QJsonObject(), "Host not found" };
        t.agent.ask("hello");
        check(t.screen.log.value(0).contains("could not be reached") && t.screen.log.value(0).contains("Host not found"),
              "no network: " + t.screen.log.join(" / "));

        t.screen.log.clear();
        t.service.replies << Service::Reply { 529, QJsonObject { { "error", QJsonObject { { "type", "overloaded_error" }, { "message", "Overloaded" } } } }, QString() };
        t.agent.ask("hello");
        check(t.screen.log.value(0).contains("busy"), "529: " + t.screen.log.join(" / "));

        t.screen.log.clear();
        t.service.replies << Service::Reply { 200, QJsonObject { { "content", QJsonArray() }, { "stop_reason", "refusal" },
            { "stop_details", QJsonObject { { "category", "cyber" } } }, { "usage", QJsonObject() } }, QString() };
        const qsizetype before = t.agent.messages().size();
        t.agent.ask("hello");
        check(t.screen.log.value(0).contains("declined") && t.screen.log.value(0).contains("cyber"), "refusal: " + t.screen.log.join(" / "));
        check(t.agent.messages().size() == before + 1, "refusal: nothing of the model's is kept");

        t.screen.log.clear();
        t.service.reply({ text("and so") }, "max_tokens");
        t.agent.ask("hello");
        check(t.screen.log.value(1).contains("cut off"), "max_tokens: " + t.screen.log.join(" / "));

        t.screen.log.clear();
        t.service.reply({ text("wait") }, "pause_turn");
        t.service.reply({ text("done") }, "end_turn");
        t.agent.ask("hello");
        check(t.screen.log.join(" / ") == "said: wait / said: done / finished: ", "pause_turn goes on: " + t.screen.log.join(" / "));
    }

    // a model that never stops calling tools is stopped
    {
        Talk t;
        for (int i = 0; i < toAssistantAgent::MaxRounds + 5; ++i)
            t.service.reply({ toolUse("tu", "list_objects", {}) }, "tool_use");
        t.agent.ask("loop");
        check(t.service.sent.size() == toAssistantAgent::MaxRounds + 1, QString("stopped after the limit: %1 requests").arg(t.service.sent.size()));
        check(t.screen.log.last().contains("rounds"), "and says so: " + t.screen.log.last());
        const QJsonObject last = t.agent.messages().last().toObject();
        check(last.value("role").toString() == "user"
              && last.value("content").toArray().first().toObject().value("type").toString() == "tool_result",
              "the last call still has its result, so the conversation can go on");
    }

    // stopping: the answer that comes afterwards is dropped
    {
        Talk t;
        t.service.hold = true;
        t.agent.ask("slow");
        check(t.agent.busy(), "busy while waiting");
        t.agent.cancel();
        check(!t.agent.busy() && t.screen.log.last().contains("Stopped"), "stopped");
        const qsizetype size = t.agent.messages().size();
        t.service.held(200, "{\"content\":[{\"type\":\"text\",\"text\":\"late\"}],\"stop_reason\":\"end_turn\"}", QString());
        check(t.agent.messages().size() == size && !t.screen.log.contains("said: late"), "a late answer is dropped");
    }

    // without what the service needs nothing is sent
    {
        Talk t;
        toAssistantBackend bedrock;
        bedrock.kind = toAssistantBackend::Bedrock;
        toAssistantAgent agent(bedrock, key, t.service, t.database, t.screen);
        agent.ask("hello");
        check(t.service.sent.isEmpty() && t.screen.log.size() == 1 && !agent.busy(), "incomplete settings: nothing sent, and said");
    }
}

void cost()
{
    toAssistantUsage usage;
    usage.inputTokens = 1000000;
    usage.outputTokens = 100000;
    usage.cacheReadTokens = 2000000;
    check(qAbs(usage.estimatedCost("claude-opus-5-5") - (4.0 + 2.0 + 0.4)) < 1e-9, QString("cost: %1").arg(usage.estimatedCost("claude-opus-5-5")));
    check(qAbs(usage.estimatedCost("anthropic.claude-opus-5-5") - 6.4) < 1e-9, "cost: Bedrock's name for the model");
    check(usage.estimatedCost("my-deployment") < 0, "cost: unknown for a name that is not a model");
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    requests();
    conversation();
    cost();
    if (failures)
        std::cout << failures << " check(s) failed\n";
    else
        std::cout << "assistant agent: ok\n";
    return failures ? 1 : 0;
}
