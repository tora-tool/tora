// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QJsonObject>
#include <QtCore/QString>

#include <functional>

class toImportData;

// What the assistant's import_* tools do, on the session of an import
// window. Nothing here approves, declines or takes back a step: this file
// has no way to the user's hand (toImportUser), and is not allowed one.
namespace toImportAssistTools
{
    // what: "begin", "add_file", "set_block", "profile", "test_step",
    // "propose", "pending", "apply", "query", "save". values: whether
    // values of the files may be given (the policy DisableAssistantRowData
    // makes it false: shapes and counts only). Called on the UI thread;
    // answers there, later, with the result or { error }.
    // "set_target": a table of the work copy is put into the window as
    // what is loaded, with the table of the database it goes to; answers
    // when the window has matched the columns and checked every row.
    // Nothing is loaded: Load, Commit and Rollback are the user's buttons.
    void target(toImportData *window, const QJsonObject &input, bool values, const std::function<void(const QJsonObject &)> &done);
    void call(toImportData *window, const QString &what, const QJsonObject &input, bool values,
              const std::function<void(const QJsonObject &)> &done);
}
