# PL/SQL grammar

The Oracle SQL and PL/SQL grammar from the ANTLR project's grammar collection,
used by TOra's statement parser (`src/parsing/tsqlparseoracle.cpp`).

- Source: https://github.com/antlr/grammars-v4, directory `sql/plsql`
- Commit: 5ed230f528feb62b45e17880d9fb0af8ca2ef7c9 (2026-11-20)
- License: Apache License, Version 2.0, see the headers of the grammar files

The files are unmodified copies:

| File | Upstream path |
|---|---|
| `PlSqlLexer.g4`, `PlSqlParser.g4` | `sql/plsql/` |
| `PlSqlLexerBase.h`, `PlSqlParserBase.h`, `PlSqlParserBase.cpp` | `sql/plsql/Cpp/` |

Upstream keeps the grammars target neutral and adapts them for C++ with its
`Cpp/transformGrammar.py`. `prepare.cmake` does the same at build time, so
updating means replacing the five files and the commit above.

The generated parser is large (about 11 MB of C++). It is compiled once into
the static library `plsqlgrammar`, without debug information.
