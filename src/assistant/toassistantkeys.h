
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

#include <QtCore/QObject>

#include <functional>

/** Keeps the credentials of the assistant's service in the keyring of the
 * system: the Secret Service or KWallet on Linux, the Credential Manager on
 * Windows, the Keychain on macOS. They are never written to TOra's
 * settings, and there is no other place to fall back on: without a keyring
 * the user is told so and nothing is stored.
 *
 * There is one entry for each kind of service, so that changing from one
 * to another and back does not lose a key.
 */
class toAssistantKeys : public QObject
{
        Q_OBJECT;
    public:
        explicit toAssistantKeys(QObject *parent = nullptr);

        /** @param done problem is empty if it worked; credentials are empty if none are stored */
        void read(toAssistantBackend::Kind kind,
                  std::function<void(const toAssistantCredentials &credentials, const QString &problem)> done);
        void write(toAssistantBackend::Kind kind, const toAssistantCredentials &credentials,
                   std::function<void(const QString &problem)> done);
        void remove(toAssistantBackend::Kind kind, std::function<void(const QString &problem)> done);

        /** The credentials as one text, as it is stored, and back */
        static QByteArray pack(const toAssistantCredentials &credentials);
        static toAssistantCredentials unpack(const QByteArray &stored);
};
