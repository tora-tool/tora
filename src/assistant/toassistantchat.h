// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "assistant/toassistantchatstore.h"
#include "assistant/toassistantlaunch.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonValue>
#include <QtCore/QPointer>
#include <QtWidgets/QDialog>
#include <QtWidgets/QWidget>

class toAssistantConversation;
class QFrame;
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
        /** TOra's own greeting at the top of a new conversation, in HTML. It is
         *  not part of the conversation: not kept, not sent; a conversation
         *  shown again has none. Links "tora-ask:<text>" are examples to ask. */
        virtual void setWelcome(const QString &html) = 0;

    signals:
        /** An example of the greeting was clicked: its text, for the field to send from */
        void suggestionChosen(const QString &text);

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
        /** Greet the user at the top of a new conversation: what the agent can do in
         *  TOra on this connection, under which rules, with examples to click.
         *  @param connection as the user knows it, empty when none is open
         *  @param type toAssistantContext::ConnectionType: development, test, production
         *  @param typeKnown whether the user said it */
        void welcome(const QString &connection, int type, bool typeKnown = true);

        /** Start the agent and open a session with these MCP servers */
        void start(const toAssistantLaunch &launch, const QJsonArray &mcpServers);

    signals:
        /** The agent's program has ended */
        void finished();
        /** The user stopped the turn */
        void stopped();
        /** The user wants the agent in the terminal instead */
        void terminalWanted();

    protected:
        void changeEvent(QEvent *event) override;
        bool eventFilter(QObject *watched, QEvent *event) override;

    private:
        void send();
        void setBusy(bool busy);
        void clearPermission();
        void fitInput();
        void applyLook();
        void styleSend();

        void store();

        QString m_agentName;
        // the conversation in TOra's store: agent and folder from keep(), the rest when the agent has named the session
        toAssistantChatStore::Chat m_kept;
        toAssistantChatView *m_view;
        QFrame *m_composer;
        bool m_flow = false;
        QPlainTextEdit *m_input;
        // one button: sends, or stops the turn that is running
        QToolButton *m_send;
        bool m_busy = false;
        // the questions of permission that are open, each a dialog
        QList<QPointer<QDialog> > m_questions;
        QProcess *m_process;
        toAssistantConversation *m_acp;
        // the agent's mode (ask, accept edits, plan ...), under the input as in Claude Code's own panel; hidden if it has none
        QToolButton *m_mode;
        void showMode();
        void nextMode();
        QToolButton *m_model;
        void showModel();
        bool m_modelRestored = false;
        QStringList m_queued; // typed while a turn ran: sent when it ends
        QString m_suggested;  // the example last put into the field, which the next one replaces
        QByteArray m_pending; // of the agent's output, up to the last whole line
        QString m_errors;     // what it wrote to standard error, for when it ends early
};
