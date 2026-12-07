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

/** The anonymous block a debug run executes, and its bind variables.
 * (docs/DEBUGGER-PLAN.md, "The call")
 */

/** A bind variable written in TOra's form, :name<type,direction> */
struct toDebugBindRef
{
    QString name;
    bool in = true;
    bool out = false;
};

/** The bind variables of a block in the order written, each name once;
 * those inside string literals, quoted names and comments are not binds
 */
QList<toDebugBindRef> toDebugBinds(const QString &block);

/** One row of ALL_ARGUMENTS for a routine (DATA_LEVEL 0) */
struct toDebugArgument
{
    int position = 0;      // 0: a function's return value
    QString name;          // ARGUMENT_NAME, as stored
    QString dataType;      // DATA_TYPE
    QString plsType;       // PLS_TYPE
    QString typeOwner;     // TYPE_OWNER, TYPE_NAME, TYPE_SUBNAME: a declared type
    QString typeName;
    QString typeSubname;
    QString inOut;         // IN, OUT, IN/OUT
    bool defaulted = false;
};

/** A routine to call: a procedure or function, on its own or in a package */
struct toDebugRoutine
{
    QString owner;
    QString package;  // empty for one on its own
    QString name;
    QList<toDebugArgument> arguments;  // one overload, in position order
};

/** How the block passes a parameter of a type: the variable declared for
 * it, the expression that makes it from the text the user typed (empty if
 * the type cannot be typed in: a record, a collection, an object, a
 * cursor), and the one that makes text of it (empty if it cannot be shown)
 */
struct toDebugPassing
{
    QString declared;
    QString fromText;  // with %1 for the bind
    QString toText;    // with %1 for the variable
};
toDebugPassing toDebugPassingOf(const toDebugArgument &argument);

/** The name of a bind of the block: in<position> for a value given,
 * out<position> for one given back, result for a function's value
 */
QString toDebugInBind(int position);
QString toDebugOutBind(int position);
QString toDebugResultBind();

/** The block that calls the routine with named notation: a variable of the
 * parameter's own type for each parameter, set from a bind (in, in out) or
 * left for the user to fill (records, collections, objects), the routine
 * called, and what it gave back read into binds (out, in out, the function's
 * value). Parameters with a default that the user leaves to it are named in
 * omitted and not passed at all.
 */
QString toDebugCallBlock(const toDebugRoutine &routine, const QStringList &omitted = QStringList());

/** A name as SQL writes it: as it is if it needs no quotes, else in quotes */
QString toDebugSqlName(const QString &stored);
