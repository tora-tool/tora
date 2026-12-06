// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "assistant/toassistantchatstore.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QSaveFile>

#include <algorithm>

namespace
{
    QString &place()
    {
        static QString folder;
        return folder;
    }

    QString safe(const QString &text)
    {
        QString name = text;
        name.replace(QRegularExpression("[^A-Za-z0-9_-]+"), "_");
        return name.left(80);
    }

    toAssistantChatStore::Chat read(const QString &file, bool withEntries)
    {
        toAssistantChatStore::Chat chat;
        QFile in(file);
        if (!in.open(QIODevice::ReadOnly))
            return chat;
        const QJsonObject object = QJsonDocument::fromJson(in.readAll()).object();
        chat.file = file;
        chat.agent = object.value("agent").toString();
        chat.folder = object.value("folder").toString();
        chat.session = object.value("session").toString();
        chat.title = object.value("title").toString();
        chat.started = QDateTime::fromString(object.value("started").toString(), Qt::ISODateWithMs);
        chat.changed = QDateTime::fromString(object.value("changed").toString(), Qt::ISODateWithMs);
        if (withEntries)
            chat.entries = object.value("entries").toArray();
        return chat;
    }
}

void toAssistantChatStore::setFolder(const QString &folder)
{
    place() = folder;
}

QString toAssistantChatStore::folder()
{
    return place();
}

QString toAssistantChatStore::titleOf(const QJsonArray &entries)
{
    for (const QJsonValue &value : entries)
    {
        const QJsonObject entry = value.toObject();
        if (entry.value("kind").toString() == "user")
        {
            const QString text = entry.value("text").toString().simplified();
            return text.size() > 70 ? text.left(70) + QString::fromUtf8("\xe2\x80\xa6") : text;
        }
    }
    return QString();
}

bool toAssistantChatStore::save(Chat &chat)
{
    if (place().isEmpty() || chat.agent.isEmpty() || chat.session.isEmpty())
        return false;
    QDir().mkpath(place());
    if (chat.file.isEmpty())
        chat.file = place() + "/" + safe(chat.agent) + "-" + safe(chat.session) + ".json";
    chat.changed = QDateTime::currentDateTime();
    if (!chat.started.isValid())
        chat.started = chat.changed;
    if (chat.title.isEmpty())
        chat.title = titleOf(chat.entries);
    const QJsonObject object
    {
        { "agent", chat.agent }, { "folder", chat.folder }, { "session", chat.session }, { "title", chat.title },
        { "started", chat.started.toString(Qt::ISODateWithMs) }, { "changed", chat.changed.toString(Qt::ISODateWithMs) }, { "entries", chat.entries },
    };
    // whole or not at all: TOra may be closed while it writes
    QSaveFile out(chat.file);
    if (!out.open(QIODevice::WriteOnly))
        return false;
    // a conversation about a database: its owner's alone
    out.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    out.write(QJsonDocument(object).toJson(QJsonDocument::Compact));
    return out.commit();
}

QList<toAssistantChatStore::Chat> toAssistantChatStore::list(const QString &agent, const QString &projectFolder, int most)
{
    QList<Chat> chats;
    if (place().isEmpty())
        return chats;
    const QString wanted = QDir::cleanPath(projectFolder);
    const QDir dir(place());
    for (const QString &name : dir.entryList({ safe(agent) + "-*.json" }, QDir::Files))
    {
        const Chat chat = read(dir.absoluteFilePath(name), false);
        if (chat.agent == agent && !chat.session.isEmpty() && QDir::cleanPath(chat.folder) == wanted)
            chats << chat;
    }
    std::sort(chats.begin(), chats.end(), [](const Chat &a, const Chat &b) { return a.changed > b.changed; });
    if (chats.size() > most)
        chats.resize(most);
    return chats;
}

toAssistantChatStore::Chat toAssistantChatStore::load(const QString &file)
{
    return read(file, true);
}
