// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/toscriptsplit.h"

#include <QtCore/QString>

// Statements that change the state of the session they run in, so that the
// statements after them have to run in that same session: a setting, the
// current schema or database, package state, a temporary table, a prepared
// statement. A SQL Editor tab that has run one keeps its session.
namespace toSessionState
{
    /** Whether the statement may leave something behind in its session
     *  that a later statement depends on.
     *  Oracle: ALTER SESSION, SET ROLE, any anonymous PL/SQL block
     *  (BEGIN, DECLARE: package state and DBMS_SESSION or
     *  DBMS_APPLICATION_INFO calls cannot be told from outside), and CALL
     *  or EXEC of a routine.
     *  MySQL and MariaDB: SET, USE, CREATE or DROP TEMPORARY TABLE, PREPARE,
     *  LOCK TABLES, a compound statement (BEGIN NOT ATOMIC), CALL, and a
     *  statement that assigns a user variable (@name :=, INTO @name).
     *  PostgreSQL: SET, RESET, DISCARD, DO, PREPARE, LISTEN, LOAD, CREATE
     *  TEMPORARY TABLE or VIEW or SEQUENCE, DECLARE (a cursor), CALL, and
     *  a query that calls set_config. */
    bool changes(const QString &sql, toScriptSplit::Dialect dialect);
}
