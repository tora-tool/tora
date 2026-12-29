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

void expectRemarks(const QString &said, int warnings, const QStringList &texts, const QString &listedBy, const QString &wanted)
{
    toQueryRemarks remarks;
    remarks.warnings = warnings;
    remarks.texts = texts;
    remarks.listedBy = listedBy;
    const QString got = toWithRemarks(said, remarks);
    if (got != wanted)
    {
        std::cout << "FAILED: remarks behind \"" << said.toStdString() << "\": \"" << got.toStdString()
                  << "\", wanted \"" << wanted.toStdString() << "\"\n";
        ++failures;
    }
}
}

int main()
{
    // nothing remarked: what was said, as it was
    expectRemarks("1 row inserted.", 0, {}, QString(), "1 row inserted.");
    expectRemarks("Statement executed", 0, {}, "SHOW WARNINGS", "Statement executed");
    // the count, and where the texts are read
    expectRemarks("1 row inserted.", 2, {}, "SHOW WARNINGS", "1 row inserted. 2 warnings: SHOW WARNINGS lists them.");
    expectRemarks("1 row inserted.", 1, {}, "SHOW WARNINGS", "1 row inserted. 1 warning: SHOW WARNINGS lists it.");
    expectRemarks("1 row inserted.", 3, {}, QString(), "1 row inserted. 3 warnings.");
    // a text without a period gets one before the remark
    expectRemarks("Statement executed", 1, {}, "SHOW WARNINGS", "Statement executed. 1 warning: SHOW WARNINGS lists it.");
    expectRemarks(QString(), 1, {}, QString(), "1 warning.");
    // texts that were read are given, each on its line
    expectRemarks("1 row updated.", 2, { "Data truncated for column 'v' at row 1", "Out of range value for column 'n' at row 1" }, "SHOW WARNINGS",
                  "1 row updated. 2 warnings:\nData truncated for column 'v' at row 1\nOut of range value for column 'n' at row 1");
    // on one line, for a status line or an answer: several texts one behind the other, more warnings than texts kept
    {
        toQueryRemarks remarks;
        remarks.warnings = 5;
        remarks.texts = QStringList { "Data truncated for column 'v' at row 1", "Out of range value for column 'n' at row 1" };
        const QString line = toRemarksLine(remarks), wanted = "5 warnings: Data truncated for column 'v' at row 1; Out of range value for column 'n' at row 1";
        if (line != wanted)
        {
            std::cout << "FAILED: the remarks on one line: \"" << line.toStdString() << "\", wanted \"" << wanted.toStdString() << "\"\n";
            ++failures;
        }
        remarks.texts.clear();
        remarks.warnings = 1;
        if (toRemarksLine(remarks) != "1 warning.")
        {
            std::cout << "FAILED: one warning without its text on one line: \"" << toRemarksLine(remarks).toStdString() << "\"\n";
            ++failures;
        }
    }
    // more texts than the count that came with them: the texts count
    expectRemarks("1 row updated.", 0, { "created with compilation errors" }, QString(), "1 row updated. 1 warning: created with compilation errors");
    expect("DELETE FROM RULES\n WHERE RULE_CODE IN ('A','B')", 1320, "1320 rows deleted.");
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
