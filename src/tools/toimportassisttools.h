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

// Assistant tools use the import window's session. Only the UI can issue
// toImportUser to approve, decline or undo a step.
namespace toImportAssistTools
{
    // Operations include begin, add_file, set_block, profile, test_step,
    // propose, pending, apply, query and save. Return the result or { error }
    // asynchronously. Call and complete on the UI thread.
    // DisableAssistantRowData limits results to shapes and counts
    // (values=false).
    // set_target completes after column matching and row validation. Only the
    // user can load, commit or roll back.
    void target(toImportData *window, const QJsonObject &input, bool values, const std::function<void(const QJsonObject &)> &done);
    void call(toImportData *window, const QString &what, const QJsonObject &input, bool values,
              const std::function<void(const QJsonObject &)> &done);
}
