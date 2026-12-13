// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The order in which the Oracle clients found are tried (core/tooracleclientorder.h)
#include "core/tooracleclientorder.h"

#include <cstdio>

static int failed = 0;
static void check(bool ok, const char *what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        ++failed;
}

typedef QMap<QString, QVariant> Client;
static Client client(const QString &home, bool instant, bool bundled = false, const QString &provider = "Oracle")
{
    Client c;
    c["PROVIDER"] = provider;
    c["ORACLE_HOME"] = home;
    c["IS INSTANT"] = instant;
    if (bundled)
        c["BUNDLED"] = true;
    return c;
}
static QString homes(const QList<Client> &found, const QList<toOracleClientOrder::Choice> &order)
{
    QStringList names;
    for (const auto &choice : order)
        names << found.at(choice.Index).value("ORACLE_HOME").toString() + (found.at(choice.Index).value("IS INSTANT").toBool() ? "(i)" : "");
    return names.join(" ");
}

int main()
{
    // as the finders give them: registered full clients, then Instant Clients
    const QList<Client> found = { client("/full19", false), client("/full12", false), client("/other", false, false, "QPSQL"),
                                  client("/ic23", true), client("/ic21", true) };
    using toOracleClientOrder::order;

    check(homes(found, order(found, "Oracle", "", "")) == "/full19 /full12 /ic23(i) /ic21(i)",
          "nothing set: full clients, then Instant Clients, each as found");
    check(homes(found, order(found, "Oracle", "", "/ic21")) == "/ic21(i) /full19 /full12 /ic23(i)",
          "ORACLE_HOME names an Instant Client: it goes before the registered full clients");
    check(homes(found, order(found, "Oracle", "", "/full12")) == "/full12 /full19 /ic23(i) /ic21(i)",
          "ORACLE_HOME names the second full client: it goes first");
    check(homes(found, order(found, "Oracle", "/ic23", "/ic21")) == "/ic23(i) /ic21(i) /full19 /full12",
          "the folder of Preferences goes before ORACLE_HOME");
    check(homes(found, order(found, "Oracle", "/ic23/", "/nowhere")) == "/ic23(i) /full19 /full12 /ic21(i)",
          "a trailing separator does not matter; an ORACLE_HOME with no client in it changes nothing");

    QList<Client> carried = found;
    carried << client("/inside", true, true);
    check(homes(carried, order(carried, "Oracle", "/ic23", "/ic21")).startsWith("/inside(i) /ic23(i) /ic21(i)"),
          "the client that comes with TOra goes before everything");

    // one folder found by both finders: the full client of it first, each once
    const QList<Client> both = { client("/full19", false), client("/home", true), client("/home", false) };
    check(homes(both, order(both, "Oracle", "", "/home")) == "/home /home(i) /full19", "one folder as both kinds: its full client first");

    const auto why = order(found, "Oracle", "/ic23", "/ic21");
    check(why.size() == 4 && why.at(0).Why.contains("Preferences") && why.at(1).Why == "ORACLE_HOME" && why.at(2).Why.contains("full")
          && why.at(3).Why.contains("full"), "each choice says why it has its place");
    check(order(found, "Oracle", "", "").size() == 4, "clients of other databases are left out");

    std::printf("%d failed\n", failed);
    return failed ? 1 : 0;
}
