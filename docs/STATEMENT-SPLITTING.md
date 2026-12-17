# Where a statement ends

Design note. Nothing here is built yet; it is written to be reviewed before
any code.

Execute (F9), Step, Explain, Format, the statement margin, Run Script (F5)
and the assistant's `run_script` all need the same answer to one question:
where does the statement at this place begin and end. Today the answer
comes from `src/core/toscriptsplit.cpp`, a scanner written by hand that
reads the text character by character and knows, for three databases, what
a string, a quoted name and a comment look like. Each review round found
another form it read wrongly (a `q'[...]'` text, `#` comments, nested
comments, `NO_BACKSLASH_ESCAPES`, executable comments), and its rule for
the end of a PL/SQL block counts `BEGIN`, `CASE` and `END`, which fails on
text that is half typed.

This note moves the question onto the lexers of the three grammars TOra
already ships (`extlibs/plsql-grammar`, `extlibs/mysql-grammar`,
`extlibs/postgresql-grammar`), states the rules once for every caller, and
gives the measurements the rules rest on.

## Rules

### What the lexer decides, and what it does not

The grammar's lexer says what is a string, a quoted name, a comment, a
dollar-quoted text, a `q'..'` text or an executable comment. No code of
TOra's own looks inside those tokens for an end of statement. For MySQL the
lexer is set to the session's `ANSI_QUOTES` and `NO_BACKSLASH_ESCAPES` as
now; a session whose modes are not known is still read every way, and a
text the readings disagree on is refused as now.

Three things no lexer gives, and they stay rules of ours:

1. **Commands of the client**, which are lines, not SQL: SQL\*Plus
   commands (`SET`, `PROMPT`, `REM`, `EXEC`, `@file`, ...), the MySQL
   client's `DELIMITER`, psql's backslash commands. They are recognized
   only where a statement could begin, before the lexer reads that line
   (`PROMPT don't` must not open a string). The lexer then continues behind
   the line.
2. **The end of a unit of PL/SQL**, below.
3. **A blank line**, below.

### Oracle

- A SQL statement ends at a `;` outside brackets, or at a line holding only
  `/`.
- A **unit** begins with `BEGIN`, `DECLARE`, a `<<label>>`, `WITH FUNCTION`
  or `WITH PROCEDURE` (with the query that follows it), or `CREATE [OR
  REPLACE] [EDITIONABLE | NONEDITIONABLE] [[NO] FORCE]` followed by
  `PACKAGE`, `PROCEDURE`, `FUNCTION`, `TRIGGER`, `TYPE` or `LIBRARY`: the
  forms the scanner knows today. A unit ends at **the next line holding
  only `/`**, or at the end of the text. Nothing is counted: not `BEGIN`,
  not `END`, not `CASE`. Spaces and tabs around the slash, and either kind
  of line end, are allowed. A slash inside a string, a quoted name or a
  comment is part of that token and is never seen.
- `EXEC[UTE] call` is one line (with SQL\*Plus's `-` continuation) and is
  sent as `BEGIN call; END;`, as now.
- A unit with no slash behind it runs on over whatever follows. This is
  what SQL\*Plus does with the same text, and it is the one place where
  this design gives up something the scanner does today (it ends a block at
  the `END;` it counted, when a blank line or the end of the text follows).
  What the user gets instead is in "What the user sees".

### PostgreSQL

psql's rule, on the lexer's tokens: a statement ends at a `;` outside
brackets. Inside `CREATE [OR REPLACE] FUNCTION | PROCEDURE` a body written
`BEGIN ATOMIC ... END` keeps its semicolons: psql counts `BEGIN` and `CASE`
against `END` there and only there, and so does this. Dollar-quoted bodies
are one token. A backslash command ends at the end of its line.

### MySQL and MariaDB

- A statement ends at `;`, or, after `DELIMITER x`, at `x` and only at `x`.
  The delimiter is looked for in the text outside strings, quoted names and
  comments (it need not be a token: `end$$` ends at `$$`).
- Without a `DELIMITER`, a routine, trigger or event whose body is a
  compound statement is kept whole, as now, by counting the compound
  statement's words on tokens. (The server takes the whole text; the
  client program would cut it at the first `;`, which helps nobody.) This
  is the only counting left, and it is the scanner's present behavior
  carried over.
- The session's SQL modes: read at login and again after every statement
  that names `sql_mode`, as now, and in addition after every `CALL`,
  `EXECUTE` and `SOURCE`, which can change the mode without naming it.
  Reading the mode from the connection's status flags instead was looked
  at: it needs the client library's headers at build time on all three
  platforms for one flag, and gives nothing for `ANSI_QUOTES`. Not taken.

### Blank lines

The preference has two values, shown as two radio buttons under **Edit >
Preferences > Editor Settings**, Syntax tab, with a link to the help
section below:

- **Blank lines can end a statement** (default)
- **Only ; and / end a statement**

It is the present option under a truer name; a saved value keeps its
meaning.

With the second value a blank line is never an end. With the first, a
blank line is a *candidate*, and only between the hard ends above (never
inside a unit, a string, a comment or brackets). Read from the last end,
`left` is the text before the blank line, `next` the text from the blank
line to the following candidate or hard end. The blank line ends the
statement only when all of these hold:

- **A.** `left` is one complete statement: the grammar's parser accepts it
  whole, with no error and no recovery.
- **B.** `next` begins with a word that starts a statement in this dialect
  (a fixed list per dialect: `SELECT`, `WITH`, `INSERT`, `UPDATE`,
  `DELETE`, `MERGE`, `CREATE`, `ALTER`, `DROP`, `GRANT`, `COMMIT`, ...; a
  name is never enough), and the parser finds no error in `next` before its
  end.
- **C.** `left` and `next` together are not the beginning of one
  statement: the parser finds an error in the joined text before its end.

In every other case, and whenever the parser could not finish within its
limit, the blank line is part of the statement. **In doubt the text is
joined.** A join that was wrong sends two statements as one and the
database refuses them; a cut that was wrong would run half a statement (an
`UPDATE` without its `WHERE`), so every doubt goes to the join.

Examples, the option on (`|` marks a blank line):

| Text | Result | Decided by |
|---|---|---|
| `update t set a = 1` \| `where id = 7` | one statement | B: `WHERE` starts nothing |
| `delete from t where a = 1` \| `and b = 2` | one | B |
| `insert into t (a)` \| `select a from s` | one | A: `left` is not complete |
| `select a from t` \| `union all` \| `select a from s` | one | B at the first, A at the second |
| `with x as (select 1 from dual)` \| `select * from x` | one | A |
| `grant select on t to u` \| `with grant option` | one | B and C |
| `merge into t using s on (...)` \| `when matched then update set ...` \| `where ...` | one | B twice |
| `select 1 from dual` \| `select 2 from dual` | two | A, B, C |
| `select 1 from dual` \| `-- note` \| `select 2 from dual` | two; the comment belongs to neither | |

A comment is never `left` or `next` by itself; a comment standing apart
between two blank lines belongs to no statement, as now.

### SET SQLBLANKLINES

Oracle only. A `SET SQLBLANKLINES ON` or `OFF` line (`SQLBL` too, with or
without a `;`, any case) is a command of the client: it is recognized only
where a statement could begin, so never inside a string or a comment, and
it is never part of the statement before or after it.

- From an `ON` line down to the next such line, blank lines are part of
  SQL, whatever the preference says.
- An `OFF` line gives the text below it back to the user's preference. It
  does not switch cutting at blank lines on for someone who chose **Only ;
  and / end a statement**.

The meaning is the same for Execute, Step, Explain, Format, the margin and
Run Script. It is read from the text each time, so an edit above the cursor
counts at once, two tabs never share it, and the saved preference is never
changed. A selection that is run is read by itself: a line outside the
selection does not act on it.

Required case: a script with `SET SQLBLANKLINES ON` above a `MERGE` that
holds blank lines; the cursor in the `MERGE`; Execute sends the whole
`MERGE` and nothing else (compared as the whole text sent).

### One answer for every caller

Execute, Step, Explain, Format and the margin read the same list of ranges.
Run Script and the assistant's `run_script` cut by the same code with the
blank-line rule off unless the text is being run *as the editor shows it*
(Run Script of a worksheet uses the editor's ranges, so F5 runs what the
margin numbers).

- The cursor on a blank line between two statements, or in a comment that
  belongs to none: nothing is sent ("Nothing to run"), as now.
- A selection is the user's own range and is sent as selected, as now.
- A MySQL text whose readings disagree is refused, as now.

## What the user sees

- **The range.** The statement margin already numbers the lines of each
  statement, so the range is on screen before anything runs. In addition
  the lines a press of Execute sent are tinted until the next edit or the
  next Execute. Nothing asks a question.
- **A block without its slash.** When the database refuses a unit that ran
  to the end of the text or over later statements because no `/` line
  followed it, the error is followed by one line: *"This block has no line
  holding only / after it; everything to line N was sent as one block."*
- **Help.** A section of its own in the SQL Editor page, linked from the
  preference:

  > **Where a statement ends**
  >
  > A statement ends at a semicolon. On Oracle, PL/SQL (a block, or the
  > `CREATE` of a procedure, function, package, trigger or type) holds
  > semicolons of its own, so it ends at a line holding only `/`:
  >
  > ```
  > begin
  >   null;
  > end;
  > /
  > select 1 from dual;
  > ```
  >
  > Without the `/` line, the block and everything below it are sent
  > together, and the database reports an error at the first word that is
  > not PL/SQL. The numbers in the margin show how far a statement reaches
  > before you run it.
  >
  > **Blank lines.** With **Blank lines can end a statement** (the default)
  > you can write statements one after another with blank lines between
  > them and no semicolons:
  >
  > ```
  > select * from departments
  >
  > select * from employees
  > ```
  >
  > TOra ends a statement at a blank line only when the text before it is a
  > complete statement and the text after it begins a new one. A blank line
  > in the middle of a statement does not cut it:
  >
  > ```
  > update employees set salary = salary * 1.1
  >
  > where department_id = 30
  > ```
  >
  > is one statement. When TOra cannot tell, it keeps the text together;
  > end the first statement with a semicolon to say where it ends.
  >
  > With **Only ; and / end a statement**, blank lines never end anything.
  >
  > In an Oracle script, `SET SQLBLANKLINES ON` does the same from that
  > line down, and `SET SQLBLANKLINES OFF` returns to your preference.

## Measurements

Taken with a scratch program on the three grammars as built
(`probe.cpp`, kept outside the repository). Texts: the SQL scripts of an
Oracle 26ai home's `rdbms/admin` (1,336 files, 36 MB), the PostgreSQL
regression tests (245 files, 5 MB), the MySQL grammar's examples and the
`sys` schema (213 files, 0.9 MB).

**Lexers.** Oracle 30 MB/s, PostgreSQL 21, MySQL 20. A text of 1 MB is
read in under 50 ms; no incremental lexing is needed.

**Parsers refuse valid statements.** Of the statements that end in `;`
and are no unit: Oracle 2.3 % refused (1,590 of 70,551), PostgreSQL 3.7 %
(2,025 of 54,573; the regression tests hold statements that are wrong on
purpose), MySQL 2.3 % (26 of 1,136). So "the left side parses" cannot be
relied on to be true for every complete statement, and the rule must be
safe when it is false: it is, a refused `left` joins.

**Parser time.** Mean per parse: Oracle 1.3 ms, PostgreSQL 0.08 ms, MySQL
0.45 ms. Worst single parse: Oracle 2.4 s, PostgreSQL 32 ms, MySQL 28 ms.
A limit is needed for Oracle.

**The rule, at real boundaries.** Each pair of neighboring statements, the
semicolon replaced by a blank line: cut correctly in 96.9 % (Oracle,
60,664 of 62,605), 94 % (PostgreSQL), 97.5 % (MySQL); the rest joined (the
grammar refused the first statement or the start of the second). No pair
was cut anywhere else.

**The rule, inside statements.** A statement the parser accepts cannot be
cut inside, by C. The risk is a statement the grammar refuses. A blank
line was put before every token of every refused statement: PostgreSQL 1
cut in 43,093 places (`CREATE TABLE t()` \| `WITH OIDS`, syntax the server
no longer has); MySQL 0 in 418; Oracle 42 in 132,895, of which 21 were
real ends the script's author had left without a semicolon, and 21 came
from an earlier form of B that accepted any name as the start of a
statement (`alter pluggable database open` \| `restricted`). The word list
in B is there because of those 21; with it none of them is cut.

**Blank lines inside real statements** are rare in these texts (117
statements); none was cut.

## Limits and threads

- Lexing and cutting at hard ends is done where it is asked for. It is
  linear and measured above.
- A decision at a blank line needs up to three parses. Decisions are kept
  in one table for the program, by dialect, modes and the two texts, so the
  margin, Execute, Step, Explain and Format cannot disagree: whoever asks
  first decides, the others read.
- The margin's worker thread fills that table as the text changes, as it
  computes the margin today.
- A parse reads its tokens through a stream that stops it at a deadline
  (250 ms for the three parses of one blank line, to be confirmed against
  the distribution during the build). A decision that ran out of time is
  "joined", and is kept as that until the text changes.
- Execute on a blank line the worker has not reached yet decides it on the
  spot under the same deadline. That is the only parsing on the window's
  thread, and it is bounded.
- `left` longer than 20,000 characters is not parsed: joined.

## Code

- The cutter moves to `src/parsing` (it needs the grammars) and keeps the
  present interface (`toScriptSplit::split`, `splitUnrun`, `splitRest`,
  `bare`, `textModesAfter`, the `Statement` record), so the callers do not
  change. `Statement` gains what the messages need (ended by: semicolon,
  slash, delimiter, blank line, end of text; joined in doubt).
- The scanner as released in alpha.12 is kept under `tests/` as the
  reference and is not linked into TOra.
- The Oracle `unitOver` counter is deleted (code written for 4.x, not
  upstream's).

## Checks before it is called done

1. **Reference comparison.** A tool runs the old and the new cutter over
   the three corpora, whole files and statement by statement. Every
   difference is listed under the rule that causes it (slash rule; blank
   line rule; a token the scanner misread) or is a defect. The table goes
   into this note.
2. **Unit tests**: the present `tests/scriptsplittest.cpp` cases, with the
   expectations the slash rule changes listed one by one (the cases at
   "not inside a block, but behind its END" and below get a variant with a
   slash and a variant without); the table of examples above for each
   dialect and both preference values, with the range at the start,
   inside, behind and on the blank line; `SET SQLBLANKLINES` (in a string,
   in a comment, `ON` then `OFF`, an edit above the cursor, a selection);
   slashes (in a string, a quoted name, a comment, with spaces, with CR
   LF); `BEGIN ATOMIC`; `DELIMITER`; half-typed text.
3. **Cases after another lexer's tests.** The situations covered by the
   tests of method5/plsql_lexer (Jon Heller, LGPL, revision `2275f0da`)
   are written as fixtures of our own, with that credit in the fixtures'
   README. No text or code is copied.
4. **Smoke steps**, off screen, per database: the exact text each of
   Execute, Step, Explain and Format takes at given cursor places, and
   that nothing is sent from a blank separator; the required `MERGE` case;
   a text of 1 MB with the time Execute took.
5. Windows and macOS builds and unit tests (more test programs link the
   grammars).

## Order of work

1. The token reader and the hard ends for the three dialects behind the
   present interface; the reference comparison.
2. The blank-line rule, its table and deadline; the preference as two
   choices; `SET SQLBLANKLINES`.
3. The tint, the missing-slash line.
4. Help, changelog, smoke steps, the other platforms.

## Open points

- The deadline's value, and whether a count of tokens should stand beside
  it.
- Whether Run Script of a worksheet should follow the editor's ranges
  (proposed above) or keep cutting without the blank-line rule as it does
  today. Following the editor makes F5 run what the margin shows; keeping
  today's rule makes F5 the same as a script file run elsewhere.
