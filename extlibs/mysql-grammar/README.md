# MySQL grammar

Oracle's MySQL grammar from the ANTLR project's grammar collection, used by
TOra's MySQL formatter (`src/parsing/tosqlformatmysql.cpp`).

- Source: https://github.com/antlr/grammars-v4, directory `sql/mysql/Oracle`
- Commit: 5ed230f528feb62b45e17880d9fb0af8ca2ef7c9 (2026-11-20), the same as
  the PL/SQL grammar in `extlibs/plsql-grammar`
- Origin: the parser of MySQL Shell for VS Code, written by Mike Lischke at
  Oracle, derived from the MySQL server's own Yacc grammar. It covers MySQL
  8.0 and later.
- License: BSD 3-clause, "Copyright © 2025, Oracle and/or its affiliates"
  (upstream's `sql/mysql/Oracle/README.md`)

The files are unmodified copies. `prepare.cmake` makes three changes when it
copies the lexer's base class at build time: with `ANSI_QUOTES` a backslash
inside a double-quoted name is an ordinary character, as the servers have
it (upstream lets it take the closing quote); the constructor sets
`justEmittedDot`, which upstream leaves unset until the first dot; and
`emitDot()` queues the token it made rather than a copy of it, which
leaked the token.

| File | Upstream path |
|---|---|
| `MySQLLexer.g4`, `MySQLParser.g4` | `sql/mysql/Oracle/` |
| `MySQLLexerBase.h`, `MySQLLexerBase.cpp`, `MySQLParserBase.h`, `MySQLParserBase.cpp`, `SqlMode.h`, `SqlModes.h`, `SqlModes.cpp` | `sql/mysql/Oracle/Cpp/` |

Upstream keeps the grammars target neutral and adapts them for C++ with its
`Cpp/transformGrammar.py`. `prepare.cmake` does the same at build time, so
updating means replacing these files and the commit above.

TOra's editor has a lexer of its own called `MySQLLexer`
(`src/parsing/grammar/MySQLLexer.g4`). So that the two do not clash, the
generated classes are put in the namespace `toMySqlGrammar` (ANTLR's
`-package`), and `prepare.cmake` copies the base classes beside them with
their code wrapped in the same namespace; nothing else in them changes. They
are included as `mysqlgrammar/MySQLParser.h`.

## Server version and SQL modes

The grammar follows the server version and the SQL modes it is given: a
statement of a newer server is refused for an older one, and with
`ANSI_QUOTES` a text in double quotes is a name, not a string. Both are
public members of the lexer and parser base classes (`serverVersion`, as
80400 for 8.4.0, and `sqlModes`); TOra sets them before parsing. The parser
base class starts with `ANSI_QUOTES`, which MySQL's default mode does not
have: TOra clears it unless it is asked for (the formatter's `ansiQuotes`;
the editor does not read the session's mode yet).

## Strings in double quotes

Without `ANSI_QUOTES` the grammar lets a predicate decide whether a text in
double quotes is a string or a name. At the start of an expression ANTLR's
prediction does not apply that predicate and takes the name, so `SELECT "a"`
is refused. TOra gives such tokens the type of a string in single quotes
before parsing (`toMySqlParse::prepare`): MySQL's own lexer makes the two
the same token, so this is MySQL's reading. Their text stays as it is.

## Lexer changes for reading scripts

`tora-lexer-changes.cmake` lists changes to `MySQLLexer.g4`, applied to the
build's copy by `prepare.cmake`; the vendored file stays as it is. The ends
of statements in a script are found from the lexer's tokens
(`src/parsing/tosqltokens`, `toscriptsplit`), and for that:

- With backslash escapes on, a backslash in a text always takes the
  character behind it. The grammar let a text end at an escaped quote when
  it would otherwise stay open, so `select 'C:\'; select 2;` showed its
  semicolons.
- A text, a name in backticks or a `/*` comment that is never closed is one
  token to the end (`TORA_OPEN_TAIL`, `INVALID_BLOCK_COMMENT`).
- A character no rule begins with is a token (`TORA_UNKNOWN`), which the
  parser refuses. The lexer otherwise passes over it and the character
  behind it.
- With the lexer's member `toraScript` set, a comment the server may run
  (`/*! ... */`, `/*!50000 ... */`, MariaDB's `/*M! ... */`) is one token,
  closed or not. The parser leaves the member unset.

`tests/sqltokenstest.cpp` has each case. A predicate must not stand at the
beginning of a lexer rule or behind its first character: the lexer then
cannot remember how a token begins, and every token becomes slow.
