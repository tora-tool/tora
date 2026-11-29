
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

#include "core/tora_export.h"

#include <QtCore/QObject>
#include <QtCore/QProcess>
#include <QtCore/QString>
#include <QtCore/QStringList>

/** A tunnel to a database that a build for testers carries: a cloudflared
 * and a file that says where to, in a folder "tunnel" inside the
 * application (macOS: TOra.app/Contents/Resources/tunnel) or beside the
 * providers. While TOra runs, "cloudflared access tcp" listens on a port of
 * this machine and carries what connects there to the database's host,
 * past Cloudflare Access, which lets a service token in.
 *
 * The file, tunnel.env, has lines NAME=value:
 *   TORA_TUNNEL_HOSTNAME          the host name published by the tunnel
 *   TORA_TUNNEL_PORT              the local port to listen on
 *   TUNNEL_SERVICE_TOKEN_ID       the token of Cloudflare Access ...
 *   TUNNEL_SERVICE_TOKEN_SECRET   ... and its secret
 *   TORA_TUNNEL_SERVICE           (optional) the database service, to show the user what to connect to
 *
 * The token is given to cloudflared in its environment only: never as an
 * argument, which every user of the machine could read, and never in
 * TOra's own environment, which the programs TOra starts (the agents of the
 * assistant) would inherit. It is a secret of the one who made the build:
 * the file is never part of the sources, and whoever has the application
 * can read it.
 */
namespace toTunnel
{
    struct Settings
    {
        QString hostname, tokenId, tokenSecret, service;
        int port = 0;
        bool valid() const
        {
            return !hostname.isEmpty() && port > 0 && port < 65536 && !tokenId.isEmpty() && !tokenSecret.isEmpty();
        }
    };

    /** What the text of a tunnel.env says */
    TORA_EXPORT Settings parse(const QString &text);
    /** The arguments for cloudflared: nothing of the token is among them */
    TORA_EXPORT QStringList arguments(const Settings &settings);
    /** The environment for cloudflared: the given one with the token added */
    TORA_EXPORT QStringList environment(const Settings &settings, const QStringList &base);
    /** The folder a bundled tunnel is in, whether or not there is one */
    TORA_EXPORT QString folder();
}

/** The tunnel of this run of TOra, if the build carries one */
class TORA_EXPORT toTunnelProcess : public QObject
{
        Q_OBJECT;
    public:
        static toTunnelProcess &instance();

        /** Start cloudflared if the application carries one and its file is complete. Stopped when TOra ends. */
        void startIfBundled();
        void stop();

        /** Whether the tunnel's port answers now: cloudflared takes some seconds from its start to that */
        bool listening() const;
        /** Whether this build carries a tunnel */
        bool bundled() const { return m_settings.valid(); }
        /** For the user: where to connect and whether the tunnel runs; empty without a tunnel */
        QString description() const;
        /** The last of what cloudflared said, for a tunnel that does not come up */
        QString lastOutput() const { return m_output.right(1500); }

    private:
        explicit toTunnelProcess(QObject *parent = nullptr);

        toTunnel::Settings m_settings;
        QProcess *m_process = nullptr;
        // the port answered before anything was started: the tunnel of another TOra that runs, which is used as it is
        bool m_shared = false;
        QString m_output, m_problem;
};
