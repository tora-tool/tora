# PL/SQL grammar

The Oracle SQL and PL/SQL grammar from the ANTLR project's grammar collection,
used by TOra's statement parser (`src/parsing/tsqlparseoracle.cpp`).

- Source: https://github.com/antlr/grammars-v4, directory `sql/plsql`
- Commit: 5ed230f528feb62b45e17880d9fb0af8ca2ef7c9 (2026-11-20)
- License: Apache License, Version 2.0, see the headers of the grammar files

The files are unmodified copies. TOra's changes are applied at build time
to the copy the build writes, and are described below.

| File | Upstream path |
|---|---|
| `PlSqlLexer.g4`, `PlSqlParser.g4` | `sql/plsql/` |
| `PlSqlLexerBase.h`, `PlSqlParserBase.h`, `PlSqlParserBase.cpp` | `sql/plsql/Cpp/` |

Upstream keeps the grammars target neutral and adapts them for C++ with its
`Cpp/transformGrammar.py`. `prepare.cmake` does the same at build time, so
updating means replacing the five files and the commit above.

## Change 1: more keywords that can be names

**What.** Oracle accepts most of its keywords as names of tables, columns,
schemas and parameters. The grammar says which ones in its rule `regular_id`,
and that list is incomplete: of the 2,418 keywords the lexer knows, 158 are
missing from it. `extra-names.txt` lists 93 of them, and `prepare.cmake` adds
them at build time: it appends a rule `tora_extra_names` with those words to
the copy of `PlSqlParser.g4` it writes, and makes it the first alternative of
`regular_id`. The grammar files in this directory stay unmodified.

**Why.** A statement with such a name was not parsed, so it was not laid out,
not outlined and its tables not found. In Oracle's own scripts under
`rdbms/admin` about half of the statements the grammar refused were refused
for this: a column `xmltag`, a schema `xdb`, a column or parameter
`compatible`.

**Which words.** All keywords missing from `regular_id` except those that
Oracle reserves, and except `ELSIF` and `DECODE`, left out to be on the safe
side: the grammar gives them a part of their own. The reserved words are
those of the SQL Language Reference and the PL/SQL Language Reference
(`SELECT`, `FROM`, `BEGIN`, `END` and so on, 63 of the 158). The list was
compared with `V$RESERVED_WORDS` (rows with `RESERVED = 'Y'`) of an Oracle
26ai database on 2026-11-28: none of the 93 words added is reserved there.
Of the words left out, that view does not have `BEGIN`, `END` and `GOTO`,
which only PL/SQL reserves, nor `ELSIF` and `DECODE`. To repeat the
comparison:

    select keyword from v$reserved_words where reserved = 'Y' order by 1;

**Checked.** The tests pass. Of 72,610 statements cut from `rdbms/admin`,
the grammar refused 4,087 before the change and 2,570 with it. The 68,523
that were parsed before are laid out by the formatter exactly as before, so
the change does not alter how they are read.

**Where TOra knows of it.** The rule is named where names are told from
keywords: `OracleStatement::isIdentifierTerminal` in
`src/parsing/tsqlparseoracle.cpp` and `Builder::classify` in
`src/parsing/tosqlformat.cpp`.

**On an update of the grammar.** Nothing has to be reapplied by hand:
replace the five files, and the build applies the change again. Then:

1. If the build stops with "The rule regular_id of PlSqlParser.g4 does not
   start as expected", upstream has changed the start of that rule; adjust
   the text `prepare.cmake` looks for.
2. If ANTLR reports a word of `extra-names.txt` as an unknown token, upstream
   has removed or renamed it; delete the line.
3. Words that upstream has added to `regular_id` in the meantime can be
   deleted from `extra-names.txt`; left in, they do no harm.
4. Run `ctest`.

The change is meant to be offered upstream; once it is there, this section,
`extra-names.txt` and the lines in `prepare.cmake` go.

## Change 2: syntax the grammar lacks

**What.** `tora-changes.cmake` lists changes to the rules of
`PlSqlParser.g4`. Each `tora_change` names a text of the grammar and what
replaces it; `tora_add` appends new rules. `prepare.cmake` applies them to
its copy after change 1. The comment above each change says what it adds:

- `ALTER SYSTEM`, which has no rule at all: `FLUSH`, `CHECKPOINT`,
  `SWITCH LOGFILE`, `ARCHIVE LOG`, `KILL SESSION`, `DISCONNECT SESSION`,
  `CANCEL SQL`, `ENABLE`/`DISABLE RESTRICTED SESSION`, `QUIESCE`,
  `SUSPEND`, `RESUME`, `REGISTER`, `SET` and `RESET` of parameters with
  `SCOPE`, `SID`, `CONTAINER`, `COMMENT`, `DEFERRED`, and `SET EVENTS`.
- `ALTER SESSION SET` with a number or `ALL` as the value, and
  `ALTER SESSION SET EVENTS`.
- `ALTER PACKAGE schema.name COMPILE`.
- A length given by a constant or expression: `VARCHAR2(ora_max_name_len)`.
- `DEFAULT` and any expression as the default of an object type method's
  parameter; `DETERMINISTIC`, `PARALLEL_ENABLE`, `PIPELINED`,
  `RESULT_CACHE` on object type functions.
- Qualified expressions whose keys are not names: `tab('a' => true)`.
- `IF EXISTS` / `IF NOT EXISTS` (23ai) before the name in `DROP` and
  `CREATE` of tables, views, indexes, users, sequences, synonyms, types,
  packages, procedures, functions, triggers and materialized views. Where
  the grammar has it after the name, that place is kept as it is.

**Why.** Statements of these kinds were not parsed, so they were not laid
out, outlined or split correctly. Only syntax that users write is added;
Oracle-internal syntax found in `rdbms/admin` is left out.

**Checked.** The tests pass, `tests/format/grammar_changes.sql` has one
statement of each kind. Of 88,444 statements cut from `rdbms/admin` with
TOra's script splitter, the grammar refused 3,962 before and 3,520 after.
`tests/format/if_exists.sql` covers IF [NOT] EXISTS.

**On an update of the grammar.** The build stops with "this text is not in
PlSqlParser.g4 exactly once" and shows the text when upstream has changed a
rule that a change edits. Look at the rule upstream: if it now has the
syntax, delete the change; otherwise adjust the text. Then run `ctest`.

## Change 3: the lexer, for reading scripts

**What.** `tora-lexer-changes.cmake` lists changes to `PlSqlLexer.g4`,
applied by `prepare.cmake` in the same way:

- `nq'[...]'`, a national text in alternative quotes, is one token of the
  type `NATIONAL_CHAR_STRING_LIT`. The grammar read `nq` as a name and the
  text as code.
- A text, a quoted name, a text in alternative quotes or a `/*` comment
  that is never closed is one token to the end, `TORA_OPEN_TAIL`. The
  grammar gave single characters and read what follows as code.
- A character no rule begins with is a token, `TORA_UNKNOWN`, which the
  parser refuses. The lexer otherwise passes over it and the character
  behind it.
- With the lexer's member `toraScript` set, `REM` and `PROMPT` lines are
  no tokens of their own: whether such a line is a command of SQL\*Plus
  depends on where a statement begins. The parsers leave the member
  unset.

**Why.** The ends of statements in a script are found from these tokens
(`src/parsing/tosqltokens`, `toscriptsplit`): a semicolon or a slash
inside a text must not be seen, and a quote must not be lost.

**Checked.** `tests/sqltokenstest.cpp` has each case. The cutter on these
tokens gives the same statements as the scanner it replaced for every
`.sql` file of a 26ai `rdbms/admin` (2,023 files, 231,450 statements);
see docs/STATEMENT-SPLITTING.md.

**On an update of the grammar.** As for change 2. A predicate must not
stand at the beginning of a lexer rule or behind its first character: the
lexer then cannot remember how a token begins, and every token becomes
slow (the blank-line rule took 4.7 s instead of 0.1 s for 500 queries).

The generated parser is large (about 11 MB of C++). It is compiled once into
the static library `plsqlgrammar`, without debug information.
