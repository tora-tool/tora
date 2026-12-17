// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.


#pragma once

// Before any Qt header: ANTLR has members named "emit"
#include "mysqlgrammar/MySQLLexer.h"
#include "mysqlgrammar/MySQLParser.h"

#include <QtCore/QString>

/** Setting up the MySQL grammar of extlibs/mysql-grammar for a server */
namespace toMySqlParse
{
    // the classes of the grammar, in a namespace of their own: TOra has an
    // editor lexer called MySQLLexer as well
    using toMySqlGrammar::MySQLLexer;
    using toMySqlGrammar::MySQLParser;

    /** The newest server version the grammar knows of, as MySQL counts: 80400 for 8.4.0 */
    constexpr int NewestVersion = 80400;

    /** Sets the lexer and the parser to a server version and SQL modes.
     * @param version 0 for NewestVersion
     * @param ansiQuotes whether the session has ANSI_QUOTES, which makes a
     * text in double quotes a name. MySQL's default does not have it; the
     * grammar's base classes start with it on.
     * @param noBackslashEscapes whether the session has NO_BACKSLASH_ESCAPES,
     * with which a backslash in a string is a character like any other */
    void setUp(MySQLLexer &lexer, MySQLParser *parser, int version = 0, bool ansiQuotes = false, bool noBackslashEscapes = false);

    /** Readies the tokens for the parser, after they are read (tokens.fill()).
     * Without ANSI_QUOTES a text in double quotes is a string, exactly as
     * one in single quotes is, and MySQL's own lexer makes both the same
     * token. The grammar keeps them apart and lets a predicate decide; at
     * the start of an expression ANTLR's prediction does not apply that
     * predicate, takes the name, and the parse fails ("select "a"" is
     * refused). The tokens in double quotes are therefore given the type of
     * those in single quotes; their text stays as it is. */
    void prepare(antlr4::CommonTokenStream &tokens, bool ansiQuotes = false);

    /** "8.4.13" as 80413; 0 if it is not a version */
    int version(const QString &text);
}
