// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program
// with the Oracle Client libraries and distribute executables, as long
// as you follow the requirements of the GNU GPL in regard to all of the
// software in the executable aside from Oracle client libraries.

// A dictionary view a login may not read, said in one sentence.

#include "core/tomissingrights.h"

#include <cstdio>

static int failures = 0;

static void check(bool ok, const char *what, const QString &got = QString())
{
    if (!ok)
    {
        failures++;
        std::printf("FAIL %s\n%s\n", what, got.toUtf8().constData());
    }
}

int main()
{
    using toMissingRights::said;
    QString text = said("ORA-00942: table or view \"SYS\".\"V_$SQL\" does not exist\nHelp: x\n\nlast SQL statement:\nselect * from v$sql");
    check(text.startsWith("This login may not read V$SQL."), "a V$ view, by the name the user knows", text);

    text = said("ORA-00942: table or view \"SYS\".\"GV_$PROCESS\" does not exist");
    check(text.contains("GV$PROCESS"), "a GV$ view", text);

    text = said("ORA-00942: table or view \"SYS\".\"DBA_EXTENTS\" does not exist");
    check(text.contains("DBA_EXTENTS") && text.contains("SELECT_CATALOG_ROLE"), "a DBA_ view, and what to ask for", text);

    text = said("ORA-00942: table or view \"HR\".\"EMPLOYEES\" does not exist");
    check(text.isEmpty(), "a table of a schema: the error stays as it is", text);

    text = said("ORA-00942: table or view \"SYS\".\"DBA_OBJECTS\" does not exist\nlast SQL statement:\nselect * from hr.employees");
    check(text.contains("DBA_OBJECTS"), "the object named decides, not the statement", text);

    // Oracle 19c does not name the object
    text = said("ORA-00942: table or view does not exist\n\nlast SQL statement:\nselect sid from v$session s, dba_users u");
    check(text.startsWith("This login may not read the dictionary views"), "19c: from the statement", text);

    text = said("ORA-00942: table or view does not exist\n\nlast SQL statement:\nselect * from my_table");
    check(text.isEmpty(), "19c: a statement without such a view", text);

    text = said("ORA-01031: insufficient privileges");
    check(text.isEmpty(), "another error", text);

    text = said("");
    check(text.isEmpty(), "nothing", text);

    if (failures)
        std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
