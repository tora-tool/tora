// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Checks what TOra makes of a tunnel's file, and that the token reaches
// cloudflared through its environment only.
#include "core/totunnel.h"

#include <QtCore/QCoreApplication>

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
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const toTunnel::Settings settings = toTunnel::parse(
        "# the testers' tunnel\n"
        "TORA_TUNNEL_HOSTNAME=tora-db.example.org\n"
        "export TORA_TUNNEL_PORT = 15210\n"
        "TUNNEL_SERVICE_TOKEN_ID=\"abc123.access\"\n"
        "TUNNEL_SERVICE_TOKEN_SECRET='s3cr3t=with=equals'\n"
        "TORA_TUNNEL_SERVICE=FREEPDB1\n"
        "SOMETHING_ELSE=ignored\n"
        "no equals sign here\n");
    check(settings.valid() && settings.hostname == "tora-db.example.org" && settings.port == 15210 && settings.tokenId == "abc123.access"
          && settings.tokenSecret == "s3cr3t=with=equals" && settings.service == "FREEPDB1", "the file is read: comments, export, quotes, a value with equals signs");
    check(!toTunnel::parse("TORA_TUNNEL_HOSTNAME=h\nTORA_TUNNEL_PORT=15210\nTUNNEL_SERVICE_TOKEN_ID=a\n").valid()
          && !toTunnel::parse("TORA_TUNNEL_HOSTNAME=h\nTORA_TUNNEL_PORT=0\nTUNNEL_SERVICE_TOKEN_ID=a\nTUNNEL_SERVICE_TOKEN_SECRET=b\n").valid()
          && !toTunnel::parse("").valid(), "a file that lacks something is no tunnel");

    const QStringList arguments = toTunnel::arguments(settings);
    check(arguments == QStringList({ "access", "tcp", "--hostname", "tora-db.example.org", "--url", "127.0.0.1:15210" }),
          "cloudflared listens on this machine alone");
    bool leaked = false;
    for (const QString &argument : arguments)
        leaked = leaked || argument.contains("abc123") || argument.contains("s3cr3t");
    check(!leaked, "nothing of the token is among the arguments");

    const QStringList environment = toTunnel::environment(settings, { "PATH=/usr/bin", "TUNNEL_SERVICE_TOKEN_ID=old", "HOME=/home/u" });
    check(environment.contains("PATH=/usr/bin") && environment.contains("HOME=/home/u") && environment.contains("TUNNEL_SERVICE_TOKEN_ID=abc123.access")
          && environment.contains("TUNNEL_SERVICE_TOKEN_SECRET=s3cr3t=with=equals") && !environment.contains("TUNNEL_SERVICE_TOKEN_ID=old")
          && environment.size() == 4, "the token is in the environment made for cloudflared, once");
    check(qEnvironmentVariableIsEmpty("TUNNEL_SERVICE_TOKEN_SECRET"), "and not in this program's own");

    std::cout << (failures ? "tunnel: failed\n" : "tunnel: ok\n");
    return failures ? 1 : 0;
}
