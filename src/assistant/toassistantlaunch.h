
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

#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QJsonArray>
#include <QtCore/QList>
#include <QtCore/QString>
#include <QtCore/QStringList>

/** An agent program the assistant dock can run: one the user has installed
 * and logged in to themselves. TOra knows how each is started and how it
 * is told where TOra's tools are; nothing else about them.
 *
 * What is known of the agents other than Claude Code is from their
 * documentation: none of them has been run with TOra yet.
 */
struct toAssistantAgent
{
    QString id;   // for the settings: "claude", "codex", ...
    QString name; // for the user
    /** The names its program goes by */
    QStringList programs;
    /** How it is started to speak the Agent Client Protocol, for the chat
     * window; empty if it does not, or may not be driven that way */
    QStringList chatArguments;
    QString installUrl;
    /** What the user should know before choosing it; may be empty */
    QString note;

    bool chat() const
    {
        return !chatArguments.isEmpty();
    }
    /** Where its program is on this machine; empty if it is not installed */
    QString program() const;

    /** Those TOra knows, and one the user describes themselves ("custom") */
    static QList<toAssistantAgent> all();
    static toAssistantAgent find(const QString &id);
};

/** How the user's own Claude Code is started in the assistant dock.
 *
 * It is the interactive program, in a terminal, for the user to type into:
 * TOra never sends it a prompt, and never starts it in a mode that takes
 * one from a program. All TOra adds is where its tools are (an MCP server)
 * and which of Claude Code's own tools are off.
 */
struct toAssistantLaunch
{
    QString program;
    QStringList arguments;
    /** The whole environment, as NAME=value */
    QStringList environment;
    QString workingDirectory;

    /** Why it cannot be started, for the user; empty if it can */
    QString problem;

    /** How an agent is started in the terminal, for the user to type
     * into, with TOra's tools. Some agents read where the tools are from a
     * file in the folder they work in; that file is written here, only
     * the entry "tora" in it, and what else it holds is kept.
     * @param program from toAssistantAgent::program()
     * @param mcpConfigFile a file of the session holding mcpConfig(), for agents that take one */
    static toAssistantLaunch terminal(const toAssistantAgent &agent, const QString &program, const QString &toraProgram,
                                      const QString &socketName, const QString &mcpConfigFile, const QStringList &readingTools,
                                      bool allowWeb, bool allowShell, const QString &workingDirectory,
                                      const QStringList &systemEnvironment);
    /** How an agent is started for the chat window: it speaks the Agent
     * Client Protocol on its standard input and output. The tools go to it
     * in the protocol (chatServers), not on the command line. */
    static toAssistantLaunch chat(const toAssistantAgent &agent, const QString &program, bool allowWeb, bool allowShell,
                                  const QString &workingDirectory, const QStringList &systemEnvironment);
    /** How Claude Code is started for the chat window: in its mode for
     * programs, with JSON lines both ways (see toAssistantClaudeStream).
     * As in the terminal, TOra's reading tools are allowed beforehand and
     * its own shell and web tools are off unless allowed; for the rest it
     * asks, and the chat window passes the question on. */
    static toAssistantLaunch claudeChat(const QString &claude, const QString &mcpConfigFile, const QStringList &readingTools,
                                        bool allowWeb, bool allowShell, const QString &workingDirectory,
                                        const QStringList &systemEnvironment);
    /** TOra's tools as the protocol's session/new takes them */
    static QJsonArray chatServers(const QString &toraProgram, const QString &socketName);

    /** The claude program on this machine; empty if there is none */
    static QString findClaude();

    /** @param claude the program, from findClaude()
     * @param mcpConfigFile a file holding mcpConfig(), written by the caller
     * @param readingTools TOra's tools that only read: these need no asking
     * @param allowWeb leave Claude Code's WebFetch and WebSearch on
     * @param allowShell leave its Bash tool on
     * @param systemEnvironment the environment of TOra, NAME=value */
    static toAssistantLaunch claudeCode(const QString &claude, const QString &mcpConfigFile, const QStringList &readingTools,
                                        bool allowWeb, bool allowShell,
                                        const QString &workingDirectory, const QStringList &systemEnvironment);

    /** Claude Code's own tools that are off in the dock. Its tools for
     * files stay on: they work in the project folder the user chose. The
     * shell is off unless allowed, as it can do whatever the user can; and
     * the two tools that reach the web are the way text planted in a
     * database could send something out, so they are off unless allowed. */
    static QStringList disallowedTools(bool allowWeb, bool allowShell);

    /** What tells Claude Code where TOra's tools are: TOra itself, started
     * as the bridge to the socket of this running TOra */
    static QByteArray mcpConfig(const QString &toraProgram, const QString &socketName);

    /** The environment without what would have Claude Code bill an API in
     * place of the user's own login: keys, tokens and the switches to other
     * providers */
    static QStringList withoutApiSettings(const QStringList &environment);

    /** What "claude auth status --json" printed: is somebody logged in, and
     * through an account of their own (not an API key)?
     * @param why for the user, if not */
    static bool loggedIn(const QByteArray &statusJson, QString &why);

    /** Where to read how to install and log in */
    static QString installUrl();
};
