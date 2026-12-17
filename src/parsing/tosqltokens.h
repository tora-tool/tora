// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "parsing/toscriptsplit.h"

#include <QtCore/QString>

#include <memory>

/** The tokens of a text, from the lexer of its database's grammar, as far
 * as finding the end of a statement needs them: what is code, and what is
 * a text, a quoted name or a comment in which nothing ends a statement.
 *
 * The lexers are those the parsers use, with the corrections listed in
 * tora-lexer-changes.cmake of each grammar.
 */
namespace toSqlTokens
{
    enum Kind
    {
        Code,           // a word, a number, a sign
        Blank,
        Comment,
        Executable,     // MySQL, MariaDB: a comment the server may run, whole
        Text,           // in quotes; PostgreSQL: in dollar quotes too, as one token
        Name,           // a name in quotes
        OpenText,       // a text or a quoted name that is never closed, to the end
        OpenComment,    // a comment that is never closed, to the end
        OpenExecutable,
        End             // behind the last token
    };

    struct Token
    {
        /** In UTF-16 units of the text, the end behind the last one */
        qsizetype start = 0, end = 0;
        Kind kind = End;
    };

    /** Whether nothing inside a token of this kind is code */
    inline bool opaque(Kind kind)
    {
        return kind != Code && kind != Blank && kind != End;
    }

    class Reader
    {
    public:
        /** @param textModes toScriptSplit::TextMode of a MySQL session.
         *  The text must outlive the reader. */
        Reader(const QString &text, toScriptSplit::Dialect dialect, int textModes = 0);
        ~Reader();

        /** The next token. Every character of the text that is no blank is
         *  in one: what the lexer does not know comes as code. */
        Token next();

        /** Read on from here, as from the beginning of a statement. */
        void seek(qsizetype at);

        /** MySQL: the modes for what is read from now on */
        void setModes(int textModes);

    private:
        struct Private;
        std::unique_ptr<Private> d;
    };
}
