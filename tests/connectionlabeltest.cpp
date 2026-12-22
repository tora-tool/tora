// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toconnectionlabel.h"

#include <cstdio>

static int failed = 0;
static void check(bool ok, const char *what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        ++failed;
}

int main()
{
    using toConnectionLabel::server;
    check(server("db1:1521", "ORCL", 1) == "db1:1521", "a host is the server");
    check(server("", "//db1:1521/ORCL", 1) == "db1:1521", "no host: the one inside //host:port/service");
    check(server("", "//db1:1521/ORCL", 1) != server("", "//db2:1521/ORCL", 2), "two servers with one service read differently");
    check(server("", "ORCL", 2) == "2", "neither: the connection's number");
    check(!server("", "", 3).isEmpty() && !server(" ", "//", 4).isEmpty(), "never empty");
    return failed ? 1 : 0;
}
