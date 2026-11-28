// Checks how the assistant dock starts Claude Code: interactively, never
// with a prompt, with TOra's tools and without the ones that are off, and
// with nothing in the environment that would bill an API.
#include "assistant/toassistantlaunch.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonArray>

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
                               "ODD=a=b" };
    const toAssistantLaunch launch = toAssistantLaunch::claudeCode("/usr/bin/claude", "/tmp/mcp.json", { "get_context", "run_query" }, false, false, "/tmp/work", system);
    check(launch.program == "/usr/bin/claude" && launch.workingDirectory == "/tmp/work", "program and directory");

    // The rule that matters most: nothing that makes Claude Code run without the user typing
    for (const char *forbidden : { "-p", "--print", "--input-format", "--output-format", "--bare", "--strict-mcp-config",
                                   "--dangerously-skip-permissions", "--permission-mode" })
        check(!launch.arguments.contains(forbidden), QString("not started with %1").arg(forbidden));
    check(launch.arguments.size() == 6, "nothing is passed besides the three options: " + launch.arguments.join(' '));
    check(launch.arguments.value(launch.arguments.indexOf("--mcp-config") + 1) == "/tmp/mcp.json", "TOra's tools are pointed to");
    check(launch.arguments.value(launch.arguments.indexOf("--allowedTools") + 1) == "mcp__tora__get_context,mcp__tora__run_query",
          "only TOra's tools that read need no asking; the rest is left to the agent's own mode");
    check(launch.arguments.value(launch.arguments.indexOf("--disallowedTools") + 1) == "NotebookEdit,Bash,WebFetch,WebSearch",
          "the tools that are off: " + launch.arguments.join(' '));
    check(toAssistantLaunch::disallowedTools(true, false) == (QStringList { "NotebookEdit", "Bash" }), "with web lookups allowed the web tools stay on");
    check(toAssistantLaunch::disallowedTools(false, true) == (QStringList { "NotebookEdit", "WebFetch", "WebSearch" }), "with the shell allowed Bash stays on");
    check(!toAssistantLaunch::disallowedTools(false, false).contains("Edit") && !toAssistantLaunch::disallowedTools(false, false).contains("Write"),
          "the file tools are on: they work in the project folder");

    const QString environment = "\n" + launch.environment.join('\n') + "\n";
    check(!environment.contains("API_KEY") && !environment.contains("auth_token", Qt::CaseInsensitive) && !environment.contains("BEDROCK")
          && !environment.contains("BASE_URL"), "nothing in the environment that bills an API: " + launch.environment.join(' '));
    check(environment.contains("\nHOME=/home/u\n") && environment.contains("\nPATH=/usr/bin\n") && environment.contains("\nANTHROPIC_MODEL=opus\n")
          && environment.contains("\nODD=a=b\n"), "the rest of the environment is kept");
    check(environment.contains("\nTERM=xterm-256color\n") && !environment.contains("TERM=dumb"), "the terminal is named");

    const QJsonObject config = QJsonDocument::fromJson(toAssistantLaunch::mcpConfig("/opt/tora/bin/tora", "/run/user/1000/tora-assistant-x")).object();
    const QJsonObject server = config.value("mcpServers").toObject().value("tora").toObject();
    check(server.value("command").toString() == "/opt/tora/bin/tora"
          && server.value("args").toArray() == (QJsonArray { "--assistant-mcp", "/run/user/1000/tora-assistant-x" }), "the MCP configuration names TOra as the bridge");

    QString why;
    check(toAssistantLaunch::loggedIn("{\"loggedIn\":true,\"authMethod\":\"claude.ai\",\"subscriptionType\":\"max\"}", why) && why.isEmpty(), "logged in with an account");
    check(!toAssistantLaunch::loggedIn("{\"loggedIn\":false}", why) && why.contains("nobody is logged in"), "not logged in: " + why);
    check(!toAssistantLaunch::loggedIn("", why), "no answer counts as not logged in");
    check(!toAssistantLaunch::loggedIn("{\"loggedIn\":true,\"authMethod\":\"api_key\"}", why) && why.contains("API"), "an API key is not a login: " + why);
    check(toAssistantLaunch::installUrl().startsWith("https://"), "there is a place to read how to install");

    if (failures)
        std::cout << failures << " check(s) failed\n";
    else
        std::cout << "assistant launch: ok\n";
    return failures ? 1 : 0;
}
