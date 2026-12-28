// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/todocklet.h"

#include <QtCore/QPointer>
#include <QtCore/QTemporaryDir>

#include <functional>
#include <memory>

class toAssistantChat;
class toAssistantSession;
struct toAssistantAgent;
struct toAssistantLaunch;
class QAction;
class QToolButton;
class QTabWidget;
class toConnection;
class toTerminal;
class QLabel;
class QTimer;
class QProcess;
class QPushButton;
class QStackedWidget;

/** The assistant dock: an agent program of the user's own - Claude Code,
 * or another that TOra knows how to start, or one the user describes -
 * beside the editor, with TOra's tools for the current connection.
 *
 * In the terminal the agent runs as it does anywhere: the user types, and
 * TOra sends it nothing. In the chat window, for agents that speak the
 * Agent Client Protocol, TOra shows the conversation and passes on what
 * the user types, and nothing else; Claude Code has a chat window too,
 * through its own line protocol. Where this build has no terminal
 * widget (Windows) the agent is opened in a terminal window of the system.
 */
class toAssistantDock : public toDocklet
{
        Q_OBJECT;
    public:
        toAssistantDock(QWidget *parent = 0, toWFlags flags = {});
        ~toAssistantDock();

        QIcon icon() const override;
        QString name() const override;
        /** At the right, over the whole height of the window, wide enough for a terminal */
        Qt::DockWidgetArea defaultArea() const override;
        int defaultWidth() const override;
        /** No tab at the side: the dock is open there itself, and the View menu shows and hides it */
        bool hasSideTab() const override
        {
            return false;
        }

    protected:
        /** Its width, the first time it shows on this computer */
        void showEvent(QShowEvent *event) override;
        void changeEvent(QEvent *event) override;

    private slots:
        void start();
        /** @param now delete the session at once, not later: its connection is closing */
        void stop(bool now = false);
        void editPermissions();
        void chooseFolder();
        void agentChosen();
        void showConnection();
        /** The tab in front changed, or the main window's connection: the session goes along */
        void followFront();
        void toggleForm();
        void closeTerminalTab();
        void setupCustom();

    private:
        /** The connection of the tab in front, else the main window's; null with none open */
        static toConnection *frontConnection();
        /** The one the badge is about: the session's, else the one in front */
        toConnection *shownConnection() const;
        /** Change the type of a connection; going down from production is asked first */
        void setType(toConnection &connection, int type);
        /** The assistant starts on a connection nobody said the type of: asked in the panel, once, and nothing waits for the answer */
        void askType(toConnection &connection);
        /** The preference: Claude Code may run on a company's or cloud provider's setup */
        static bool providerSetup();
        /** Who pays for Claude Code, beside the badge, from "claude auth status --json" */
        void showBilling(const QByteArray &status);
        void say(const QString &html, const QString &button);
        void writeBriefing();
        void launch(toConnection &connection, const toAssistantAgent &agent, const QString &program);
        void welcome();
        QString startText() const;
        bool wantsChat() const;
        void showRunning(bool running);
        bool openInSystemTerminal(const toAssistantLaunch &how);

        QStackedWidget *m_pages;
        QLabel *m_message, *m_connectionLabel, *m_activity;
        QTimer *m_activityFades = nullptr;
        // the line at the foot of the panel; cleared after a while unless work is under way
        Q_INVOKABLE void said(const QString &text);
        void showSaid();
        QString m_said;             // what the message page says, without its colors
        bool m_whatShown = false;   // the longer text of the welcome, behind "What is this?"
        QPushButton *m_start;
        QPointer<class toAssistantLogView> m_log;
        // start the agent with the conversation it had last in this folder, where the agent can
        QPushButton *m_continue;
        // the header: the agent, the type of the connection, a new session, restart
        QToolButton *m_agent, *m_badge, *m_new, *m_restart;
        QLabel *m_billing;
        // in its menu
        QAction *m_toggle, *m_setup, *m_undo, *m_dark;
        QString m_agentId;
        // the agent is shown in the chat window, not in the terminal
        bool m_chatForm = false;
        // the next start picks the conversation up again, where the agent can
        bool m_resume = false;
        // the question for the type of a connection, under the header; and the connections it is up for
        QWidget *m_typeAsk = nullptr;
        QLabel *m_typeQuestion = nullptr;
        QStringList m_typeAsked;
        // the conversation of TOra's store to take up at the next start: shown again, and the agent told its id
        QString m_resumeFile;
        // handed over with "Send to the assistant" while no chat was there to take it
        QString m_handed;
        void resumeShown();
        toAssistantChat *m_chat = nullptr;
        // holds the chat window and, when it is open, the terminal: a tab each
        QTabWidget *m_tabs = nullptr;
        // starts the terminal in its tab; set while a chat window runs
        std::function<void()> m_openTerminal;
        QWidget *m_terminalPage;
        toTerminal *m_terminal = nullptr;
        // the next start goes ahead though nobody is logged in: Claude Code asks for the login itself
        bool m_loginHere = false;
        // the next press of the button opens a terminal window of the system for the login alone
        bool m_loginWindow = false;
        QPointer<toAssistantSession> m_session;
        QPointer<QProcess> m_check;
        std::unique_ptr<QTemporaryDir> m_files; // the MCP configuration of the running session
};
