// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Checks how the assistant dock starts Claude Code: interactively, never
// with a prompt, with TOra's tools and without the ones that are off, and
// with nothing in the environment that would bill an API.
#include "assistant/toassistantlaunch.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonArray>
#include <QtCore/QFile>
#include <QtCore/QTemporaryDir>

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
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);

    const QStringList system { "HOME=/home/u", "PATH=/usr/bin", "TERM=dumb", "ANTHROPIC_API_KEY=sk-not-a-key", "anthropic_auth_token=t",
                               "CLAUDE_CODE_USE_BEDROCK=1", "ANTHROPIC_BASE_URL=https://gateway.example.com", "ANTHROPIC_MODEL=opus",
                               "ODD=a=b", "PGPASSWORD=not-a-password", "MYSQL_PWD=not-a-password", "TORA_TEST_PASS=not-a-password",
                               "tora_test_pg_pass=not-a-password" };
    const toAssistantLaunch launch = toAssistantLaunch::claudeCode("/usr/bin/claude", "/tmp/mcp.json", { "get_context", "run_query" }, false, false, "/tmp/work", system);
    check(launch.program == "/usr/bin/claude" && launch.workingDirectory == "/tmp/work", "program and directory");

    // The rule that matters most: nothing that makes Claude Code run without the user typing
    for (const char *forbidden : { "-p", "--print", "--input-format", "--output-format", "--bare", "--strict-mcp-config", "--include-partial-messages",
                                   "--dangerously-skip-permissions", "--permission-mode" })
        check(!launch.arguments.contains(forbidden), QString("not started with %1").arg(forbidden));
    check(launch.arguments.size() == 6, "nothing is passed besides the three options: " + launch.arguments.join(' '));
    check(launch.arguments.value(launch.arguments.indexOf("--mcp-config") + 1) == "/tmp/mcp.json", "TOra's tools are pointed to");
    check(launch.arguments.value(launch.arguments.indexOf("--allowedTools") + 1) == "mcp__tora__get_context,mcp__tora__run_query",
          "only TOra's tools that read need no asking; the rest is left to the agent's own mode");
    check(launch.arguments.value(launch.arguments.indexOf("--disallowedTools") + 1) == "NotebookEdit,Bash,PowerShell,WebFetch,WebSearch",
          "the tools that are off: " + launch.arguments.join(' '));
    check(toAssistantLaunch::disallowedTools(true, false) == (QStringList { "NotebookEdit", "Bash", "PowerShell" }), "with web lookups allowed the web tools stay on");
    check(toAssistantLaunch::disallowedTools(false, true) == (QStringList { "NotebookEdit", "WebFetch", "WebSearch" }), "with the shell allowed Bash stays on");
    check(!toAssistantLaunch::disallowedTools(false, false).contains("Edit") && !toAssistantLaunch::disallowedTools(false, false).contains("Write"),
          "the file tools are on: they work in the project folder");

    const QString environment = "\n" + launch.environment.join('\n') + "\n";
    check(!environment.contains("API_KEY") && !environment.contains("auth_token", Qt::CaseInsensitive) && !environment.contains("BEDROCK")
          && !environment.contains("BASE_URL"), "nothing in the environment that bills an API: " + launch.environment.join(' '));
    check(environment.contains("\nHOME=/home/u\n") && environment.contains("\nPATH=/usr/bin\n") && environment.contains("\nANTHROPIC_MODEL=opus\n")
          && environment.contains("\nODD=a=b\n"), "the rest of the environment is kept");
    check(environment.contains("\nTERM=xterm-256color\n") && !environment.contains("TERM=dumb"), "the terminal is named");
    // the passwords of databases that client libraries and TOra's tests read from the environment: no agent gets them
    check(!environment.contains("not-a-password"), "no database password in Claude Code's environment");
    check(!toAssistantLaunch::claudeEnvironment(system, true).join('\n').contains("not-a-password"),
          "nor with a company or cloud provider setup, where the rest is passed whole");
    QTemporaryDir elsewhere;
    for (const char *id : { "codex", "copilot", "gemini", "grok" })
        check(!toAssistantLaunch::terminal(toAssistantAgent::find(id), QString("/usr/bin/") + id, "/opt/tora/bin/tora", "SOCK", "/tmp/mcp.json",
                                           { "get_context" }, false, false, elsewhere.path(), system)
              .environment.join('\n').contains("not-a-password"), QString("no database password in the environment of %1").arg(id));
    check(!toAssistantLaunch::chat(toAssistantAgent::find("copilot"), "/usr/bin/copilot", false, false, "/tmp/work", system)
          .environment.join('\n').contains("not-a-password"), "no database password in the environment of a chat window's agent");

    const QJsonObject config = QJsonDocument::fromJson(toAssistantLaunch::mcpConfig("/opt/tora/bin/tora", "/run/user/1000/tora-assistant-x")).object();
    const QJsonObject server = config.value("mcpServers").toObject().value("tora").toObject();
    check(server.value("command").toString() == "/opt/tora/bin/tora"
          && server.value("args").toArray() == (QJsonArray { "--assistant-mcp", "/run/user/1000/tora-assistant-x" }), "the MCP configuration names TOra as the bridge");

    QString why;
    check(toAssistantLaunch::loggedIn("{\"loggedIn\":true,\"authMethod\":\"claude.ai\",\"subscriptionType\":\"max\"}", why) && why.isEmpty(), "logged in with an account");
    check(!toAssistantLaunch::loggedIn("{\"loggedIn\":false}", why) && why.contains("nobody is logged in"), "not logged in: " + why);
    check(!toAssistantLaunch::loggedIn("", why), "no answer counts as not logged in");
    check(!toAssistantLaunch::loggedIn("{\"loggedIn\":true,\"authMethod\":\"api_key\"}", why) && why.contains("API"), "an API key is not a login: " + why);

    // The preference for a company's or cloud provider's setup: off, nothing of it gets through; on, all of it, and such a login counts
    const QByteArray bedrock = "{\"loggedIn\":true,\"authMethod\":\"third_party\",\"apiProvider\":\"bedrock\"}";
    check(!toAssistantLaunch::loggedIn(bedrock, why), "Bedrock is refused without the preference");
    check(toAssistantLaunch::loggedIn(bedrock, why, true) && why.isEmpty(), "Bedrock is taken with the preference: " + why);
    check(!toAssistantLaunch::loggedIn("{\"loggedIn\":false}", why, true), "with the preference, nobody logged in is still nobody");
    {
        const toAssistantLaunch company = toAssistantLaunch::claudeCode("/usr/bin/claude", "/tmp/mcp.json", {}, false, false, "/tmp/work", system, true);
        check(company.environment.contains("CLAUDE_CODE_USE_BEDROCK=1") && company.environment.contains("ANTHROPIC_BASE_URL=https://gateway.example.com"),
              "with the preference the provider's settings stay: " + company.environment.join(' '));
        const toAssistantLaunch home = toAssistantLaunch::claudeCode("/usr/bin/claude", "/tmp/mcp.json", {}, false, false, "/tmp/work", system, false);
        check(!home.environment.join(' ').contains("BEDROCK") && !home.environment.join(' ').contains("ANTHROPIC_BASE_URL"),
              "without it they are taken out: " + home.environment.join(' '));
    }
    QString explanation;
    check(toAssistantLaunch::billing("{\"loggedIn\":true,\"authMethod\":\"claude.ai\",\"subscriptionType\":\"max\"}", &explanation) == "Subscription"
          && explanation.contains("Max"), "billing: subscription, " + explanation);
    check(toAssistantLaunch::billing(bedrock, &explanation) == "Bedrock" && explanation.contains("cloud account"), "billing: Bedrock, " + explanation);
    check(toAssistantLaunch::billing("{\"loggedIn\":true,\"authMethod\":\"oauth_token\",\"apiProvider\":\"firstParty\"}") == "API", "billing: a token or key");
    check(toAssistantLaunch::billing("{\"loggedIn\":false}").isEmpty(), "billing: nobody logged in");
    check(toAssistantLaunch::installUrl().startsWith("https://"), "there is a place to read how to install");

    // the other agents: each is told where TOra's tools are in its own way
    {
        QTemporaryDir project;
        const QString folder = project.path();
        const auto start = [&](const char *id, bool web, bool shell)
        {
            return toAssistantLaunch::terminal(toAssistantAgent::find(id), QString("/usr/bin/") + id, "/opt/tora/bin/tora", "SOCK", "/tmp/mcp.json",
                                               { "get_context" }, web, shell, folder, system);
        };
        const auto read = [&](const char *name)
        {
            QFile file(folder + "/" + name);
            return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        };
        QStringList ids;
        for (const toAssistantAgent &agent : toAssistantAgent::all())
            ids << agent.id;
        check(ids == (QStringList { "claude", "codex", "copilot", "gemini", "agy", "grok", "custom" }), "the agents: " + ids.join(' '));
        check(toAssistantAgent::find("claude").chat(), "Claude Code has a chat window too");
        const toAssistantLaunch claudeChat = toAssistantLaunch::claudeChat("/usr/bin/claude", "/tmp/mcp.json", { "get_context" }, false, false, folder, system);
        check(claudeChat.arguments.mid(0, 9) == (QStringList { "-p", "--input-format", "stream-json", "--output-format", "stream-json", "--verbose",
                                                               "--include-partial-messages", "--permission-prompt-tool", "stdio" })
              && claudeChat.arguments.contains("--mcp-config") && claudeChat.arguments.contains("mcp__tora__get_context")
              && claudeChat.arguments.value(claudeChat.arguments.indexOf("--disallowedTools") + 1) == "NotebookEdit,Bash,PowerShell,WebFetch,WebSearch"
              && !claudeChat.arguments.contains("--dangerously-skip-permissions") && !claudeChat.arguments.contains("--permission-mode")
              && !claudeChat.environment.join(' ').contains("ANTHROPIC_API_KEY"),
              "Claude Code for the chat window: lines of JSON, TOra's tools, the same tools off, no API key: " + claudeChat.arguments.join(' '));
        check(toAssistantAgent::find("copilot").chat() && toAssistantAgent::find("gemini").chat() && toAssistantAgent::find("grok").chat()
              && !toAssistantAgent::find("codex").chat(), "which agents speak the Agent Client Protocol themselves");
        check(start("claude", false, false).arguments.contains("--mcp-config"), "Claude Code through this door is started as before");

        toAssistantLaunch codex = start("codex", false, false);
        check(codex.problem.isEmpty() && codex.arguments.contains("mcp_servers.tora.command=\"/opt/tora/bin/tora\"")
              && codex.arguments.contains("mcp_servers.tora.args=[\"--assistant-mcp\",\"SOCK\"]") && codex.arguments.contains("web_search=\"disabled\""),
              "codex: " + codex.arguments.join(' '));
        check(environment.contains("API_KEY") == false && codex.environment.join(' ').contains("ANTHROPIC_API_KEY"),
              "another agent keeps the environment it was given: what it bills is its own affair");

        toAssistantLaunch copilot = start("copilot", true, false);
        const QJsonObject given = QJsonDocument::fromJson(copilot.arguments.value(copilot.arguments.indexOf("--additional-mcp-config") + 1).toUtf8()).object()
                                  .value("mcpServers").toObject().value("tora").toObject();
        check(given.value("command").toString() == "/opt/tora/bin/tora" && given.value("type").toString() == "local"
              && copilot.arguments.contains("--deny-tool=shell") && !copilot.arguments.contains("--deny-tool=url"), "copilot: " + copilot.arguments.join(' '));

        // gemini: a settings file in the folder, the user's own entries kept
        QDir(folder).mkpath(".gemini");
        QFile mine(folder + "/.gemini/settings.json");
        check(mine.open(QIODevice::WriteOnly), "test file written");
        mine.write("{\"theme\":\"dark\",\"mcpServers\":{\"other\":{\"command\":\"x\"}},\"tools\":{\"exclude\":[\"my_tool\",\"web_fetch\"]}}");
        mine.close();
        check(start("gemini", false, false).problem.isEmpty(), "gemini: the file is written");
        QJsonObject settings = QJsonDocument::fromJson(read(".gemini/settings.json")).object();
        check(settings.value("theme").toString() == "dark" && settings.value("mcpServers").toObject().contains("other")
              && settings.value("mcpServers").toObject().value("tora").toObject().value("args").toArray().at(1).toString() == "SOCK"
              && settings.value("tools").toObject().value("exclude").toArray() == (QJsonArray { "my_tool", "run_shell_command", "web_fetch", "google_web_search" }),
              "gemini: TOra's server is added, the rest is kept: " + QString::fromUtf8(read(".gemini/settings.json")).simplified());
        start("gemini", true, true);
        settings = QJsonDocument::fromJson(read(".gemini/settings.json")).object();
        check(settings.value("tools").toObject().value("exclude").toArray() == QJsonArray { "my_tool" }, "gemini: with web and shell allowed only the user's own exclusion is left");
        check(mine.open(QIODevice::WriteOnly | QIODevice::Truncate), "test file written");
        mine.write("this is not JSON");
        mine.close();
        check(!start("gemini", false, false).problem.isEmpty() && read(".gemini/settings.json") == "this is not JSON", "gemini: a file that is not understood is left alone, and said");

        check(start("agy", false, false).problem.isEmpty()
              && QJsonDocument::fromJson(read(".agents/mcp_config.json")).object().value("mcpServers").toObject().value("tora").toObject().value("command").toString() == "/opt/tora/bin/tora",
              "agy: its file in the folder");

        QDir(folder).mkpath(".grok");
        QFile toml(folder + "/.grok/config.toml");
        check(toml.open(QIODevice::WriteOnly), "test file written");
        toml.write("model = \"grok\"\n");
        toml.close();
        toAssistantLaunch grok = start("grok", false, false);
        check(grok.problem.isEmpty() && grok.arguments == QStringList { "--disable-web-search" } && read(".grok/config.toml").startsWith("model = \"grok\"")
              && read(".grok/config.toml").contains("[mcp_servers.tora]\ncommand = \"/opt/tora/bin/tora\"\nargs = [\"--assistant-mcp\", \"SOCK\"]"),
              "grok: its part of the file, the rest kept: " + QString::fromUtf8(read(".grok/config.toml")).simplified());
        toAssistantLaunch::terminal(toAssistantAgent::find("grok"), "/usr/bin/grok", "/opt/tora/bin/tora", "SOCK2", "/tmp/mcp.json", {}, true, false, folder, system);
        check(read(".grok/config.toml").count("[mcp_servers.tora]") == 1 && read(".grok/config.toml").contains("SOCK2") && !read(".grok/config.toml").contains("\"SOCK\""),
              "grok: started again, TOra's part is replaced, not added twice");

        const toAssistantLaunch chat = toAssistantLaunch::chat(toAssistantAgent::find("copilot"), "/usr/bin/copilot", false, false, folder, system);
        check(chat.problem.isEmpty() && chat.arguments == (QStringList { "--acp", "--deny-tool=shell", "--deny-tool=url" }), "copilot for the chat window: " + chat.arguments.join(' '));
        check(toAssistantLaunch::chat(toAssistantAgent::find("grok"), "/usr/bin/grok", true, false, folder, system).arguments == (QStringList { "agent", "stdio" }), "grok for the chat window");
        check(!toAssistantLaunch::chat(toAssistantAgent::find("codex"), "/usr/bin/codex", false, false, folder, system).problem.isEmpty(), "no chat window for an agent that has none");
        const QJsonObject server = toAssistantLaunch::chatServers("/opt/tora/bin/tora", "SOCK").at(0).toObject();
        check(server.value("name").toString() == "tora" && server.value("command").toString() == "/opt/tora/bin/tora" && !server.contains("type")
              && server.value("env").isArray() && server.value("args").toArray().size() == 2, "the tools as the protocol's session/new takes them");
    }

    if (failures)
        std::cout << failures << " check(s) failed\n";
    else
        std::cout << "assistant launch: ok\n";
    return failures ? 1 : 0;
}
