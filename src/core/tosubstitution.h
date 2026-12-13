// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QtCore/QChar>
#include <QtCore/QList>
#include <QtCore/QMap>
#include <QtCore/QString>
#include <QtCore/QStringList>

/** Substitution variables of SQL*Plus, as Toad's editor has them too: "&name"
 * in a statement is replaced by a value the user is asked for before the
 * statement is sent; "&&name" keeps its value for the rest of the session.
 *
 * The rules, SQL*Plus's own unless said:
 *  - a name is letters, digits, "_", "$" and "#" after the prefix character;
 *    names are not case sensitive. A "." right after the name ends it and is
 *    taken away ("&owner..emp" gives SCOTT.emp).
 *  - the text is replaced as it is, also inside strings and quoted names.
 *  - a name that has a value (DEFINE name = value, ACCEPT, or an earlier
 *    "&&name") is replaced without a question.
 *  - SET DEFINE OFF (or SET SCAN OFF) switches it all off, SET DEFINE ON on,
 *    SET DEFINE c makes c the prefix character.
 *  - UNDEFINE name takes a value away.
 * Different from SQL*Plus, deliberately: nothing is replaced inside a
 * comment, and a name that stands several times in one statement is asked
 * for once.
 *
 * Pure text handling, no window and no database: the worksheet asks the
 * questions. Tested in tests/substitutiontest.cpp.
 */
namespace toSubstitution
{
    /** What a session (a worksheet) remembers */
    struct State
    {
        bool On = true;
        QChar Prefix = QLatin1Char('&');
        /** values by NAME in upper case */
        QMap<QString, QString> Defined;
        /** what was last answered for a name, offered again: by NAME in upper case */
        QMap<QString, QString> Answered;
    };

    /** A name a statement needs a value for */
    struct Wanted
    {
        QString Name;        // in upper case
        bool Keep = false;   // written "&&name" somewhere in the statement: its value stays defined
    };

    /** The names of the text that have no value yet, each once, in the order they stand. */
    QList<Wanted> wanted(const QString &text, const State &state);

    /** The text with every variable replaced: by its defined value, else by
     * values[NAME]. A name with neither stays as written. Names written
     * "&&name" become defined in state. */
    QString apply(const QString &text, const QMap<QString, QString> &values, State &state);

    /** What a line of a script is to the substitution */
    struct Command
    {
        enum Kind
        {
            None,       // not a command of the substitution
            Done,       // carried out: Message says what happened
            Ask         // ACCEPT: ask for Name with Prompt, then call accepted()
        };
        Kind What = None;
        QString Message;
        QString Name;       // Ask: in upper case
        QString Prompt;     // Ask
        QString Default;    // Ask
        bool Hide = false;  // Ask: the value is not shown while typed
    };

    /** Carries out SET DEFINE, SET SCAN, DEFINE and UNDEFINE on state and reads ACCEPT. */
    Command command(const QString &line, State &state);

    /** The answer to an ACCEPT */
    void accepted(const QString &name, const QString &value, State &state);
}
