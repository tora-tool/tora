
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

#include "assistant/toassistantchatstore.h"
#include "assistant/toassistantlaunch.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonValue>
#include <QtCore/QPointer>
#include <QtWidgets/QWidget>

class toAssistantConversation;
class QMessageBox;
class QPlainTextEdit;
class QProcess;
class QToolButton;

/** Shows a conversation: what the user said, what the agent answers as it
 * arrives, the tools it uses. TOra's own interface to whatever draws it,
 * so that there can be more than one way: today Qt's rich text, which is
 * everywhere; a view of the system's web engine may follow.
 */
class toAssistantChatView : public QWidget
{
        Q_OBJECT;
    public:
        /** The view of this build */
        static toAssistantChatView *create(QWidget *parent);

        virtual void addUser(const QString &text) = 0;
        /** A piece of the agent's answer, in Markdown; added to the answer that is being written */
        virtual void addAnswer(const QString &chunk) = 0;
        /** A piece of what the agent thinks */
        virtual void addThought(const QString &chunk) = 0;
        /** A tool it uses, or news of one shown before; empty texts leave what is shown */
        virtual void setTool(const QString &id, const QString &title, const QString &status) = 0;
        /** A line of TOra's own: the turn was stopped, the agent has ended */
        virtual void addNote(const QString &text) = 0;
        /** The answer being written is complete */
        virtual void endAnswer() = 0;
        /** The conversation as it shows, to keep; and to show one that was kept */
        virtual QJsonArray entries() const = 0;
        virtual void setEntries(const QJsonArray &entries) = 0;
        /** The font code is shown in: the editor's */
        virtual void setCodeFont(const QFont &font) = 0;

    protected:
        explicit toAssistantChatView(QWidget *parent) : QWidget(parent) {}
};

/** The chat window of the assistant dock: an agent program that speaks the
 * Agent Client Protocol, started here, with a view of the conversation and
 * a field for the user to type in. What the user types is what the agent
 * is sent; TOra adds nothing to it. What the agent asks permission for is
 * put to the user in a dialog.
 */
class toAssistantChat : public QWidget
{
        Q_OBJECT;
    public:
        /** @param conversation how the agent is talked to; the chat takes it over */
        toAssistantChat(const QString &agentName, toAssistantConversation *conversation, QWidget *parent);
        ~toAssistantChat();

        /** The font of the editor, for code in the conversation and for what the user types */
        void setCodeFont(const QFont &font);
        /** The face the conversation is set in */
        static QFont proseFont();
        /** The user's choice for it: the face - automatic (0), the program's (1), the editor's (2, the code font given) -
         * and points more or less than the program's font. For the conversations opened after it. */
        static void setProse(int face, int points, const QFont &editor);

        /** A quiet line in the conversation that is not the agent's */
        void note(const QString &text);

        /** Keep the conversation in TOra's store as it goes, for this agent and project folder */
        void keep(const QString &agentId, const QString &projectFolder);
        /** Show a conversation that was kept, which the agent takes up again */
        void restore(const QString &file);
        /** Put the conversation away now. @return the file it is in, empty if there is nothing to keep */
        QString keepNow();
        /** Put a text into the field for the user to send or change: from "Send to the assistant" */
        void compose(const QString &text);

        /** Start the agent and open a session with these MCP servers */
        void start(const toAssistantLaunch &launch, const QJsonArray &mcpServers);

    signals:
        /** The agent's program has ended */
        void finished();
        /** The user wants the agent in the terminal instead */
        void terminalWanted();

    protected:
        bool eventFilter(QObject *watched, QEvent *event) override;

    private:
        void send();
        void setBusy(bool busy);
        void clearPermission();
        void fitInput();

        void store();

        QString m_agentName;
        // the conversation in TOra's store: agent and folder from keep(), the rest when the agent has named the session
        toAssistantChatStore::Chat m_kept;
        toAssistantChatView *m_view;
        QPlainTextEdit *m_input;
        // one button: sends, or stops the turn that is running
        QToolButton *m_send;
        bool m_busy = false;
        // the questions of permission that are open, each a dialog
        QList<QPointer<QMessageBox> > m_questions;
        QProcess *m_process;
        toAssistantConversation *m_acp;
        // the agent's mode (ask, accept edits, plan ...), under the input as in Claude Code's own panel; hidden if it has none
        QToolButton *m_mode;
        void showMode();
        void nextMode();
        QByteArray m_pending; // of the agent's output, up to the last whole line
        QString m_errors;     // what it wrote to standard error, for when it ends early
};
