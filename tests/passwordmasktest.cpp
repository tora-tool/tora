// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// No password in a message: toPasswordMask::mask on the statements that carry one.

#include "core/topasswordmask.h"

#include <cstdio>

static int failed = 0;

static void check(const char *text, const char *expected)
{
    const QString got = toPasswordMask::mask(QString::fromUtf8(text));
    if (got != QString::fromUtf8(expected))
    {
        ++failed;
        printf("FAIL  %s\n  got      %s\n  expected %s\n", text, qPrintable(got), expected);
    }
}

int main()
{
    // Oracle
    check("CREATE USER \"X\" IDENTIFIED BY \"se cret\" DEFAULT TABLESPACE users", "CREATE USER \"X\" IDENTIFIED BY \"********\" DEFAULT TABLESPACE users");
    check("alter user scott identified by tiger", "alter user scott identified by ********");
    check("ALTER USER scott IDENTIFIED BY tiger REPLACE lion;", "ALTER USER scott IDENTIFIED BY ******** REPLACE ********;");
    check("ALTER USER scott IDENTIFIED BY \"ti\"\"ger\" REPLACE \"old one\" ACCOUNT UNLOCK", "ALTER USER scott IDENTIFIED BY \"********\" REPLACE \"********\" ACCOUNT UNLOCK");
    check("ALTER USER scott IDENTIFIED BY VALUES 'S:ABCDEF0123'", "ALTER USER scott IDENTIFIED BY VALUES '********'");
    check("CREATE DATABASE LINK l CONNECT TO hr IDENTIFIED BY hr USING 'db'", "CREATE DATABASE LINK l CONNECT TO hr IDENTIFIED BY ******** USING 'db'");
    check("ORA-28003: password verification for the specified password failed\nlast SQL statement:\nCREATE USER \"X\" IDENTIFIED BY \"abc\"",
          "ORA-28003: password verification for the specified password failed\nlast SQL statement:\nCREATE USER \"X\" IDENTIFIED BY \"********\"");
    check("CREATE USER x IDENTIFIED EXTERNALLY", "CREATE USER x IDENTIFIED EXTERNALLY");
    check("CREATE ROLE r IDENTIFIED GLOBALLY", "CREATE ROLE r IDENTIFIED GLOBALLY");
    check("connect scott/tiger@orcl\nselect 1 from dual", "connect scott/********@orcl\nselect 1 from dual");
    check("set echo on\n  CONN hr/hr\n", "set echo on\n  CONN hr/********\n");
    // MySQL and MariaDB
    check("CREATE USER 'a'@'%' IDENTIFIED BY 'it''s; \\' me'", "CREATE USER 'a'@'%' IDENTIFIED BY '********'");
    check("ALTER USER 'a'@'%' IDENTIFIED WITH caching_sha2_password BY 'new' REPLACE 'old'", "ALTER USER 'a'@'%' IDENTIFIED WITH caching_sha2_password BY '********' REPLACE '********'");
    check("CREATE USER a IDENTIFIED WITH mysql_native_password AS '*94BDCEBE19083CE2A1F959FD02F964C7AF4CFC29'", "CREATE USER a IDENTIFIED WITH mysql_native_password AS '********'");
    check("CREATE USER a IDENTIFIED BY RANDOM PASSWORD", "CREATE USER a IDENTIFIED BY RANDOM PASSWORD");
    check("SET PASSWORD FOR 'a'@'%' = 'secret'", "SET PASSWORD FOR 'a'@'%' = '********'");
    check("SET PASSWORD = PASSWORD('secret')", "SET PASSWORD = PASSWORD('********')");
    check("You have an error in your SQL syntax near 'IDENTIFIED BY 'sec' at line 1", "You have an error in your SQL syntax near 'IDENTIFIED BY '********' at line 1");
    // PostgreSQL
    check("ALTER ROLE r WITH LOGIN PASSWORD 'se''cret' VALID UNTIL 'infinity'", "ALTER ROLE r WITH LOGIN PASSWORD '********' VALID UNTIL 'infinity'");
    check("CREATE ROLE r ENCRYPTED PASSWORD 'SCRAM-SHA-256$4096:abc'", "CREATE ROLE r ENCRYPTED PASSWORD '********'");
    check("CREATE USER MAPPING FOR u SERVER s OPTIONS (user 'u', password 'p')", "CREATE USER MAPPING FOR u SERVER s OPTIONS (user 'u', password '********')");
    check("ALTER ROLE r PASSWORD NULL", "ALTER ROLE r PASSWORD NULL");
    // nothing to hide
    check("select password_life_time, identified_by from t where connected = 1", "select password_life_time, identified_by from t where connected = 1");
    check("ALTER PROFILE p LIMIT PASSWORD_LIFE_TIME 90", "ALTER PROFILE p LIMIT PASSWORD_LIFE_TIME 90");
    check("ALTER USER x PASSWORD EXPIRE", "ALTER USER x PASSWORD EXPIRE");
    check("select 'connect a/b' from dual", "select 'connect a/b' from dual");
    // masked once is masked: a text that passes twice stays as it is
    check("ALTER USER scott IDENTIFIED BY ******** REPLACE ********;", "ALTER USER scott IDENTIFIED BY ******** REPLACE ********;");
    // for where the statement can be run again: the quotes go with the password, and what is left no database takes
    const auto unusable = [](const char *text, const char *expected)
    {
        const QString got = toPasswordMask::unusable(QString::fromUtf8(text));
        if (got != QString::fromUtf8(expected))
        {
            ++failed;
            printf("FAIL  unusable: %s\n  got      %s\n  expected %s\n", text, qPrintable(got), expected);
        }
    };
    unusable("update users set password = 'Winter-2027' where id = 1", "update users set password = ******** where id = 1");
    unusable("ALTER USER scott IDENTIFIED BY \"ti\"\"ger\" REPLACE \"old one\"", "ALTER USER scott IDENTIFIED BY ******** REPLACE ********");
    unusable("ALTER USER 'a'@'%' IDENTIFIED WITH caching_sha2_password BY 'new' REPLACE 'old'", "ALTER USER 'a'@'%' IDENTIFIED WITH caching_sha2_password BY ******** REPLACE ********");
    unusable("ALTER ROLE r WITH LOGIN PASSWORD 'se''cret' VALID UNTIL 'infinity'", "ALTER ROLE r WITH LOGIN PASSWORD ******** VALID UNTIL 'infinity'");
    unusable("SET PASSWORD = PASSWORD('secret')", "SET PASSWORD = PASSWORD(********)");
    unusable("alter user scott identified by tiger", "alter user scott identified by ********");
    unusable("ALTER USER scott IDENTIFIED BY ******** REPLACE ********", "ALTER USER scott IDENTIFIED BY ******** REPLACE ********");
    unusable("select 1 from dual", "select 1 from dual");
    printf("%d failed\n", failed);
    return failed ? 1 : 0;
}
