// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QList>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QJsonValue>
#include <QtCore/QObject>

#include <functional>

/** A conversation with an agent program over its standard input and
 * output, as the chat window needs it: what the user says goes in, pieces
 * of the answer, the tools used and questions of permission come out.
 *
 * There are two: toAssistantAcp speaks the Agent Client Protocol, which
 * many agents know; toAssistantClaudeStream speaks the line protocol of
 * Claude Code. How the lines travel is the business of who uses them, so
 * that a test can play the agent.
 */
class toAssistantConversation : public QObject
{
        Q_OBJECT;
    public:
        explicit toAssistantConversation(QObject *parent = nullptr) : QObject(parent) {}

        /** Where lines for the agent go; each without its line end */
        virtual void setSender(std::function<void(const QByteArray &)> send) = 0;
        /** A line the agent wrote */
        virtual void receive(const QByteArray &line) = 0;

        /** Greet the agent and open a session in a folder, with these MCP servers */
        virtual void start(const QString &workingDirectory, const QJsonArray &mcpServers) = 0;
        /** The session is open: prompt() may be called */
        virtual bool ready() const = 0;
        /** A turn is running */
        virtual bool busy() const = 0;
        /** The user says something */
        virtual void prompt(const QString &text) = 0;
        /** End the running turn. What the agent was waiting to be allowed is answered as canceled. */
        virtual void cancel() = 0;
        /** The user's answer to permissionAsked(); an empty option for none */
        virtual void answerPermission(const QJsonValue &request, const QString &optionId) = 0;
        /** The user's answers to questionsAsked(): each question's text to its
         *  answer; empty when the user did not answer */
        virtual void answerQuestions(const QJsonValue &request, const QJsonObject &answers)
        {
            Q_UNUSED(request); Q_UNUSED(answers);
        }

        /** The agent's own id of this conversation, by which it can take it up again; empty until it has said it */
        virtual QString sessionId() const { return QString(); }

        /** A way the agent works that the user can choose between: how much
         * it asks before it acts, or planning only. The agent's own. */
        struct Mode
        {
            QString id, name, tip;
        };
        /** The modes the agent offers; none if it has none or has not said yet */
        virtual QList<Mode> modes() const { return {}; }
        /** The id of the mode it is in */
        virtual QString mode() const { return QString(); }
        /** Ask the agent to change to a mode; modeChanged() follows when it has */
        virtual void setMode(const QString &id) { Q_UNUSED(id); }

        /** A model the agent can answer with. The agent's own list: TOra knows no model by name. */
        struct Model
        {
            QString id, name, tip;
            // an older one, for the end of a list
            bool more = false;
        };
        /** The models the agent offers; none if it has no choice or has not said yet */
        virtual QList<Model> models() const { return {}; }
        /** The id of the model it answers with */
        virtual QString model() const { return QString(); }
        /** Ask the agent to answer with another model; modelChanged() follows when it does */
        virtual void setModel(const QString &id) { Q_UNUSED(id); }

    signals:
        /** The session is open. @param agent what the agent calls itself */
        void started(const QString &agent);
        /** The agent says something: a piece of its answer, to be added to what came before */
        void said(const QString &chunk);
        /** A piece of what it thinks */
        void thought(const QString &chunk);
        /** A tool it uses, or news of one named before. Empty texts: unchanged. */
        void toolChanged(const QString &id, const QString &title, const QString &kind, const QString &status);
        /** It asks whether it may do something. @param options each with optionId, name and kind */
        void permissionAsked(const QJsonValue &request, const QString &title, const QJsonArray &options);
        /** It asks the user questions with choices (Claude Code's AskUserQuestion).
         *  @param questions each {question, header, options: [{label, description}], multiSelect} */
        void questionsAsked(const QJsonValue &request, const QJsonArray &questions);
        /** The turn is over. @param stopReason end_turn, max_tokens, refusal, cancelled, error, ... */
        void turnEnded(const QString &stopReason);
        /** The modes are known, or the agent is in another one (it changes by itself too) */
        void modeChanged();
        /** The models are known, or the agent answers with another one */
        void modelChanged();
        /** The agent wants a login first. @param how the names of the ways it offers */
        void loginNeeded(const QString &how);
        /** Something went wrong */
        void failed(const QString &why);
};
