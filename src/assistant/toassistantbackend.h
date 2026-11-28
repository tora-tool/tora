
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

#include <QtCore/QByteArray>
#include <QtCore/QDateTime>
#include <QtCore/QJsonObject>
#include <QtCore/QList>
#include <QtCore/QPair>
#include <QtCore/QString>
#include <QtCore/QUrl>

/* Where the AI assistant sends its requests.
 *
 * Claude is reached through one of three services. All three take the same
 * request, that of the Messages API, and answer alike; they differ in the
 * address and in how the caller proves who it is:
 *
 *   Anthropic         https://api.anthropic.com/v1/messages
 *                     an API key in the header x-api-key
 *   Amazon Bedrock    https://bedrock-mantle.<region>.api.aws/anthropic/v1/messages
 *                     a Bedrock API key (bearer token), or a request signed
 *                     with AWS credentials (Signature Version 4)
 *   Microsoft Foundry https://<resource>.services.ai.azure.com/anthropic/v1/messages
 *                     an API key in the header api-key, or a Microsoft Entra
 *                     ID token as bearer token
 *
 * Nothing here knows a credential longer than it takes to build one request,
 * and none is ever put into the body, which is what the model sees.
 */
struct toAssistantBackend
{
    enum Kind { Anthropic, Bedrock, Foundry };
    enum Auth
    {
        ApiKey,      // Anthropic: x-api-key; Foundry: api-key
        BearerToken, // Bedrock: an Amazon Bedrock API key; Foundry: an Entra ID token
        AwsSignature // Bedrock: access key, secret key and, if temporary, session token
    };

    Kind kind = Anthropic;
    Auth auth = ApiKey;
    /** The model, as Anthropic names it ("claude-opus-5-5"). On Foundry: the name of the deployment. */
    QString model = QStringLiteral("claude-opus-5-5");
    /** Bedrock: the AWS region, "us-east-1" */
    QString region;
    /** Foundry: the name of the resource */
    QString resource;
    /** If set, used in place of the service's own address: for a company's gateway. Without "/v1/messages". */
    QString baseUrl;

    /** The model as this service wants it named: Bedrock puts "anthropic." in front */
    QString modelId() const;
    /** Where requests go */
    QUrl url() const;
    /** What is missing to send a request, as a sentence for the user; empty if nothing is */
    QString incomplete() const;
};

/** What proves the caller. Held only while a request is built. */
struct toAssistantCredentials
{
    /** The API key or bearer token */
    QString secret;
    /** For AwsSignature */
    QString awsAccessKey, awsSecretKey, awsSessionToken;
};

struct toAssistantHttpRequest
{
    QUrl url;
    QList<QPair<QByteArray, QByteArray> > headers;
    QByteArray body;
};

/** The request that sends a Messages API body to the service.
 *
 * "model" in the body is set to what the service calls the model. On the
 * Anthropic API a model that supports it gets the server-side fallback: if
 * its safety classifiers decline a request, another model answers instead of
 * the request ending there. The other two services do not take that field.
 *
 * @param now for the signature of AwsSignature; the current time
 */
toAssistantHttpRequest toAssistantBuildRequest(const toAssistantBackend &backend, const toAssistantCredentials &credentials,
                                               QJsonObject body, const QDateTime &now);
