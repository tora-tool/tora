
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

#include "assistant/toassistantbackend.h"
#include "assistant/toassistanttools.h"

#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QString>
#include <QtCore/QStringList>

#include <functional>

/** Sends a request and hands back the answer. The program's own is
 * toAssistantNetwork; a test puts answers of its own in its place. */
class toAssistantTransport
{
    public:
        virtual ~toAssistantTransport() {}
        /** @param done status: the HTTP status, 0 if there was no answer; error: why not, then */
        virtual void post(const toAssistantHttpRequest &request,
                          std::function<void(int status, const QByteArray &body, const QString &error)> done) = 0;
};

/** What a conversation has used so far */
struct toAssistantUsage
{
    qint64 inputTokens = 0, outputTokens = 0, cacheReadTokens = 0, cacheWriteTokens = 0;
    int requests = 0;

    /** What that costs in US dollars at Anthropic's list prices for the
     * model, as an estimate: Amazon and Microsoft bill at prices of their
     * own. Negative if the model's price is not known here. */
    double estimatedCost(const QString &model) const;
};

/** Is told what happens in a conversation, to show it */
class toAssistantObserver
{
    public:
        virtual ~toAssistantObserver() {}
        /** The model said something */
        virtual void said(const QString &text) = 0;
        /** The model asked for a tool, before it runs */
        virtual void toolCalled(const QString &name, const QJsonObject &input) = 0;
        /** The tool has answered; failed if its result is an error */
        virtual void toolAnswered(const QString &name, const QJsonObject &result, bool failed) = 0;
        virtual void usageChanged(const toAssistantUsage &usage) = 0;
        /** The turn is over. problem is empty if the model finished what it
         * had to say, else why the turn ended early, for the user. */
        virtual void finished(const QString &problem) = 0;
};

/** A conversation with the model: what the user asks goes out together with
 * the tools the model may call; the tools it calls are run here and their
 * results sent back, until the model has its answer.
 *
 * The model reaches nothing but the tools that are enabled. What they
 * return, and what the user types, is all it is sent: the credentials for
 * the service stay in the request's headers, and those of the database are
 * not known here at all.
 */
class toAssistantAgent
{
    public:
        toAssistantAgent(const toAssistantBackend &backend, std::function<toAssistantCredentials()> credentials,
                         toAssistantTransport &transport, toAssistantContext &context, toAssistantObserver &observer);

        /** The tools the model may call, by name. By default those that are on by default. */
        void setEnabledTools(const QStringList &names);
        /** What the model is told of the connection: a name for it (never a
         * connect string), the kind and version of the database */
        void setConnection(const QString &alias, const QString &database);

        /** The user says something; the turn runs until finished() */
        void ask(const QString &text);
        /** A turn is running */
        bool busy() const;
        /** End the running turn; what is under way is let finish and then dropped */
        void cancel();
        /** Forget the conversation */
        void clear();

        const toAssistantUsage &usage() const;
        /** The conversation as it is sent: for the history */
        const QJsonArray &messages() const;

        /** At most this many rounds of tool calls in one turn */
        static const int MaxRounds = 25;

    private:
        void send();
        void received(int status, const QByteArray &body, const QString &error);
        void runTools(const QJsonArray &calls, qsizetype at, QJsonArray results);
        void finish(const QString &problem);
        QJsonArray systemPrompt() const;

        toAssistantBackend m_backend;
        std::function<toAssistantCredentials()> m_credentials;
        toAssistantTransport &m_transport;
        toAssistantContext &m_context;
        toAssistantObserver &m_observer;
        QStringList m_enabled;
        QString m_alias, m_database;
        QJsonArray m_messages;
        toAssistantUsage m_usage;
        bool m_busy = false;
        int m_rounds = 0;
        // counts turns and cancels: an answer that arrives for an earlier one is dropped
        int m_generation = 0;
};
