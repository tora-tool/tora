// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "assistant/toassistanttools.h"

#include <QtCore/QHash>
#include <QtCore/QList>
#include <QtCore/QString>
#include <QtCore/QStringList>

/** What a statement of the assistant's could lose for good: data that no
 * Rollback brings back, code of which no copy was kept, the work of a
 * session that is ended. On Development and Test connections TOra asks the
 * user before such a statement and before no other (on Production before
 * every change, see toAssistantSession::runWithConsent).
 *
 * The statement is read, not run. What it sets off - the body of a procedure
 * it calls, a trigger of the table, a function in its WHERE - is not in its
 * text and is not seen. Dynamic SQL in a block is read where it is written
 * out; where it is put together at run time the user is asked, unless its
 * beginning shows that it takes nothing away.
 *
 * Two things only the database knows are asked for by wanted() and given to
 * losses(): whether a table of MySQL or MariaDB has transactions, and
 * whether what a CREATE OR REPLACE makes is there already.
 */
namespace toAssistantLoss
{
    struct Session
    {
        toAssistantContext::Dialect dialect = toAssistantContext::Oracle;
        bool mariaDb = false;
        /** MySQL: toScriptSplit::TextMode as the first statement is read */
        int textModes = 0;
        /** The statements run where "auto commit" commits each change */
        bool autoCommit = false;
        /** MySQL, MariaDB: the session's own autocommit is on, so the server
         *  commits every change as its statement ends, in a block as well */
        bool sessionCommits = false;
    };

    /** Something to look up before it can be said what is lost */
    struct Wanted
    {
        enum What { Engine, Exists };
        What what = Engine;
        QString type;          // Exists: PROCEDURE, VIEW, TABLE ...
        QString schema, name;  // as the dictionary has them; no schema: the current one

        QString key() const;
        /** The query, :1 the schema and :2 the name; empty where nothing can
         *  be looked up. Engine: name and TRANSACTIONS of the engine of each
         *  table found. Exists: a count. */
        QString query(toAssistantContext::Dialect dialect) const;
    };

    struct Answer
    {
        enum State { Unknown, Yes, No };
        State state = Unknown; // Engine: has transactions. Exists: is there
        QString engine;
        static Answer of(const Wanted &wanted, const QList<QStringList> &rows);
    };
    using Answers = QHash<QString, Answer>;

    /** One thing that could be lost */
    struct Loss
    {
        int statement = 1;  // of the script, from 1
        /** 0 for a DROP, a TRUNCATE, a dropped column or partition; 1 for
         *  dynamic SQL that cannot be read; 2 for the rest */
        int rank = 2;
        QString sentence;   // for the question about one statement
        QString line;       // for the list of a script's: "DROP TABLE X", "a block with ..."
    };

    struct Name
    {
        QString schema, name;  // as the dictionary has them
        QString shown;         // as it is written, without quotes
    };

    /** What was read in one place of a statement */
    struct Act
    {
        enum Kind
        {
            Removes,     // lost when it takes effect: DROP, TRUNCATE, a column
            Replaces,    // code there is no copy of
            Changes,     // rows; lost where it cannot be rolled back
            Unreadable,
            Ends,        // a session
            Beyond       // outside the database, where no rollback reaches: a file or a program of the server
        };
        Kind kind = Removes;
        int rank = 2;
        QString says, brief;
        QList<Name> tables;       // Changes
        Wanted exists;            // Removes, Replaces: only when this is there
        bool ifThere = false;
        bool atOnce = false;      // takes effect with no commit: a temporary table
        bool outside = false;     // PostgreSQL: runs outside a transaction
        bool whole = false;       // Unreadable: the statement itself, no block around it
        bool later = false;       // in the text of a job: run in a session of its own, which commits it
    };

    struct Part
    {
        QList<Act> acts;
        bool block = false;
        QString commits;          // the statement in it that commits what was done before
        QString schema;           // MySQL: the USE before it
    };

    struct Reading
    {
        Session session;
        QList<Part> parts;
    };

    Reading read(const QStringList &statements, const Session &session);
    QList<Wanted> wanted(const Reading &reading);
    /** In the order of the statements */
    QList<Loss> losses(const Reading &reading, const Answers &answers);

    /** The lines of a list that has room for so many: where there are more,
     *  those of the lowest rank first, so that no DROP is left out while
     *  something lesser is shown. A numbered line is cut to its length there.
     *  @param most 0 for all of them, whole
     *  @param numbered with the statement's number before each
     *  @param shortened set when a line was cut */
    QStringList shown(const QList<Loss> &losses, int most, int &left, bool numbered = true, bool *shortened = nullptr);
}
