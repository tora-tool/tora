// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QString>
#include <QtCore/QStringList>

/** The statement at the cursor of the SQL Editor made into the block the
 * debugger runs (docs/DEBUG-FROM-EDITOR.md, "What it debugs").
 */
struct toDebugBlockText
{
    /** The block to run, on the lines of the statement; empty with error */
    QString text;
    /** Why the statement cannot be debugged, for the user */
    QString error;
    /** It was written as CALL or EXEC */
    bool rewritten = false;
};

/** A PL/SQL block (DECLARE, BEGIN) as it is; EXEC p(...) as
 * BEGIN p(...); END;; CALL p(...) as BEGIN p(...); END; and
 * CALL f(...) INTO :b as BEGIN :b := f(...); END;. Anything else, and a CALL
 * of another form (a method chain, a database link, more after it), is
 * refused with a reason. The text must hold one statement; a slash line
 * ending it is left out.
 */
toDebugBlockText toDebugPrepareBlock(const QString &statement);

/** The block with each bind variable written in the debugger's bind form,
 * :name<char[4000],inout>. Every bind is passed in and read back: a value
 * the block only writes is passed in as NULL. The names, once each and in
 * the order written, go to names. Binds inside strings (q-quoted ones
 * too), quoted names and comments are not binds. A numbered bind (:1), a
 * quoted one (:"x") or an indicator (:x:y) is refused through error.
 */
QString toDebugBindForm(const QString &block, QStringList *names, QString *error);
