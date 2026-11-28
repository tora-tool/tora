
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

#include <memory>

class toAssistantChat;
class toAssistantSession;
struct toAssistantAgent;
struct toAssistantLaunch;
class QComboBox;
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

    private slots:
        void start();
        void stop();
        void editPermissions();
        void chooseFolder();
        void agentChosen();
        void setupCustom();

    private:
        void say(const QString &html, const QString &button);
        void writeBriefing();
        void launch(toConnection &connection, const toAssistantAgent &agent, const QString &program);
        void welcome();
        QString startText() const;
        bool wantsChat() const;
        bool openInSystemTerminal(const toAssistantLaunch &how);

        QStackedWidget *m_pages;
        QLabel *m_message, *m_connectionLabel, *m_activity;
        QPushButton *m_start, *m_restart, *m_dock, *m_dark, *m_rights, *m_folder, *m_undo, *m_setup;
        QComboBox *m_agent, *m_mode;
        toAssistantChat *m_chat = nullptr;
        // beside the chat window: holds it and the terminal, a tab each
        QTabWidget *m_tabs = nullptr;
        // the page of the terminal's tab; the terminal is made in it when the tab is first opened
        QWidget *m_terminalHolder = nullptr;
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
