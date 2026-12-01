// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Checks where TOra looks for the Oracle client's tnsnames.ora, and in
// which order.
#include "core/tooracletns.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QTemporaryDir>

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

void names(const QString &folder)
{
    QDir().mkpath(folder);
    QFile file(folder + "/tnsnames.ora");
    check(file.open(QIODevice::WriteOnly), "tnsnames.ora written");
    file.write("X = (DESCRIPTION=(ADDRESS=(PROTOCOL=TCP)(HOST=h)(PORT=1521))(CONNECT_DATA=(SERVICE_NAME=x)))\n");
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir root;
    const QString home = root.path() + "/home", client = root.path() + "/app/instantclient", own = home + "/oracle/instantclient_23_26",
                  older = home + "/oracle/instantclient_19_8";
    QDir().mkpath(home);
    QDir().mkpath(client);
    using toOracleTns::find;

    toOracleTns::Found found = find(QString(), QString(), client, home, { own, older });
    check(found.folder.isEmpty() && found.file.isEmpty() && found.looked.size() == 5 && found.looked.first().endsWith("/app/instantclient/network/admin")
          && found.looked.last().endsWith("/.oracle"), "with none anywhere none is found, and where was looked is told, in order");

    names(home + "/.oracle");
    found = find(QString(), QString(), client, home, { own, older });
    check(found.file.endsWith("/home/.oracle/tnsnames.ora") && found.from.contains(".oracle"), "~/.oracle is the last place");
    names(home + "/oracle/network/admin");
    check(find(QString(), QString(), client, home, { own, older }).file.endsWith("/home/oracle/network/admin/tnsnames.ora"), "the user's oracle folder goes before it");
    names(older + "/network/admin");
    check(find(QString(), QString(), client, home, { own, older }).folder.endsWith("instantclient_19_8/network/admin"), "the user's own client before that");
    names(own + "/network/admin");
    check(find(QString(), QString(), client, home, { own, older }).folder.endsWith("instantclient_23_26/network/admin"), "of their clients the first given, the newest");
    names(client + "/network/admin");
    found = find(QString(), QString(), client, home, { own, older });
    check(found.folder.endsWith("/app/instantclient/network/admin") && found.looked.size() == 1, "the client in use goes before the others");

    // what the user set is taken as it is
    const QString env = root.path() + "/env", pref = root.path() + "/pref";
    QDir().mkpath(env);
    found = find(QString(), env, client, home, { own });
    check(found.folder == QDir(env).absolutePath() && found.file.isEmpty() && found.from.contains("TNS_ADMIN"),
          "TNS_ADMIN is honored when set, even where it holds no tnsnames.ora (the file says so by being empty)");
    names(pref);
    found = find(pref, env, client, home, { own });
    check(found.folder == QDir(pref).absolutePath() && found.file.endsWith("/pref/tnsnames.ora") && found.from.contains("Preferences"),
          "the folder set in Preferences goes before TNS_ADMIN");
    check(find("   ", "  ", client, home, {}).folder.endsWith("/app/instantclient/network/admin"), "blank settings are no settings");

    std::cout << (failures ? "oracle tns: failed\n" : "oracle tns: ok\n");
    return failures ? 1 : 0;
}
