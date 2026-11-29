// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QDateTime>
#include <QtCore/QJsonArray>
#include <QtCore/QList>
#include <QtCore/QString>

/** The conversations of the chat window, kept by TOra as it showed them:
 * one file for each, with the agent's own name for the session, so that a
 * conversation the agent takes up again can be shown again, and an earlier
 * one chosen. The agent keeps what it knows itself; this is only what was
 * on screen.
 */
namespace toAssistantChatStore
{
    struct Chat
    {
        QString file;       // where it is kept; empty for one not saved yet
        QString agent;      // the agent's id: "claude"
        QString folder;     // the project folder it ran in
        QString session;    // the agent's id of the conversation, to take it up again
        QString title;      // the start of what the user asked first
        QDateTime started, changed;
        QJsonArray entries; // as toAssistantChatView gives and takes them
    };

    /** Where the files are; set once, by the program or a test */
    void setFolder(const QString &folder);
    QString folder();

    /** Write a conversation; it needs an agent and a session. Fills in file and changed. */
    bool save(Chat &chat);
    /** The conversations of an agent in a project folder, the newest first, without their entries */
    QList<Chat> list(const QString &agent, const QString &projectFolder, int most = 20);
    /** One conversation with its entries; an empty session if the file is not one */
    Chat load(const QString &file);

    /** The title for a conversation: the start of the first thing the user said */
    QString titleOf(const QJsonArray &entries);
}
