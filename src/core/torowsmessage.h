// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include "core/toqueryremarks.h"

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

/** What the server remarked on a statement that worked, as a sentence to
 * stand behind what it did: "2 warnings: SHOW WARNINGS lists them.", or the
 * texts themselves where TOra has them. Empty when there is nothing. */
QString toRemarksMessage(const toQueryRemarks &remarks);

/** The same on one line, for a status line or an answer: several texts
 * one behind the other, "2 warnings: this; that". */
QString toRemarksLine(const toQueryRemarks &remarks);

/** said, with the remarks behind it when there are any. */
QString toWithRemarks(const QString &said, const toQueryRemarks &remarks);

/** INSERT, UPDATE, DELETE or MERGE when the statement begins with one of
 * them (after comments), else empty: what a message may name it by. */
QString toRowsVerb(const QString &sql);
