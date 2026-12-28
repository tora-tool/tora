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

#include <atomic>

/** A script cut into its statements by the rules of SQL*Plus.
 *
 * A PL/SQL block or unit - it begins with BEGIN, DECLARE, or CREATE of a
 * package, procedure, function, trigger or type - runs to a line that
 * holds "/" alone, with its semicolons and its blank lines. Nothing
 * inside it is counted: without such a line it runs to the end. Any other
 * statement ends at its semicolon, which is left off, or at such a line.
 * What is in quotes or in a comment ends nothing. A command of SQL*Plus
 * (SET SERVEROUTPUT ON, PROMPT ...), also after comments, is its line, or
 * its lines when one ends in " -"; EXEC name(...) is the block that calls
 * name. DOC opens text for the reader, to a line that holds "#" alone.
 *
 * That is Oracle's dialect. The others follow their own command line clients:
 *  - MySQL (mysql): SET, BEGIN and their like are SQL, no SQL*Plus commands
 *    are known. DELIMITER x changes what ends a statement until the next
 *    DELIMITER line, which is how a routine with semicolons in its body is
 *    written; the DELIMITER lines are commands of the client, not run. A
 *    routine also runs to a line that holds "/" alone, as in Oracle. A text
 *    in double quotes or backticks is read as such, a backslash in a
 *    string escapes the character after it unless the session's sql_mode
 *    has NO_BACKSLASH_ESCAPES, and "#" starts a comment.
 *  - PostgreSQL (psql): every statement ends at its semicolon outside
 *    brackets and outside a routine's body written BEGIN ATOMIC; one in a
 *    string in dollar quotes ($$ ... $$, $tag$ ... $tag$), in an escape
 *    string (E'...', where a backslash escapes) or in a comment, which
 *    nests, ends nothing. A line that begins with a backslash is a command
 *    of psql, marked as sqlplus.
 *
 * What is a text, a quoted name or a comment is taken from the lexer of
 * the database's grammar (toSqlTokens); the lines that are commands of a
 * client, the end of a unit and the blank lines are rules of this file.
 * docs/STATEMENT-SPLITTING.md has the rules and how they were checked.
 *
 * Used where a whole script is run (the worksheet's Run Script, the
 * assistant's run_script) and, by splitUnrun, for the statement at the
 * cursor.
 */
namespace toScriptSplit
{
    struct Statement
    {
        /** As it is to be run: a block with its last semicolon, a statement without */
        QString sql;
        /** The lines of the script it stands on, from 1 */
        int firstLine = 0, lastLine = 0;
        /** Where on those lines, in UTF-16 units from 0: its first character
         *  that is no blank, and behind its last (its semicolon included; not
         *  the "/" on a line of its own that ends a block) */
        int firstColumn = 0, endColumn = 0;
        /** PL/SQL: a block or a unit */
        bool block = false;
        /** A command of SQL*Plus, which the database does not know: SET, PROMPT, SPOOL and their like;
         * for PostgreSQL a command of psql, \d and its like */
        bool sqlplus = false;
        /** sql is not the text as it stands in the script: EXEC, made the block it stands for */
        bool rewritten = false;
        /** MySQL: no statement but the rest of the script, from behind the
         *  last statement before it to the end, with the lines it stands on.
         *  A statement before it leaves sql_mode at something that cannot be
         *  read ahead, and where the next statements end depends on it. To
         *  be cut by splitRest() when that statement has run. */
        bool undecided = false;
        /** It has no written end, and a block or routine begins behind a
         *  blank line below it, on this line (from 1): ended by nothing the
         *  user wrote, so to be run neither alone nor in a script (in
         *  SQL*Plus the blank line keeps it unrun). 0 for any other. */
        int unitBelow = 0;
        /** undecided: what DELIMITER had made the end of a statement there */
        QString delimiter;
        /** Where sql stands in the script, in UTF-16 units: from its first
         *  character to behind its last. Not for a command of the client. */
        qsizetype from = 0, to = 0;
        /** It ends at a blank line, with nothing written that ends it */
        bool blankEnd = false;
        /** splitUnrun: blank lines stand in it that were looked at and are no ends */
        bool joined = false;
        /** A unit of PL/SQL, or a routine, by how it begins */
        bool unit = false;
        /** Oracle, splitUnrun with a Judging: a block or unit that no line
         *  holding "/" ends, so that it runs to the end of the text, and
         *  the grammar does not take that text for one unit: more than the
         *  unit may stand in it */
        bool noSlash = false;
        /** MySQL: a routine written without DELIMITER whose body the cut did
         *  not see end (an END that closes nothing open, or none): where the
         *  server ends it is not known, so it is run neither alone nor with
         *  what follows */
        bool bodyUnknown = false;
        /** MySQL: unitBelow is a DELIMITER line, no block */
        bool delimiterBelow = false;
        /** Cut with no blank line as an end: the first blank line (from 1)
         *  that stands between its code, outside brackets and units; 0 for
         *  none. Where a written end may have been forgotten. */
        int blankInside = 0;
    };

    enum Dialect { Oracle, MySql, Postgres };

    /** How a MySQL session reads text, from its sql_mode. */
    enum TextMode
    {
        AnsiQuotes = 1,          // a text in double quotes is a name
        NoBackslashEscapes = 2,  // a backslash in a string is a backslash
        ModesUnknown = 4         // the session's mode could not be read
    };

    /** @param textModes MySQL: TextMode flags of the session the script is
     *  for, as it starts. A SET of sql_mode to a text, met in the script,
     *  changes them for the statements after it. */
    QList<Statement> split(const QString &script, Dialect dialect = Oracle, int textModes = 0);

    /** MySQL, an undecided rest: the first statement in it that has no
     *  written end above a block or routine (Statement::unitBelow), in any
     *  of the ways the session's sql_mode may make it read, changes of the
     *  mode inside it each read every way too; lines of the whole script. */
    struct Unended
    {
        int line = 0, unit = 0;  // 0: none in any reading
        int routine = 0;         // a routine whose end was not seen, on this line; 0: none
        bool delimiter = false;  // unit is a DELIMITER line
        bool checked = true;     // false: too many changes of the mode to read them all
    };
    Unended unendedInAnyReading(const Statement &rest);
    /** How many cuts unendedInAnyReading made on this thread, for tests */
    qint64 readingsDone();

    /** The statement a cursor at line (from 1) and column (UTF-16 units,
     *  from 0) is in: of those on its line, the last that begins at or
     *  before it, so that the space between two on a line is the first's;
     *  before the first of a line it is in that one. nullptr for none. */
    const Statement *at(const QList<Statement> &statements, int line, int column);

    /** The first statement that begins behind line and column (from 1;
     *  UTF-16 units from 0): where Step goes from a statement that begins
     *  there. nullptr for none. */
    const Statement *after(const QList<Statement> &statements, int line, int column);

    /** Tokens this thread has read ahead so far to see whether a block or
     *  routine begins behind a blank line: for tests of how the work grows */
    qint64 lookaheadRead();

    /** The statements of an undecided rest, read as a session with
     *  textModes reads them; their lines are those of the whole script. */
    QList<Statement> splitRest(const Statement &rest, Dialect dialect, int textModes);

    /** For what does not run the script (the statement at the cursor, the
     *  numbers in the margin): cut by textModes from its first line to its
     *  last, whatever a SET in it would do if it were run. With
     *  ModesUnknown the part that reads differently by the mode is one
     *  undecided statement. blankEnds: a blank line ends a statement too,
     *  where the grammar's parser says that a statement ends before it
     *  and one begins behind it (toStatementEnds); never inside a text, a
     *  comment or a block. Oracle: SET SQLBLANKLINES ON in the text makes
     *  the blank lines below it part of their statements, OFF gives them
     *  back to blankEnds. With blankEnds this parses: not for the thread
     *  of the window. */
    struct Judging
    {
        /** For deciding one blank line; when it runs out the line is no end */
        int milliseconds = 250;
        /** Set from another thread to give up. The cutting returns soon
         *  after, and what it returns then is not the statements of the
         *  text: the caller that set it drops the answer. */
        const std::atomic<bool> *canceled = nullptr;
        /** The blank lines the time ran out on */
        struct Late
        {
            int line = 0;                    // of the script, from 1
            qsizetype before = 0, behind = 0; // the sizes of the texts on its two sides
        };
        QList<Late> late;
    };
    QList<Statement> splitUnrun(const QString &script, Dialect dialect, int textModes, bool blankEnds = false, Judging *judging = nullptr);

    /** The TextMode flags after a statement that sets sql_mode to a text
     *  (SET sql_mode = 'ANSI_QUOTES,NO_BACKSLASH_ESCAPES'); before, for any
     *  other statement. A SET to something that is no text gives
     *  ModesUnknown. */
    int textModesAfter(const QString &sql, int before);

    /** A statement without its comments, with what is in quotes blanked,
     * in upper case and with one blank between words: to see what it
     * begins with, and what stands in it as code */
    /** @param executableComments MySQL: whether what stands in a comment the
     *  server may carry out is taken as text of the statement (it is on a
     *  server of the version named in it or later) or passed over as a
     *  comment (as an earlier server does). */
    QString bare(const QString &sql, Dialect dialect = Oracle, bool executableComments = true, int textModes = 0);

    /** A statement, or the source of a unit, without what ends it in a
     * script: the "/" that stands alone on the last line, and with
     * @p semicolon the semicolons behind the last word. Only code is taken
     * off: the end of a comment or of a text stays, and so does a "/" that
     * shares its line. Blanks at the end go. */
    QString withoutEnd(const QString &sql, Dialect dialect, bool semicolon, int textModes = 0);
}
