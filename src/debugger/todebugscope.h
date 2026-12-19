// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QList>
#include <QtCore/QMap>
#include <QtCore/QString>

/** What a piece of PL/SQL declares, as far as the debugger needs to know
 * it: DBMS_DEBUG reads a variable by name but cannot list them, so the
 * names come from the unit's source. (docs/DEBUGGER-PLAN.md, "The DBMS_DEBUG
 * engine")
 */
struct toDebugDeclared
{
    enum Kind
    {
        Parameter,
        Variable,
        Constant,
        Cursor,
        LoopIndex,   // FOR i IN 1..n
        LoopRecord   // FOR r IN (SELECT ...) / FOR r IN c
    };
    Kind kind = Variable;
    /** As the database knows it: an unquoted name in capitals, a quoted one as written between its quotes */
    QString name;
    /** The text of its type as written, empty where there is none (a loop's) */
    QString type;
    int line = 0;
};

/** A record or collection type the source declares */
struct toDebugDeclaredType
{
    enum Kind
    {
        Record,
        IndexBy,      // TABLE OF ... INDEX BY ...
        NestedTable,  // TABLE OF ...
        Varray,
        RefCursor,
        Other
    };
    Kind kind = Other;
    QString name;
    QList<QPair<QString, QString>> fields;  // Record: member and its type as written
    QString element;                        // the collections: the element's type as written
};

struct toDebugScope
{
    /** Those of the frame that executes the line, outermost first: the
     * innermost routine's parameters, then its declarations, then those of
     * the nested blocks and loops that hold the line. A name declared again
     * further in shadows the one before; both are listed. What an enclosing
     * routine declares is not here: it is in that routine's frame.
     */
    QList<toDebugDeclared> locals;
    /** Declared at the level of the package (body or specification) */
    QList<toDebugDeclared> globals;
    /** Every record and collection type declared anywhere in the source, by name */
    QMap<QString, toDebugDeclaredType> types;
    /** The innermost routine that holds the line, empty in an anonymous block */
    QString routine;
    /** False if the source has syntax the grammar does not take: what was understood is still given */
    bool complete = true;
};

/** What is visible at a line of a unit's source.
 *
 * The source is that of ALL_SOURCE (starting "PROCEDURE x", "PACKAGE BODY x",
 * "TRIGGER x", ...) or an anonymous block; line 1 is its first line.
 */
toDebugScope toDebugScopeAt(const QString &source, int line);

/** The name as the database knows it: "x" -> X, "\"Mixed\"" -> Mixed */
QString toDebugNormalName(const QString &written);

/** The stored routines a PL/SQL block may call, as written: each a list of
 * names (pkg.routine, schema.pkg.routine, routine), normalized as the
 * database stores them, once each in the order written. Statement calls,
 * function calls in expressions and in its SQL count; a call through a
 * database link does not, nor a name the block declares itself (a
 * variable, a local routine, a parameter, a loop's index). Which of them
 * are stored routines only the dictionary says.
 */
QList<QStringList> toDebugCalledNames(const QString &block, bool *complete = nullptr);

/** The lines of a package body (from ALL_SOURCE, line 1 its first) on
 * which the package's routines of that name are written: one per
 * overload, at the line of PROCEDURE or FUNCTION. Forward declarations
 * and routines nested in another are left out. The name is as the
 * database stores it (as toDebugCalledNames gives it), compared exactly.
 */
QList<int> toDebugRoutineHeaders(const QString &bodySource, const QString &routine, bool *complete = nullptr);
