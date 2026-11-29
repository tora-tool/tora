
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

    private slots:
        void start();
        void stop();
        void editPermissions();
        void chooseFolder();
        void agentChosen();
        void showConnection();
        void toggleForm();
        void closeTerminalTab();
        void setupCustom();

    private:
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
        QPushButton *m_start;
        QPointer<class toAssistantLogView> m_log;
        // start the agent with the conversation it had last in this folder, where the agent can
        QPushButton *m_continue;
        // the header: the agent, the type of the connection, a new session, restart
        QToolButton *m_agent, *m_badge, *m_new, *m_restart;
        // in its menu
        QAction *m_toggle, *m_setup, *m_undo, *m_dark;
        QString m_agentId;
        // the agent is shown in the chat window, not in the terminal
        bool m_chatForm = false;
        // the next start picks the conversation up again, where the agent can
        bool m_resume = false;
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
