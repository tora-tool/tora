// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QtCore/QString>

/** What a statement did, in the words of SQL*Plus and Toad: "1320 rows
 * deleted.", "1 row updated.", "0 rows inserted.". INSERT, UPDATE, DELETE
 * and MERGE are named by their verb, whatever the count, so a DELETE that
 * found nothing says so. An anonymous block (BEGIN, DECLARE) gets "PL/SQL
 * procedure successfully completed.". Any other statement gets "N rows processed." when
 * it touched rows, and an empty string when not: the caller says what fits
 * ("Statement executed").
 */
QString toRowsMessage(const QString &sql, unsigned long rows);

/** INSERT, UPDATE, DELETE or MERGE when the statement begins with one of
 * them (after comments), else empty: what a message may name it by. */
QString toRowsVerb(const QString &sql);
