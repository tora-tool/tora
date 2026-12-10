// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/toimportscratch.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QJsonObject>

// What a table of the scratch database holds, column by column: the first
// thing the assistant asks for, and the place every count it may quote
// comes from (docs/ASSISTED-IMPORT-PLAN.md, "Value-problem catalog").
//
// A profile measures and names; it proposes nothing and changes nothing.
// Each finding carries the rows it was seen in, so that what is said about
// a file can be checked against the file.
namespace toImportProfile
{
    struct Options
    {
        // false: values are given as shapes ("AAA-9999") and counts only,
        // never as themselves (the policy DisableAssistantRowData)
        bool values = true;
        int top = 8;        // most frequent values listed for a column
        int rowsListed = 30;// rows named for a finding, as ranges
    };

    // The profile of one table (w_<id>, or src_<id> for a sheet as read):
    //   rows, columns: [ { id, heading, filled, empty, distinct, kinds,
    //   shapes, top, lengths, findings: [ { what, count, rows, ... } ] } ],
    //   rows_like: [ ... ]  (rows that look like titles, subtotals, a
    //   repeated heading), duplicates
    // headings: by column id; may be empty.
    QJsonObject table(toImportScratch &scratch, const QString &table, const QHash<QString, QString> &headings, const Options &options,
                      QString &error);

    // The first rows of a sheet as read, for finding where the data begins:
    // each row with its number, how many cells are filled and what kinds
    QJsonObject layout(toImportScratch &scratch, const QString &sourceId, int rows, const Options &options, QString &error);

    // The date formats a text could be, of the ones the profile tries
    QStringList dateFormatsOf(const QString &text);
}
