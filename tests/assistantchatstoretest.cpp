// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Checks the store of the chat window's conversations: kept, listed by
// agent and folder with the newest first, and read back.
#include "assistant/toassistantchatstore.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QJsonObject>
#include <QtCore/QTemporaryDir>
#include <QtCore/QThread>

#include <iostream>

namespace
{
int failures = 0;

void check(bool ok, const char *what)
{
    if (!ok)
    {
        std::cout << "FAILED: " << what << "\n";
        ++failures;
    }
}

QJsonArray talk(const QString &asked)
{
    return QJsonArray { QJsonObject { { "kind", "note" }, { "text", "Connected." } }, QJsonObject { { "kind", "user" }, { "text", asked } },
                        QJsonObject { { "kind", "answer" }, { "text", "An **answer**." } } };
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    using namespace toAssistantChatStore;

    check(titleOf(talk("which tables\n have ACCOUNT_ID?")) == "which tables have ACCOUNT_ID?" && titleOf(talk(QString(200, 'x'))).size() == 71
          && titleOf(QJsonArray { QJsonObject { { "kind", "note" }, { "text", "x" } } }).isEmpty(), "the title is the start of what the user asked first");

    Chat nowhere { QString(), "claude", "/p", "s1", QString(), QDateTime(), QDateTime(), talk("a") };
    check(!save(nowhere), "nothing is kept before the store has a folder");

    QTemporaryDir folder;
    setFolder(folder.path());
    Chat first { QString(), "claude", "/home/u/project", "11111111-aaaa", QString(), QDateTime(), QDateTime(), talk("first question") };
    Chat noSession { QString(), "claude", "/home/u/project", QString(), QString(), QDateTime(), QDateTime(), talk("x") };
    check(save(first) && !first.file.isEmpty() && first.title == "first question" && first.started.isValid() && !save(noSession),
          "a conversation is kept under the agent's id of it; one without an id is not");
    QThread::msleep(20);
    Chat second { QString(), "claude", "/home/u/project/", "22222222-bbbb", QString(), QDateTime(), QDateTime(), talk("second question") };
    Chat elsewhere { QString(), "claude", "/home/u/other", "33333333-cccc", QString(), QDateTime(), QDateTime(), talk("elsewhere") };
    Chat another { QString(), "codex", "/home/u/project", "44444444-dddd", QString(), QDateTime(), QDateTime(), talk("another agent") };
    check(save(second) && save(elsewhere) && save(another), "more are kept");

    const QList<Chat> kept = list("claude", "/home/u/project");
    check(kept.size() == 2 && kept.at(0).session == "22222222-bbbb" && kept.at(1).title == "first question" && kept.at(0).entries.isEmpty(),
          "listed for the agent and the folder, the newest first, without their text");
    check(list("claude", "/home/u/project", 1).size() == 1 && list("gemini", "/home/u/project").isEmpty(), "at most as many as asked for");

    // the same conversation goes on: the same file, its start kept
    QThread::msleep(20);
    const QDateTime started = first.started;
    first.entries.append(QJsonObject { { "kind", "user" }, { "text", "and then?" } });
    check(save(first) && QDir(folder.path()).entryList({ "claude-11111111*" }).size() == 1, "a conversation that goes on stays in its file");
    const Chat back = load(first.file);
    check(back.session == "11111111-aaaa" && back.entries.size() == 4 && back.title == "first question" && back.started.toMSecsSinceEpoch() == started.toMSecsSinceEpoch()
          && list("claude", "/home/u/project").at(0).session == "11111111-aaaa", "read back whole, and the newest now");
    check(load(folder.path() + "/nothing.json").session.isEmpty(), "what is not a kept conversation is none");

    std::cout << (failures ? "assistant chat store: failed\n" : "assistant chat store: ok\n");
    return failures ? 1 : 0;
}
