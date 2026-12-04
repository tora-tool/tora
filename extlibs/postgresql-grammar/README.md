# PostgreSQL grammar

The PostgreSQL grammar from the ANTLR project's grammar collection, used by
TOra's PostgreSQL formatter (`src/parsing/tosqlformatpostgres.cpp`).

- Source: https://github.com/antlr/grammars-v4, directory `sql/postgresql`
- Commit: 5ed230f528feb62b45e17880d9fb0af8ca2ef7c9 (2026-11-20), the same as
  the PL/SQL and MySQL grammars in `extlibs/plsql-grammar` and
  `extlibs/mysql-grammar`
- Origin: the parser follows the server's own Bison grammar
  (`src/backend/parser/gram.y`), the lexer the one of tunnelvisionlabs'
  antlr4-grammar-postgresql
- License: the PostgreSQL License, in `COPYRIGHT` (upstream's file)

| File | Upstream path |
|---|---|
| `PostgreSQLLexer.g4`, `PostgreSQLParser.g4`, `COPYRIGHT` | `sql/postgresql/` |
| `PostgreSQLLexerBase.h`, `PostgreSQLLexerBase.cpp`, `PostgreSQLParserBase.h`, `PostgreSQLParserBase.cpp` | `sql/postgresql/Cpp/` |

The files are unmodified copies. Upstream keeps the grammars target neutral
and adapts them for C++ with its `Cpp/transformGrammar.py`; `prepare.cmake`
does the same at build time, and makes the changes below to its copies, so
updating means replacing these files and the commit above, and checking that
the changes still apply (the build stops with a message if one does not).

The generated classes are put in the namespace `toPgGrammar` (ANTLR's
`-package`), as the MySQL grammar's are, and `prepare.cmake` copies the base
classes beside them with their code wrapped in the same namespace. They are
included as `pggrammar/PostgreSQLParser.h`.

ANTLR prints two warnings when it generates the lexer
(`AfterEscapeStringConstantMode_NotContinued` and its like "can match the
empty string"). They are upstream's, named in its README, and harmless: the
rules pop a lexer mode after an escape string.

## Changes

1. `tora-changes.cmake`, to the parser grammar: MERGE as PostgreSQL 17 has
   it. Upstream has the first form of PostgreSQL 15: at most one clause of
   each kind, in a fixed order, and no condition on DELETE. The change takes
   WITH before MERGE, any number of WHEN clauses in any order, each with a
   condition, WHEN NOT MATCHED BY SOURCE and BY TARGET, DO NOTHING,
   OVERRIDING and DEFAULT VALUES in an INSERT, and RETURNING. The names of
   the rules stay.
2. `prepare.cmake`, to `PostgreSQLLexerBase.cpp`: a letter above U+00FF in
   a name. Upstream asks `std::iswalpha` about the code point cut to a
   `char`, which turns most such letters away, so that a name in Cyrillic or
   Greek was not read. The server takes any character outside ASCII in a
   name (`scan.l`: `ident_start` includes the bytes `\200`-`\377`, which is
   all of UTF-8 beyond ASCII), and so does TOra now.

## What the grammar does not read

- The body of a function or of DO is a string to the grammar, as it is to
  the server: PL/pgSQL is not parsed, and the formatter leaves it as written.
- Commands of psql (`\d`, `\set`, `:variable`): the lexer makes a backslash
  command the end of a statement; the formatter refuses text with one.
