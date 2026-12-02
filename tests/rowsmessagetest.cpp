// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
// Checks the words the SQL Editor uses for what a statement did, as Toad
// and SQL*Plus say it.
#include "core/torowsmessage.h"

#include <iostream>

namespace
{
int failures = 0;

void expect(const QString &sql, unsigned long rows, const QString &wanted)
{
    const QString got = toRowsMessage(sql, rows);
    if (got != wanted)
    {
        std::cout << "FAILED: " << sql.toStdString() << " (" << rows << "): \""
                  << got.toStdString() << "\", wanted \"" << wanted.toStdString() << "\"\n";
        ++failures;
    }
}
}

int main()
{
    expect("DELETE FROM CI_CCL_CTL_ALG\n WHERE ALG_CD IN ('A','B')", 1320, "1320 rows deleted.");
    expect("delete from t where 1 = 0", 0, "0 rows deleted.");
    expect("update t set a = 1", 1, "1 row updated.");
    expect("  -- a comment\n/* another */\n insert into t values (1)", 3, "3 rows inserted.");
    expect("MERGE INTO t USING s ON (t.id = s.id) WHEN MATCHED THEN UPDATE SET t.a = s.a", 2, "2 rows merged.");
    expect("select * from dual", 1, "1 row processed.");
    expect("begin execute immediate 'roll' || 'back'; end;", 1, "PL/SQL procedure successfully completed.");
    expect("DECLARE n NUMBER; BEGIN NULL; END;", 0, "PL/SQL procedure successfully completed.");
    expect("create table t (a number)", 0, QString());
    expect("", 0, QString());
    expect("/* never closed", 0, QString());
    return failures == 0 ? 0 : 1;
}
