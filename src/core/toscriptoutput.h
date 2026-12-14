// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QList>
#include <QtCore/QString>
#include <QtCore/QStringList>

// What a script's statements gave, as text the way SQL*Plus and Toad's
// Script Output write it: the rows of a query as a table of columns in a
// fixed-width font, with the count under it.
namespace toScriptOutput
{
    /** The widest a column is written; longer values end in an ellipsis. */
    const int MostWidth = 60;

    /** A value on one line: line breaks and tabs become spaces, and what
     *  is longer than MostWidth is cut with an ellipsis. */
    QString cell(const QString &value);

    /** Headings, a line of dashes and the rows. A column whose `numeric`
     *  is true is written to the right. No rows: the headings alone. */
    QString table(const QStringList &headings, const QList<QStringList> &rows, const QList<bool> &numeric = QList<bool>());

    /** "1 row selected." / "12 rows selected." / "no rows selected", and
     *  when not all were read "first 500 rows shown". */
    QString counted(qint64 rows, bool more);
}
