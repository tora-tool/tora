// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Checks the log of what agents did through TOra's tools: the line for a
// call, what came of it, and what goes into the file of the day.
#include "assistant/toassistantlog.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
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
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);

    check(toAssistantLog::summary("run_query", { { "sql", "select *\n  from   emp" } }) == "run_query  select * from emp", "a statement on one line");
    check(toAssistantLog::summary("trigger_action", { { "id", "database.schema_browser" } }) == "trigger_action  database.schema_browser", "an action by its id");
    check(toAssistantLog::summary("get_context", {}) == "get_context", "a call with nothing to say of");
    check(toAssistantLog::summary("run_query", { { "sql", QString(300, 'x') } }).size() < 130, "a long statement is cut");
    check(toAssistantLog::acts("execute_statement") && toAssistantLog::acts("compile_object") && toAssistantLog::acts("answer_dialog")
          && !toAssistantLog::acts("run_query") && !toAssistantLog::acts("describe_table"), "which tools do something");

    toAssistantLog::State state;
    check(toAssistantLog::outcome({ { "row_count", 3 } }, false, state) == "3 row(s)" && state == toAssistantLog::Done, "rows");
    check(toAssistantLog::outcome({ { "error", "ORA-00942: table or view does not exist" } }, false, state).startsWith("failed: ORA-00942")
          && state == toAssistantLog::Failed, "an error");
    check(toAssistantLog::outcome({ { "done", false }, { "declined_by_user", true } }, false, state) == "declined by you"
          && state == toAssistantLog::Declined, "declined");
    check(toAssistantLog::outcome({ { "status", "VALID" } }, false, state) == "VALID", "the status of a compile");
    check(toAssistantLog::outcome({}, true, state) == "failed" && state == toAssistantLog::Failed, "failed without a word");

    QTemporaryDir folder;
    toAssistantLog log;
    log.setFolder(folder.path());
    const int looked = log.begin("scott@testdb", "describe_table", { { "name", "EMP" } });
    const int ran = log.begin("scott@testdb", "execute_statement", { { "sql", "update emp set sal = sal + 1" } });
    check(log.rowCount() == 2 && log.data(log.index(1, toAssistantLog::Result), Qt::DisplayRole).toString() == "running ...", "a call shows while it runs");
    log.end(ran, { { "rows_affected", 14 } }, false);
    log.end(looked, { { "columns", QJsonArray() } }, false);
    check(log.data(log.index(1, toAssistantLog::Result), Qt::DisplayRole).toString() == "14 row(s) changed"
          && log.data(log.index(1, toAssistantLog::What), Qt::DisplayRole).toString() == "execute_statement  update emp set sal = sal + 1"
          && log.data(log.index(1, 0), Qt::UserRole).toBool() && !log.data(log.index(0, 0), Qt::UserRole).toBool()
          && log.entry(1).detail.startsWith("update emp set sal = sal + 1") && log.entry(1).detail.contains("rows_affected"),
          "the answer is put to its call, whichever comes back first; the whole call is kept");
    const int failed = log.begin("scott@testdb", "describe_table", { { "name", "NOPE" } });
    log.end(failed, { { "error", "no such table" } }, false);

    const QStringList files = QDir(folder.path()).entryList({ "activity-*.log" });
    QFile file(folder.path() + "/" + files.value(0));
    const QByteArray written = file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    check(files.size() == 1 && written.count('\n') == 2 && written.contains("execute_statement") && written.contains("14 row(s) changed")
          && written.contains("no such table") && !written.contains("\"EMP\""),
          "the file of the day has what was done and what failed, not the lookups that worked");

    std::cout << (failures ? "assistant log: failed\n" : "assistant log: ok\n");
    return failures ? 1 : 0;
}
