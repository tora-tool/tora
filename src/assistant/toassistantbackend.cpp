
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

#include "assistant/toassistantbackend.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QJsonDocument>
#include <QtCore/QMessageAuthenticationCode>
#include <QtCore/QObject>

#include <algorithm>

namespace
{
    const char *const ApiVersion = "2026-10-21";

    QPair<QByteArray, QByteArray> header(const QByteArray &name, const QByteArray &value)
    {
        return QPair<QByteArray, QByteArray>(name, value);
    }

    QByteArray sha256Hex(const QByteArray &data)
    {
        return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
    }

    QByteArray hmac(const QByteArray &key, const QByteArray &data)
    {
        return QMessageAuthenticationCode::hash(data, key, QCryptographicHash::Sha256);
    }

    // AWS Signature Version 4 for a POST without a query string: adds the
    // headers x-amz-date, x-amz-content-sha256, x-amz-security-token (for
    // temporary credentials) and Authorization.
    void sign(toAssistantHttpRequest &request, const toAssistantCredentials &credentials, const QString &region,
              const QByteArray &service, const QDateTime &now)
    {
        const QDateTime utc = now.toUTC();
        const QByteArray amzDate = utc.toString("yyyyMMdd'T'HHmmss'Z'").toLatin1();
        const QByteArray date = utc.toString("yyyyMMdd").toLatin1();
        const QByteArray payloadHash = sha256Hex(request.body);

        request.headers.append(header("host", request.url.host().toLatin1()));
        request.headers.append(header("x-amz-date", amzDate));
        request.headers.append(header("x-amz-content-sha256", payloadHash));
        if (!credentials.awsSessionToken.isEmpty())
            request.headers.append(header("x-amz-security-token", credentials.awsSessionToken.toLatin1()));

        // every header is signed, in the order of their names
        QList<QPair<QByteArray, QByteArray> > sorted = request.headers;
        std::sort(sorted.begin(), sorted.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
        QByteArray canonicalHeaders, signedHeaders;
        for (const auto &header : std::as_const(sorted))
        {
            canonicalHeaders += header.first + ":" + header.second.trimmed() + "\n";
            signedHeaders += (signedHeaders.isEmpty() ? "" : ";") + header.first;
        }
        const QByteArray canonicalRequest = "POST\n" + request.url.path(QUrl::FullyEncoded).toLatin1() + "\n\n"
                                            + canonicalHeaders + "\n" + signedHeaders + "\n" + payloadHash;
        const QByteArray scope = date + "/" + region.toLatin1() + "/" + service + "/aws4_request";
        const QByteArray stringToSign = "AWS4-HMAC-SHA256\n" + amzDate + "\n" + scope + "\n" + sha256Hex(canonicalRequest);
        const QByteArray key = hmac(hmac(hmac(hmac("AWS4" + credentials.awsSecretKey.toUtf8(), date), region.toLatin1()), service),
                                    "aws4_request");
        request.headers.append(header("authorization",
                                 "AWS4-HMAC-SHA256 Credential=" + credentials.awsAccessKey.toLatin1() + "/" + scope
                                 + ", SignedHeaders=" + signedHeaders + ", Signature=" + hmac(key, stringToSign).toHex()));
        // "host" was listed to be signed; the network layer sends it itself
        request.headers.removeIf([](const auto &header) { return header.first == "host"; });
    }

    // The models for which the Anthropic API offers a fallback when a request is declined
    bool hasServerSideFallback(const QString &model)
    {
        static const char *const models[] = { "claude-opus-5-5", "claude-opus-5", "claude-sonnet-5-5", "claude-fable-5-2", "claude-fable-5-1" };
        for (const char *known : models)
            if (model == QLatin1String(known))
                return true;
        return false;
    }
}

QString toAssistantBackend::modelId() const
{
    if (kind == Bedrock && !model.startsWith("anthropic."))
        return "anthropic." + model;
    return model;
}

QUrl toAssistantBackend::url() const
{
    QString base = baseUrl;
    if (base.isEmpty())
    {
        switch (kind)
        {
            case Anthropic: base = "https://api.anthropic.com"; break;
            case Bedrock:   base = QString("https://bedrock-mantle.%1.api.aws/anthropic").arg(region); break;
            case Foundry:   base = QString("https://%1.services.ai.azure.com/anthropic").arg(resource); break;
        }
    }
    while (base.endsWith('/'))
        base.chop(1);
    return QUrl(base + "/v1/messages");
}

QString toAssistantBackend::incomplete() const
{
    if (model.isEmpty())
        return QObject::tr("No model is chosen.");
    if (kind == Bedrock && region.isEmpty() && baseUrl.isEmpty())
        return QObject::tr("Amazon Bedrock needs the AWS region.");
    if (kind == Bedrock && auth == AwsSignature && region.isEmpty())
        return QObject::tr("Signing a request for Amazon Bedrock needs the AWS region.");
    if (kind == Foundry && resource.isEmpty() && baseUrl.isEmpty())
        return QObject::tr("Microsoft Foundry needs the name of the resource.");
    if (kind == Anthropic && auth != ApiKey)
        return QObject::tr("The Anthropic API takes an API key.");
    if (kind == Foundry && auth == AwsSignature)
        return QObject::tr("Microsoft Foundry takes an API key or an Entra ID token.");
    if (kind == Bedrock && auth == ApiKey)
        return QObject::tr("Amazon Bedrock takes a Bedrock API key as bearer token, or AWS credentials.");
    return QString();
}

toAssistantHttpRequest toAssistantBuildRequest(const toAssistantBackend &backend, const toAssistantCredentials &credentials,
                                               QJsonObject body, const QDateTime &now)
{
    toAssistantHttpRequest request;
    request.url = backend.url();
    request.headers.append(header("content-type", "application/json"));
    request.headers.append(header("anthropic-version", ApiVersion));

    body.insert("model", backend.modelId());
    if (backend.kind == toAssistantBackend::Anthropic && hasServerSideFallback(backend.model))
    {
        body.insert("fallbacks", "default");
        request.headers.append(header("anthropic-beta", "server-side-fallback-2026-07-01"));
    }
    request.body = QJsonDocument(body).toJson(QJsonDocument::Compact);

    switch (backend.auth)
    {
        case toAssistantBackend::ApiKey:
            request.headers.append(header(backend.kind == toAssistantBackend::Foundry ? "api-key" : "x-api-key", credentials.secret.toUtf8()));
            break;
        case toAssistantBackend::BearerToken:
            request.headers.append(header("authorization", "Bearer " + credentials.secret.toUtf8()));
            break;
        case toAssistantBackend::AwsSignature:
            sign(request, credentials, backend.region, "bedrock-mantle", now);
            break;
    }
    return request;
}
