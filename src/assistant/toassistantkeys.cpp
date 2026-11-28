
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

#include "assistant/toassistantkeys.h"

#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

#include <qt6keychain/keychain.h>

namespace
{
    const QString Service = QStringLiteral("TOra");

    QString entry(toAssistantBackend::Kind kind)
    {
        switch (kind)
        {
            case toAssistantBackend::Bedrock:
                return QStringLiteral("assistant/bedrock");
            case toAssistantBackend::Foundry:
                return QStringLiteral("assistant/foundry");
            case toAssistantBackend::Anthropic:
                break;
        }
        return QStringLiteral("assistant/anthropic");
    }

    // The keyring's own words for what went wrong; they name the entry at most
    QString problemOf(QKeychain::Job *job)
    {
        if (job->error() == QKeychain::NoError)
            return QString();
        return toAssistantKeys::tr("The keyring of the system could not be used: %1").arg(job->errorString());
    }
}

toAssistantKeys::toAssistantKeys(QObject *parent)
    : QObject(parent)
{
}

QByteArray toAssistantKeys::pack(const toAssistantCredentials &credentials)
{
    QJsonObject o;
    if (!credentials.secret.isEmpty())
        o.insert("secret", credentials.secret);
    if (!credentials.awsAccessKey.isEmpty())
        o.insert("awsAccessKey", credentials.awsAccessKey);
    if (!credentials.awsSecretKey.isEmpty())
        o.insert("awsSecretKey", credentials.awsSecretKey);
    if (!credentials.awsSessionToken.isEmpty())
        o.insert("awsSessionToken", credentials.awsSessionToken);
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

toAssistantCredentials toAssistantKeys::unpack(const QByteArray &stored)
{
    const QJsonObject o = QJsonDocument::fromJson(stored).object();
    toAssistantCredentials credentials;
    credentials.secret = o.value("secret").toString();
    credentials.awsAccessKey = o.value("awsAccessKey").toString();
    credentials.awsSecretKey = o.value("awsSecretKey").toString();
    credentials.awsSessionToken = o.value("awsSessionToken").toString();
    return credentials;
}

// The jobs delete themselves when they have finished.

void toAssistantKeys::read(toAssistantBackend::Kind kind,
                           std::function<void(const toAssistantCredentials &, const QString &)> done)
{
    auto *job = new QKeychain::ReadPasswordJob(Service, this);
    job->setKey(entry(kind));
    connect(job, &QKeychain::Job::finished, this, [job, done]()
    {
        if (job->error() == QKeychain::EntryNotFound)
            done(toAssistantCredentials(), QString());
        else
            done(unpack(job->binaryData()), problemOf(job));
    });
    job->start();
}

void toAssistantKeys::write(toAssistantBackend::Kind kind, const toAssistantCredentials &credentials,
                            std::function<void(const QString &)> done)
{
    auto *job = new QKeychain::WritePasswordJob(Service, this);
    job->setKey(entry(kind));
    job->setBinaryData(pack(credentials));
    connect(job, &QKeychain::Job::finished, this, [job, done]()
    {
        done(problemOf(job));
    });
    job->start();
}

void toAssistantKeys::remove(toAssistantBackend::Kind kind, std::function<void(const QString &)> done)
{
    auto *job = new QKeychain::DeletePasswordJob(Service, this);
    job->setKey(entry(kind));
    connect(job, &QKeychain::Job::finished, this, [job, done]()
    {
        done(job->error() == QKeychain::EntryNotFound ? QString() : problemOf(job));
    });
    job->start();
}
