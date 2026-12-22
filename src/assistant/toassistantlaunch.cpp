// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "assistant/toassistantlaunch.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QProcess>
#include <QtCore/QSettings>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QStandardPaths>

#include <functional>

QString toAssistantLaunch::findClaude()
{
    QString found = QStandardPaths::findExecutable("claude");
    if (found.isEmpty())
        // where its installers put it, should the PATH of a desktop session lack them
        found = QStandardPaths::findExecutable("claude", { QDir::homePath() + "/.local/bin", QDir::homePath() + "/.claude/local",
                                                           QDir::homePath() + "/.claude/bin" });
    return found;
}

QStringList toAssistantLaunch::disallowedTools(bool allowWeb, bool allowShell)
{
    QStringList tools { "NotebookEdit" };
    if (!allowShell)
        tools << "Bash" << "PowerShell";   // Claude Code on Windows has a shell tool of that name too
    if (!allowWeb)
        tools << "WebFetch" << "WebSearch";
    return tools;
}

QByteArray toAssistantLaunch::mcpConfig(const QString &toraProgram, const QString &socketName)
{
    const QJsonObject server { { "command", toraProgram }, { "args", QJsonArray { "--assistant-mcp", socketName } } };
    return QJsonDocument(QJsonObject { { "mcpServers", QJsonObject { { "tora", server } } } }).toJson();
}

QStringList toAssistantLaunch::withoutApiSettings(const QStringList &environment)
{
    static const char *const names[] =
    {
        "ANTHROPIC_API_KEY", "ANTHROPIC_AUTH_TOKEN", "ANTHROPIC_BASE_URL", "ANTHROPIC_BEDROCK_BASE_URL", "ANTHROPIC_VERTEX_BASE_URL",
        "ANTHROPIC_FOUNDRY_BASE_URL", "ANTHROPIC_FOUNDRY_API_KEY", "ANTHROPIC_FOUNDRY_RESOURCE", "ANTHROPIC_CUSTOM_HEADERS",
        "CLAUDE_CODE_USE_BEDROCK", "CLAUDE_CODE_USE_VERTEX", "CLAUDE_CODE_USE_FOUNDRY", "AWS_BEARER_TOKEN_BEDROCK",
    };
    QStringList result;
    for (const QString &entry : environment)
    {
        const QString name = entry.section('=', 0, 0);
        bool drop = false;
        for (const char *each : names)
            if (name.compare(QLatin1String(each), Qt::CaseInsensitive) == 0)
                drop = true;
        if (!drop)
            result << entry;
    }
    return result;
}

toAssistantLaunch toAssistantLaunch::claudeCode(const QString &claude, const QString &mcpConfigFile, const QStringList &readingTools,
                                                bool allowWeb, bool allowShell,
                                                const QString &workingDirectory, const QStringList &systemEnvironment,
                                                bool providerSetup)
{
    toAssistantLaunch launch;
    launch.program = claude;
    // No --print, no input format, no prompt: it starts and waits for the user.
    // The user's own MCP servers and settings stay as they are.
    launch.arguments << "--mcp-config" << mcpConfigFile;
    // TOra's tools that only read need no asking each time. Whether to ask
    // before those that change something is left to Claude Code's own
    // permission mode, which the user sets.
    QStringList allowed;
    for (const QString &tool : readingTools)
        allowed << "mcp__tora__" + tool;
    if (!allowed.isEmpty())
        launch.arguments << "--allowedTools" << allowed.join(',');
    launch.arguments << "--disallowedTools" << disallowedTools(allowWeb, allowShell).join(',');
    launch.workingDirectory = workingDirectory;
    for (const QString &entry : claudeEnvironment(systemEnvironment, providerSetup))
        if (!entry.startsWith("TERM=") && !entry.startsWith("COLORTERM="))
            launch.environment << entry;
    launch.environment << "TERM=xterm-256color" << "COLORTERM=truecolor";
    return launch;
}

QStringList toAssistantLaunch::withoutDatabasePasswords(const QStringList &environment)
{
    QStringList result;
    for (const QString &entry : environment)
    {
        const QString name = entry.section('=', 0, 0).toUpper();
        if (name != QLatin1String("PGPASSWORD") && name != QLatin1String("MYSQL_PWD") && !name.startsWith(QLatin1String("TORA_TEST_")))
            result << entry;
    }
    return result;
}

QStringList toAssistantLaunch::claudeEnvironment(const QStringList &environment, bool providerSetup)
{
    return withoutDatabasePasswords(providerSetup ? environment : withoutApiSettings(environment));
}

bool toAssistantLaunch::loggedIn(const QByteArray &statusJson, QString &why, bool providerSetup)
{
    const QJsonObject status = QJsonDocument::fromJson(statusJson).object();
    if (status.isEmpty() || !status.value("loggedIn").toBool())
    {
        why = QCoreApplication::translate("toAssistantLaunch", "Claude Code is installed, but nobody is logged in.");
        return false;
    }
    // "claude.ai" is a login with an account; anything else is a key or a cloud provider
    const QString method = status.value("authMethod").toString();
    if (method != "claude.ai" && !providerSetup)
    {
        why = QCoreApplication::translate("toAssistantLaunch",
                                          "Claude Code is set up to bill an API (%1), not logged in with an account.")
              .arg(method.isEmpty() ? status.value("apiProvider").toString() : method);
        return false;
    }
    why.clear();
    return true;
}

QString toAssistantLaunch::billing(const QByteArray &statusJson, QString *explanation)
{
    const auto tr = [](const char *text)
    {
        return QCoreApplication::translate("toAssistantLaunch", text);
    };
    const QJsonObject status = QJsonDocument::fromJson(statusJson).object();
    QString name, why;
    if (!status.value("loggedIn").toBool())
        ;
    else if (status.value("authMethod").toString() == "claude.ai")
    {
        name = tr("Subscription");
        const QString plan = status.value("subscriptionType").toString();
        why = plan.isEmpty() ? tr("Claude Code runs on your claude.ai login: it uses your subscription, not billed per use.")
              : tr("Claude Code runs on your claude.ai login: it uses your %1 subscription, not billed per use.").arg(plan.left(1).toUpper() + plan.mid(1));
    }
    else
    {
        const QString provider = status.value("apiProvider").toString();
        name = provider == "bedrock" ? QStringLiteral("Bedrock") : provider == "vertex" ? QStringLiteral("Vertex")
               : provider == "foundry" ? QStringLiteral("Foundry") : tr("API");
        why = name == tr("API")
              ? tr("Claude Code runs through a company gateway or a key set up on this computer: billed to that account, not to a Claude subscription.")
              : tr("Claude Code runs through %1 as set up on this computer: billed to that cloud account, not to a Claude subscription.").arg(name);
    }
    if (explanation)
        *explanation = why;
    return name;
}

QString toAssistantLaunch::installUrl()
{
    return QStringLiteral("https://code.claude.com/docs/en/setup");
}

// ---- the agents

QList<toAssistantAgent> toAssistantAgent::all()
{
    const auto tr = [](const char *text)
    {
        return QCoreApplication::translate("toAssistantAgent", text);
    };
    QList<toAssistantAgent> agents;
    // in the chat window Claude Code is talked to in its own way, not in the common protocol: see claudeChat()
    agents << toAssistantAgent { "claude", "Claude Code", { "claude" }, { "-p" }, "https://code.claude.com/docs/en/setup", QString() };
    agents << toAssistantAgent { "codex", "Codex (ChatGPT)", { "codex" }, {}, "https://github.com/openai/codex",
                                 tr("Not yet tried with TOra. Its own sandbox and approval settings decide what it may do on this computer.") };
    agents << toAssistantAgent { "copilot", "GitHub Copilot CLI", { "copilot" }, { "--acp" },
                                 "https://docs.github.com/en/copilot/how-tos/copilot-cli/set-up-copilot-cli/install-copilot-cli",
                                 tr("Not yet tried with TOra.") };
    agents << toAssistantAgent { "gemini", "Gemini CLI", { "gemini" }, { "--acp" }, "https://github.com/google-gemini/gemini-cli",
                                 tr("Not yet tried with TOra. It reads TOra's tools from .gemini/settings.json in the project folder, and asks you to trust that folder.") };
    agents << toAssistantAgent { "agy", "Antigravity CLI", { "agy" }, { "acp" }, "https://antigravity.google/docs/getting-started/",
                                 tr("Not yet tried with TOra. It reads TOra's tools from .agents/mcp_config.json in the project folder. TOra cannot switch its shell and web tools off.") };
    agents << toAssistantAgent { "grok", "Grok", { "grok" }, { "agent", "stdio" }, "https://docs.x.ai/build/overview",
                                 tr("Not yet tried with TOra. It reads TOra's tools from .grok/config.toml in the project folder. TOra cannot switch its shell tool off.") };
    // What the user sets up themselves
    toAssistantAgent custom { "custom", tr("Another agent..."), {}, {}, QString(),
                              tr("A command of your own. {mcp_config} stands for a JSON file naming TOra's MCP server, {tora} and {socket} for its command and argument.") };
    const QStringList chatCommand = QProcess::splitCommand(QSettings().value("Assistant/CustomChatCommand").toString());
    const QStringList terminalCommand = QProcess::splitCommand(QSettings().value("Assistant/CustomCommand").toString());
    if (!terminalCommand.isEmpty())
        custom.programs << terminalCommand.first();
    else if (!chatCommand.isEmpty())
        custom.programs << chatCommand.first();
    if (chatCommand.size() > 1)
        custom.chatArguments = chatCommand.mid(1);
    else if (!chatCommand.isEmpty())
        custom.chatArguments << QString(); // a program that speaks the protocol without arguments
    agents << custom;
    return agents;
}

toAssistantAgent toAssistantAgent::find(const QString &id)
{
    const QList<toAssistantAgent> agents = all();
    for (const toAssistantAgent &agent : agents)
        if (agent.id == id)
            return agent;
    return agents.first();
}

QString toAssistantAgent::program() const
{
    for (const QString &name : programs)
    {
        QString found = QStandardPaths::findExecutable(name);
        if (found.isEmpty())
            // where installers put such programs, should the PATH of a desktop session lack them
            found = QStandardPaths::findExecutable(name, { QDir::homePath() + "/.local/bin", QDir::homePath() + "/.claude/local",
                                                           QDir::homePath() + "/.claude/bin", QDir::homePath() + "/.npm-global/bin",
                                                           "/usr/local/bin" });
        if (!found.isEmpty())
            return found;
    }
    return QString();
}

namespace
{
    QStringList terminalEnvironment(const QStringList &systemEnvironment, bool claude)
    {
        QStringList environment;
        // Claude Code is kept from billing an API. What other agents bill is their own affair, and their settings stay.
        for (const QString &entry : toAssistantLaunch::withoutDatabasePasswords(claude ? toAssistantLaunch::withoutApiSettings(systemEnvironment) : systemEnvironment))
            if (!entry.startsWith("TERM=") && !entry.startsWith("COLORTERM="))
                environment << entry;
        return environment << "TERM=xterm-256color" << "COLORTERM=truecolor";
    }

    // A text as a string of TOML or JSON: in quotes, with what needs it escaped
    QString quoted(const QString &text)
    {
        QString result = text;
        return "\"" + result.replace('\\', "\\\\").replace('"', "\\\"") + "\"";
    }

    // The JSON file of an agent in the project folder, with TOra's server
    // put into its "mcpServers" and everything else in it kept.
    QString mergeJson(const QString &file, const QJsonObject &server, const std::function<void(QJsonObject &)> &more = nullptr)
    {
        QJsonObject root;
        QFile existing(file);
        if (existing.exists())
        {
            if (!existing.open(QIODevice::ReadOnly))
                return QCoreApplication::translate("toAssistantLaunch", "%1 cannot be read.").arg(QDir::toNativeSeparators(file));
            const QByteArray content = existing.readAll();
            existing.close();
            QJsonParseError error;
            const QJsonDocument document = QJsonDocument::fromJson(content, &error);
            // a file that is not understood is not written over
            if (!content.trimmed().isEmpty() && (error.error != QJsonParseError::NoError || !document.isObject()))
                return QCoreApplication::translate("toAssistantLaunch", "%1 is not a JSON object; TOra does not touch it. Add TOra's server to it yourself, or move it away.")
                       .arg(QDir::toNativeSeparators(file));
            root = document.object();
        }
        QJsonObject servers = root.value("mcpServers").toObject();
        servers.insert("tora", server);
        root.insert("mcpServers", servers);
        if (more)
            more(root);
        QDir().mkpath(QFileInfo(file).absolutePath());
        QFile out(file);
        if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate) || out.write(QJsonDocument(root).toJson()) < 0)
            return QCoreApplication::translate("toAssistantLaunch", "%1 cannot be written.").arg(QDir::toNativeSeparators(file));
        return QString();
    }

    // The same for a TOML file: TOra's part stands between two marked lines and is replaced; the rest is kept.
    QString mergeToml(const QString &file, const QString &block)
    {
        static const QString begin = "# >>> TOra's tools; this part is rewritten by TOra", end = "# <<< TOra's tools";
        QString content;
        QFile existing(file);
        if (existing.exists())
        {
            if (!existing.open(QIODevice::ReadOnly))
                return QCoreApplication::translate("toAssistantLaunch", "%1 cannot be read.").arg(QDir::toNativeSeparators(file));
            content = QString::fromUtf8(existing.readAll());
            existing.close();
        }
        const qsizetype from = content.indexOf(begin), to = content.indexOf(end);
        if (from >= 0 && to > from)
            content.remove(from, to + end.size() - from);
        else if (content.contains("[mcp_servers.tora]"))
            return QCoreApplication::translate("toAssistantLaunch", "%1 has a server named tora that TOra did not write; TOra does not touch it.")
                   .arg(QDir::toNativeSeparators(file));
        content = content.trimmed();
        if (!content.isEmpty())
            content += "\n\n";
        content += begin + "\n" + block + end + "\n";
        QDir().mkpath(QFileInfo(file).absolutePath());
        QFile out(file);
        if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate) || out.write(content.toUtf8()) < 0)
            return QCoreApplication::translate("toAssistantLaunch", "%1 cannot be written.").arg(QDir::toNativeSeparators(file));
        return QString();
    }
}

toAssistantLaunch toAssistantLaunch::terminal(const toAssistantAgent &agent, const QString &program, const QString &toraProgram,
                                              const QString &socketName, const QString &mcpConfigFile, const QStringList &readingTools,
                                              bool allowWeb, bool allowShell, const QString &workingDirectory,
                                              const QStringList &systemEnvironment, bool providerSetup)
{
    if (agent.id == "claude")
        return claudeCode(program, mcpConfigFile, readingTools, allowWeb, allowShell, workingDirectory, systemEnvironment, providerSetup);

    toAssistantLaunch launch;
    launch.program = program;
    launch.workingDirectory = workingDirectory;
    launch.environment = terminalEnvironment(systemEnvironment, false);
    const QJsonObject server { { "command", toraProgram }, { "args", QJsonArray { "--assistant-mcp", socketName } } };
    const QDir folder(workingDirectory);

    if (agent.id == "codex")
    {
        // its configuration, overridden for this start alone
        launch.arguments << "-c" << "mcp_servers.tora.command=" + quoted(toraProgram)
                         << "-c" << "mcp_servers.tora.args=[\"--assistant-mcp\"," + quoted(socketName) + "]";
        if (!allowWeb)
            launch.arguments << "-c" << "web_search=\"disabled\"";
    }
    else if (agent.id == "copilot")
    {
        QJsonObject local = server;
        local.insert("type", "local");
        local.insert("tools", QJsonArray { "*" });
        launch.arguments << "--additional-mcp-config"
                         << QString::fromUtf8(QJsonDocument(QJsonObject { { "mcpServers", QJsonObject { { "tora", local } } } }).toJson(QJsonDocument::Compact));
        if (!allowShell)
            launch.arguments << "--deny-tool=shell";
        if (!allowWeb)
            launch.arguments << "--deny-tool=url";
    }
    else if (agent.id == "gemini")
    {
        launch.problem = mergeJson(folder.filePath(".gemini/settings.json"), server, [allowWeb, allowShell](QJsonObject &root)
        {
            // its own tools that are off: those of TOra's choosing are taken out and put in anew, the user's stay
            QJsonObject tools = root.value("tools").toObject();
            QJsonArray exclude;
            for (const QJsonValue &name : tools.value("exclude").toArray())
                if (name != "run_shell_command" && name != "web_fetch" && name != "google_web_search")
                    exclude << name;
            if (!allowShell)
                exclude << "run_shell_command";
            if (!allowWeb)
                exclude << "web_fetch" << "google_web_search";
            tools.insert("exclude", exclude);
            root.insert("tools", tools);
        });
    }
    else if (agent.id == "agy")
        launch.problem = mergeJson(folder.filePath(".agents/mcp_config.json"), server);
    else if (agent.id == "grok")
    {
        launch.problem = mergeToml(folder.filePath(".grok/config.toml"),
                                   "[mcp_servers.tora]\ncommand = " + quoted(toraProgram) + "\nargs = [\"--assistant-mcp\", " + quoted(socketName) + "]\n");
        if (!allowWeb)
            launch.arguments << "--disable-web-search";
    }
    else
    {
        // the user's own command
        QStringList command = QProcess::splitCommand(QSettings().value("Assistant/CustomCommand").toString());
        if (command.isEmpty())
        {
            launch.problem = QCoreApplication::translate("toAssistantLaunch", "No command is set for the terminal.");
            return launch;
        }
        command.removeFirst();
        for (QString &argument : command)
            argument.replace("{mcp_config}", mcpConfigFile).replace("{tora}", toraProgram).replace("{socket}", socketName);
        launch.arguments = command;
    }
    return launch;
}

toAssistantLaunch toAssistantLaunch::chat(const toAssistantAgent &agent, const QString &program, bool allowWeb, bool allowShell,
                                          const QString &workingDirectory, const QStringList &systemEnvironment)
{
    toAssistantLaunch launch;
    launch.program = program;
    launch.workingDirectory = workingDirectory;
    launch.environment = withoutDatabasePasswords(systemEnvironment);
    if (!agent.chat())
    {
        launch.problem = QCoreApplication::translate("toAssistantLaunch", "%1 has no chat window in TOra; use the terminal.").arg(agent.name);
        return launch;
    }
    for (const QString &argument : agent.chatArguments)
        if (!argument.isEmpty())
            launch.arguments << argument;
    if (agent.id == "copilot")
    {
        if (!allowShell)
            launch.arguments << "--deny-tool=shell";
        if (!allowWeb)
            launch.arguments << "--deny-tool=url";
    }
    else if (agent.id == "grok" && !allowWeb)
        launch.arguments << "--disable-web-search";
    return launch;
}

toAssistantLaunch toAssistantLaunch::claudeChat(const QString &claude, const QString &mcpConfigFile, const QStringList &readingTools,
                                                bool allowWeb, bool allowShell, const QString &workingDirectory,
                                                const QStringList &systemEnvironment, bool providerSetup)
{
    // the same as for the terminal, and in front of it what makes Claude Code talk in lines of JSON
    toAssistantLaunch launch = claudeCode(claude, mcpConfigFile, readingTools, allowWeb, allowShell, workingDirectory, systemEnvironment, providerSetup);
    // "--permission-prompt-tool stdio": what Claude Code would ask the user it asks the program at the other end, here
    launch.arguments = QStringList { "-p", "--input-format", "stream-json", "--output-format", "stream-json", "--verbose",
                                     "--include-partial-messages", "--permission-prompt-tool", "stdio" } + launch.arguments;
    return launch;
}

QJsonArray toAssistantLaunch::chatServers(const QString &toraProgram, const QString &socketName)
{
    // a server on standard input and output has no "type"; "env" has to be there
    return QJsonArray { QJsonObject { { "name", "tora" }, { "command", toraProgram },
                                      { "args", QJsonArray { "--assistant-mcp", socketName } }, { "env", QJsonArray() } } };
}
