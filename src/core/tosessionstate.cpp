// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tosessionstate.h"

#include <QtCore/QRegularExpression>

bool toSessionState::changes(const QString &sql, toScriptSplit::Dialect dialect)
{
    // without comments, the text of strings and quoted names taken out
    const QString bare = toScriptSplit::bare(sql, dialect).simplified().toUpper();
    if (bare.isEmpty())
        return false;
    const auto starts = [&bare](const char *pattern)
    {
        return QRegularExpression(QLatin1String("^(?:") + QLatin1String(pattern) + QLatin1String(")\\b")).match(bare).hasMatch();
    };
    switch (dialect)
    {
        case toScriptSplit::MySql:
            // (EXECUTE runs a text that is not seen here; a lock of GET_LOCK stays with the session)
            return starts("SET|USE|PREPARE|DEALLOCATE PREPARE|EXECUTE|LOCK TABLES?|UNLOCK TABLES?|CALL|BEGIN NOT ATOMIC"
                          "|CREATE (?:OR REPLACE )?TEMPORARY TABLE|DROP TEMPORARY TABLE")
                   || QRegularExpression("@[A-Z0-9_$.]+ ?:=|\\bINTO @|\\bGET_LOCK ?\\(").match(bare).hasMatch();
        case toScriptSplit::Postgres:
            return starts("SET|RESET|DISCARD|DO|PREPARE|DEALLOCATE|LISTEN|UNLISTEN|LOAD|DECLARE|CALL"
                          "|CREATE (?:OR REPLACE )?(?:(?:GLOBAL|LOCAL) )?(?:TEMPORARY|TEMP) (?:TABLE|VIEW|SEQUENCE|RECURSIVE VIEW)")
                   // (a lock of the session, which outlives the transaction: pg_advisory_xact_lock does not)
                   || QRegularExpression("\\bSET_CONFIG ?\\(|\\bPG_(?:TRY_)?ADVISORY_LOCK(?:_SHARED)? ?\\(").match(bare).hasMatch();
        default:
            return starts("ALTER SESSION|SET ROLE|BEGIN|DECLARE|CALL|EXEC|EXECUTE|<<|CREATE PRIVATE TEMPORARY TABLE");
    }
}
