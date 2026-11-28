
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

#include "assistant/toassistantlaunch.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QStandardPaths>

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
        tools << "Bash";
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
                                                const QString &workingDirectory, const QStringList &systemEnvironment)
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
    for (const QString &entry : withoutApiSettings(systemEnvironment))
        if (!entry.startsWith("TERM=") && !entry.startsWith("COLORTERM="))
            launch.environment << entry;
    launch.environment << "TERM=xterm-256color" << "COLORTERM=truecolor";
    return launch;
}

bool toAssistantLaunch::loggedIn(const QByteArray &statusJson, QString &why)
{
    const QJsonObject status = QJsonDocument::fromJson(statusJson).object();
    if (status.isEmpty() || !status.value("loggedIn").toBool())
    {
        why = QCoreApplication::translate("toAssistantLaunch", "Claude Code is installed, but nobody is logged in.");
        return false;
    }
    // "claude.ai" is a login with an account; anything else is a key or a cloud provider
    const QString method = status.value("authMethod").toString();
    if (method != "claude.ai")
    {
        why = QCoreApplication::translate("toAssistantLaunch",
                                          "Claude Code is set up to bill an API (%1), not logged in with an account. TOra does not start it that way.")
              .arg(method.isEmpty() ? status.value("apiProvider").toString() : method);
        return false;
    }
    why.clear();
    return true;
}

QString toAssistantLaunch::installUrl()
{
    return QStringLiteral("https://code.claude.com/docs/en/setup");
}
