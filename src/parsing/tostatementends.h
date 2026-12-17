// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "parsing/toscriptsplit.h"

#include <QtCore/QList>
#include <QtCore/QString>

#include <atomic>

/** Which blank lines of a text end a statement.
 *
 * The text between two ends that are written out (a semicolon, a slash
 * line, a delimiter) comes here as the pieces the blank lines cut it
 * into. A blank line is taken as an end only when the grammar's parser
 * says that a complete statement stands before it, that a statement
 * begins behind it, and that nothing reads over it; in every doubt the
 * pieces stay together. The rules, A to D, and what they were measured
 * on are in docs/STATEMENT-SPLITTING.md, "Blank lines".
 *
 * This parses, many times for a long text: never call it on the thread
 * of the window.
 */
namespace toStatementEnds
{
    /** A piece, in UTF-16 units of the script: from its first character
     *  (a comment above the statement counts) to behind its last, the
     *  semicolon that ends the last piece left out. */
    struct Piece
    {
        qsizetype start = 0, end = 0;
        /** The cutter took it for a unit or a routine by how it begins: a
         *  statement begins there whatever the grammar makes of its text */
        bool unit = false;
    };

    struct Limits
    {
        /** For deciding one blank line. When it runs out the line is no end. */
        int milliseconds = 250;
        /** A side longer than this is not parsed, and the line is no end */
        qsizetype longest = 20000;
        /** How many blank lines ahead a reading over a blank line is looked for */
        int window = 8;
        /** Set from another thread to give up: the lines left are no ends */
        const std::atomic<bool> *canceled = nullptr;
    };

    struct Decision
    {
        /** For the blank line behind each piece but the last: whether it ends a statement */
        QList<bool> ends;
        /** The blank lines, by the piece before them, that the time ran out on */
        QList<int> late;
        /** For the measurements */
        int parses = 0;
    };

    /** @param pieces in their order, two or more, with nothing between
     *  them but blank lines and comments that belong to no statement
     *  @param textModes toScriptSplit::TextMode of a MySQL session, known */
    Decision decide(const QString &script, const QList<Piece> &pieces, toScriptSplit::Dialect dialect, int textModes = 0,
                    const Limits &limits = Limits());

    /** Whether the pieces, read as one text, are one statement or the
     *  beginning of one: nothing in them that the grammar refuses before
     *  their end. For a line that may be a command of the client or the
     *  next line of the statement above. False when the time runs out,
     *  which late then tells. */
    bool readsOn(const QString &script, const QList<Piece> &pieces, toScriptSplit::Dialect dialect, int textModes = 0,
                 const Limits &limits = Limits(), bool *late = nullptr);

    /** Whether the parser takes the text for one complete statement: for
     *  tests and measurements of the rule */
    bool complete(const QString &sql, toScriptSplit::Dialect dialect, int textModes = 0);
    /** The same within limits: false when they do not allow an answer */
    bool complete(const QString &sql, toScriptSplit::Dialect dialect, int textModes, const Limits &limits);
}
