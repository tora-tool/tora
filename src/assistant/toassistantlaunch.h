// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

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
                                      const QStringList &systemEnvironment, bool providerSetup = false);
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
                                        const QStringList &systemEnvironment, bool providerSetup = false);
    /** TOra's tools as the protocol's session/new takes them */
    static QJsonArray chatServers(const QString &toraProgram, const QString &socketName);

    /** The claude program on this machine; empty if there is none */
    static QString findClaude();

    /** @param claude the program, from findClaude()
     * @param mcpConfigFile a file holding mcpConfig(), written by the caller
     * @param readingTools TOra's tools that only read: these need no asking
     * @param allowWeb leave Claude Code's WebFetch and WebSearch on
     * @param allowShell leave its Bash tool on
     * @param systemEnvironment the environment of TOra, NAME=value
     * @param providerSetup keep the settings for a company or cloud
     *        provider (Bedrock, Vertex, a gateway, a key) in the environment:
     *        the preference "Assistant: let Claude Code use a company or
     *        cloud provider setup". Without it they are taken out. */
    static toAssistantLaunch claudeCode(const QString &claude, const QString &mcpConfigFile, const QStringList &readingTools,
                                        bool allowWeb, bool allowShell,
                                        const QString &workingDirectory, const QStringList &systemEnvironment,
                                        bool providerSetup = false);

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

    /** The environment without the passwords of databases that the client
     * libraries and TOra's own tests read from it (PGPASSWORD, MYSQL_PWD,
     * TORA_TEST_*): an agent has no use for them. Every agent is started
     * without them */
    static QStringList withoutDatabasePasswords(const QStringList &environment);

    /** The environment Claude Code is started in: withoutApiSettings(),
     * or all of it with providerSetup; withoutDatabasePasswords() always */
    static QStringList claudeEnvironment(const QStringList &environment, bool providerSetup);

    /** What "claude auth status --json" printed: is somebody logged in, and
     * through an account of their own (not an API key)? With providerSetup
     * a login through a company or cloud provider is taken too.
     * @param why for the user, if not */
    static bool loggedIn(const QByteArray &statusJson, QString &why, bool providerSetup = false);

    /** Who pays, from what "claude auth status --json" printed: a short
     * name for the dock ("Subscription", "Bedrock", "Vertex", "Foundry",
     * "API") and a sentence for its tooltip; empty if nobody is logged in */
    static QString billing(const QByteArray &statusJson, QString *explanation = nullptr);

    /** Where to read how to install and log in */
    static QString installUrl();
};
